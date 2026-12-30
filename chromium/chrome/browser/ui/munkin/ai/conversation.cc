// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/conversation.h"

#include <utility>

#include "base/barrier_callback.h"
#include "base/functional/bind.h"
#include "base/hash/hash.h"
#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/ai/browser_actions.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

constexpr size_t kMaxMessages = 100;
constexpr size_t kMaxHistoryMessages = 20;
constexpr size_t kMaxHistorySize = 40 * 1024;
constexpr size_t kMaxTabs = 300;
constexpr base::TimeDelta kUpdateDelay = base::Milliseconds(50);
constexpr base::TimeDelta kTimeOpen = base::Minutes(5);

// The keys of a message. The page uses them too.
constexpr char kIsAnswer[] = "isAnswer";
constexpr char kText[] = "text";
constexpr char kSources[] = "sources";
constexpr char kTab[] = "tab";
constexpr char kError[] = "error";
constexpr char kErrorDetail[] = "errorDetail";
constexpr char kNeedsTabs[] = "needsTabs";
constexpr char kProposal[] = "proposal";
// Whether the proposal can still be accepted, and which of its actions were.
constexpr char kIsPending[] = "isPending";
constexpr char kApplied[] = "applied";

}  // namespace

Conversation::Conversation(AiService* service, const std::string& space)
    : service_(*service), space_(space) {}

Conversation::~Conversation() = default;

AgentChoice Conversation::GetChoice() const {
  return service_->GetAvailable(choice_.value_or(service_->GetDefaultChoice()));
}

void Conversation::SetChoice(std::optional<AgentChoice> choice) {
  choice_ = std::move(choice);
  NotifyChanged();
}

void Conversation::Ask(BrowserWindowInterface* browser,
                       const std::string& question,
                       const Attachments& attachments) {
  if (is_busy_ || question.empty()) {
    return;
  }
  is_busy_ = true;
  proposal_.reset();
  answer_.clear();
  if (!messages_.empty()) {
    GetAnswer().Remove(kNeedsTabs);
    GetAnswer().Remove(kIsPending);
  }
  if (attachments.is_retry && messages_.size() >= 2) {
    messages_.erase(messages_.end() - 2, messages_.end());
  }

  Prompt prompt;
  prompt.question = question;
  base::ListValue sources;
  if (attachments.selection) {
    prompt.selection = GetSelection(browser->GetActiveTabInterface());
    if (!prompt.selection.empty()) {
      sources.Append(base::DictValue().Set("type", "selection"));
    }
  }
  if (attachments.tab_list) {
    for (tabs::TabInterface* const tab : GetTabsToShare(browser)) {
      if (prompt.tabs.size() == kMaxTabs) {
        break;
      }
      content::WebContents* const contents = tab->GetContents();
      prompt.tabs.push_back({.tab = tab->GetHandle().raw_value(),
                             .title = base::UTF16ToUTF8(contents->GetTitle()),
                             .url = contents->GetLastCommittedURL().spec()});
      known_tabs_.insert(prompt.tabs.back().tab);
    }
    spaces_.clear();
    if (const SpacesService* const service =
            SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
      for (size_t i = 0; i < service->spaces().size(); ++i) {
        spaces_.push_back(service->spaces()[i].id);
        prompt.spaces.push_back(base::UTF16ToUTF8(service->GetDisplayName(i)));
      }
    }
    sources.Append(base::DictValue()
                       .Set("type", "tabs")
                       .Set("count", static_cast<int>(prompt.tabs.size())));
  }

  std::vector<tabs::TabInterface*> tabs;
  for (const tabs::TabHandle handle : attachments.pages) {
    tabs::TabInterface* const tab = handle.Get();
    if (tab && tab->GetBrowserWindowInterface() == browser &&
        CanSharePage(tab->GetContents()->GetLastCommittedURL())) {
      tabs.push_back(tab);
      known_tabs_.insert(handle.raw_value());
      sources.Append(
          base::DictValue()
              .Set("type", "page")
              .Set(kTab, handle.raw_value())
              .Set("title", tab->GetContents()->GetTitle())
              .Set("url", tab->GetContents()->GetLastCommittedURL().spec()));
    }
  }

  base::DictValue& message = AddMessage(/*is_answer=*/false);
  message.Set(kText, question);
  message.Set(kSources, std::move(sources));
  AddMessage(/*is_answer=*/true).Set(kText, "");
  NotifyChanged();

  const auto on_read = base::BarrierCallback<SharedPage>(
      tabs.size(),
      base::BindOnce(&Conversation::Send, turn_factory_.GetWeakPtr(),
                     browser->GetWeakPtr(), std::move(prompt)));
  for (tabs::TabInterface* const tab : tabs) {
    ReadPage(tab, on_read);
  }
}

void Conversation::Stop() {
  if (is_busy_) {
    UpdateAnswer(/*is_complete=*/true);
    // The program can't always be told to stop.
    Close();
    is_busy_ = false;
    NotifyChanged();
  }
}

void Conversation::Clear() {
  Close();
  is_busy_ = false;
  proposal_.reset();
  known_tabs_.clear();
  messages_.clear();
  choice_.reset();
  NotifyChanged();
}

void Conversation::Apply(BrowserWindowInterface* browser,
                         const std::set<size_t>& indices) {
  if (is_busy_ || !proposal_ || proposal_browser_.get() != browser) {
    return;
  }
  const Proposal proposal = *std::exchange(proposal_, std::nullopt);
  base::ListValue applied;
  // The list has to be ready before the tabs change, which can close the window
  // and this with it.
  for (const size_t index : indices) {
    if (index < proposal.actions.size()) {
      applied.Append(static_cast<int>(index));
    }
  }
  if (base::DictValue* const shown = GetAnswer().FindDict(kProposal)) {
    shown->Set(kApplied, std::move(applied));
  }
  GetAnswer().Remove(kIsPending);
  NotifyChanged();

  const base::WeakPtr<BrowserWindowInterface> window = browser->GetWeakPtr();
  const std::vector<std::string> spaces = spaces_;
  // What closes tabs goes last, because it can close the window.
  for (const bool closes : {false, true}) {
    for (const size_t index : indices) {
      if (window && index < proposal.actions.size() &&
          closes ==
              (proposal.actions[index].type == ProposedAction::Type::kClose)) {
        RunAction(window.get(), proposal.actions[index], spaces);
      }
    }
  }
}

void Conversation::Load(base::ListValue messages) {
  if (!messages_.empty()) {
    return;
  }
  for (base::Value& message : messages) {
    if (message.is_dict()) {
      // The tabs that it was about aren't the same ones.
      message.GetDict().Remove(kIsPending);
      message.GetDict().Remove(kNeedsTabs);
      if (base::ListValue* const sources =
              message.GetDict().FindList(kSources)) {
        for (base::Value& source : *sources) {
          if (source.is_dict()) {
            source.GetDict().Remove(kTab);
          }
        }
      }
      messages_.Append(std::move(message));
    }
  }
  NotifyChanged();
}

void Conversation::Send(base::WeakPtr<BrowserWindowInterface> browser,
                        Prompt prompt,
                        std::vector<SharedPage> pages) {
  proposal_browser_ = browser;
  if (process_ && open_choice_ != GetChoice()) {
    Close();
  }
  const bool is_new = !process_;
  if (!Open()) {
    Fail("missing");
    return;
  }

  for (SharedPage& page : pages) {
    const size_t hash = base::FastHash(base::StrCat({page.url, page.text}));
    size_t& sent = sent_pages_[page.tab];
    page.was_sent = !page.text.empty() && sent == hash;
    sent = hash;
    if (page.was_sent) {
      page.text.clear();
    }
  }
  prompt.pages = std::move(pages);

  if (is_new) {
    // Without the question and the answer that has just been added.
    size_t size = 0;
    for (size_t i = messages_.size() - 2;
         i > 0 && prompt.history.size() < kMaxHistoryMessages; --i) {
      const base::DictValue& message = messages_[i - 1].GetDict();
      const std::string* const text = message.FindString(kText);
      if (!text || text->empty()) {
        continue;
      }
      size += text->size();
      if (size > kMaxHistorySize) {
        break;
      }
      prompt.history.insert(
          prompt.history.begin(),
          {.is_answer = message.FindBool(kIsAnswer).value_or(false),
           .text = *text});
    }
  }

  protocol_->Ask(
      BuildPrompt(prompt, base::HexEncode(base::RandBytesAsVector(8))));
  Flush();
}

bool Conversation::Open() {
  idle_timer_.Stop();
  if (process_) {
    return true;
  }
  const AgentChoice choice = GetChoice();
  const base::FilePath path = service_->GetPath(choice.program);
  if (path.empty()) {
    return false;
  }
  open_choice_ = choice;
  has_told_id_ = false;
  AgentLaunch launch = GetConversationLaunch(
      choice, path, service_->GetProgramsDirectory(), GetAiInstructions());
  protocol_ =
      AgentProtocol::Create(choice, launch.directory, GetAiInstructions());
  process_ = std::make_unique<AgentProcess>(
      std::move(launch),
      // They go with the process.
      base::BindRepeating(&Conversation::OnLine, base::Unretained(this)),
      base::BindOnce(&Conversation::OnExit, base::Unretained(this)));
  protocol_->Start(/*only_models=*/false);
  return true;
}

void Conversation::Flush() {
  if (process_) {
    process_->Write(protocol_->TakeLines());
  }
}

void Conversation::OnLine(const std::string& line) {
  protocol_->Read(line);
  service_->AddModels(open_choice_.program, protocol_->TakeModels());
  if (!has_told_id_ && !protocol_->conversation().empty()) {
    has_told_id_ = true;
    service_->SetNeedsCleanUp(open_choice_.program, protocol_->conversation());
  }
  const std::vector<AgentEvent> events = protocol_->TakeEvents();
  Flush();
  for (const AgentEvent& event : events) {
    if (!is_busy_ && event.type != AgentEvent::Type::kNotIsolated) {
      continue;
    }
    switch (event.type) {
      case AgentEvent::Type::kText:
        answer_ += event.text;
        if (!update_timer_.IsRunning()) {
          update_timer_.Start(
              FROM_HERE, kUpdateDelay,
              base::BindOnce(&Conversation::UpdateAnswer,
                             base::Unretained(this), /*is_complete=*/false));
        }
        break;
      case AgentEvent::Type::kDone:
        OnAnswered();
        break;
      case AgentEvent::Type::kError:
        Fail("failed", event.text);
        return;
      case AgentEvent::Type::kNotIsolated:
        Fail("not_isolated");
        return;
    }
  }
}

void Conversation::OnExit() {
  if (is_busy_) {
    Fail("closed");
  } else {
    Close();
  }
}

void Conversation::OnAnswered() {
  UpdateAnswer(/*is_complete=*/true);
  is_busy_ = false;
  const SplitAnswer split = SplitProposal(answer_, /*is_complete=*/true);
  if (split.block) {
    std::optional<Proposal> proposal =
        ParseProposal(*split.block, known_tabs_, spaces_.size());
    if (proposal && proposal->needs_tabs) {
      GetAnswer().Set(kNeedsTabs, true);
    } else if (proposal && proposal_browser_) {
      base::ListValue actions;
      for (const ProposedAction& action : proposal->actions) {
        actions.Append(
            DescribeAction(proposal_browser_.get(), action, spaces_));
      }
      GetAnswer().Set(kProposal, base::DictValue()
                                     .Set("title", proposal->title)
                                     .Set("actions", std::move(actions)));
      GetAnswer().Set(kIsPending, true);
      proposal_ = std::move(proposal);
    } else {
      GetAnswer().Set(kError, "proposal");
    }
  } else if (split.text.empty()) {
    GetAnswer().Set(kError, "empty");
  }
  idle_timer_.Start(FROM_HERE, kTimeOpen, this, &Conversation::Close);
  NotifyChanged();
}

void Conversation::Fail(std::string_view error, std::string_view detail) {
  if (is_busy_) {
    UpdateAnswer(/*is_complete=*/true);
    GetAnswer().Set(kError, error);
    GetAnswer().Set(kErrorDetail, detail);
  }
  // This may come from the process.
  Close();
  is_busy_ = false;
  NotifyChanged();
}

void Conversation::Close() {
  turn_factory_.InvalidateWeakPtrs();
  update_timer_.Stop();
  idle_timer_.Stop();
  sent_pages_.clear();
  if (!process_) {
    return;
  }
  service_->CleanUp(open_choice_.program, protocol_->conversation());
  protocol_.reset();
  AgentProcess::CloseSoon(std::move(process_));
}

base::DictValue& Conversation::AddMessage(bool is_answer) {
  while (messages_.size() >= kMaxMessages) {
    messages_.erase(messages_.begin());
  }
  messages_.Append(base::DictValue().Set(kIsAnswer, is_answer));
  return messages_.back().GetDict();
}

base::DictValue& Conversation::GetAnswer() {
  return messages_.back().GetDict();
}

void Conversation::UpdateAnswer(bool is_complete) {
  update_timer_.Stop();
  if (!messages_.empty()) {
    GetAnswer().Set(kText, SplitProposal(answer_, is_complete).text);
    service_->NotifyAnswerChanged(space_, GetAnswer());
  }
}

void Conversation::NotifyChanged() {
  service_->NotifyConversationChanged(space_);
}

}  // namespace munkin
