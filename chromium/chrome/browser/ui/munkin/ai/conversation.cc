// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/conversation.h"

#include <utility>

#include "base/barrier_callback.h"
#include "base/base64.h"
#include "base/containers/adapters.h"
#include "base/functional/bind.h"
#include "base/hash/hash.h"
#include "base/json/json_writer.h"
#include "base/rand_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/browser/ui/munkin/ai/agent_task.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/ai/browser_actions.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

constexpr size_t kMaxMessages = 100;
constexpr size_t kMaxHistoryMessages = 20;
// What is understood of a request without the ones before it.
constexpr size_t kMaxRequests = 3;
constexpr size_t kMaxHistorySize = 40 * 1024;
constexpr size_t kMaxTabs = 300;
constexpr base::TimeDelta kUpdateDelay = base::Milliseconds(50);
constexpr base::TimeDelta kTimeOpen = base::Minutes(5);

// The keys of a message. The page uses them too.
constexpr char kIsAnswer[] = "isAnswer";
constexpr char kText[] = "text";
constexpr char kSources[] = "sources";
// The name of the profile of the agent that it was asked to, if it was.
constexpr char kAgentProfile[] = "agentProfile";
constexpr char kTab[] = "tab";
// The small copy of the picture that went with it.
constexpr char kPicture[] = "picture";
constexpr char kError[] = "error";
constexpr char kErrorDetail[] = "errorDetail";
constexpr char kNeedsTabs[] = "needsTabs";
constexpr char kProposal[] = "proposal";
// Whether the proposal can still be accepted, and which of its actions were.
constexpr char kIsPending[] = "isPending";
constexpr char kApplied[] = "applied";
// What it has done in the browser, and how it's going.
constexpr char kTask[] = "task";
constexpr char kState[] = "state";
constexpr char kWorking[] = "working";
constexpr char kDone[] = "done";
constexpr char kStopped[] = "stopped";
constexpr char kFailed[] = "failed";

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
  said_.clear();
  turn_task_ = attachments.task;
  if (!messages_.empty()) {
    GetAnswer().Remove(kNeedsTabs);
    GetAnswer().Remove(kIsPending);
  }
  base::ListValue sources;
  if (attachments.is_retry && messages_.size() >= 2) {
    // The page doesn't have the picture, so it can't send it again.
    if (base::ListValue* const old =
            (messages_.end() - 2)->GetDict().FindList(kSources)) {
      for (base::Value& source : *old) {
        if (!picture_.empty() && source.is_dict() &&
            source.GetDict().contains(kPicture)) {
          sources.Append(std::move(source));
        }
      }
    }
    messages_.erase(messages_.end() - 2, messages_.end());
  } else {
    picture_ = attachments.picture;
    if (!picture_.empty()) {
      sources.Append(
          base::DictValue()
              .Set("type", "picture")
              .Set(kPicture, base::Base64Encode(attachments.thumbnail)));
    }
  }

  Prompt prompt;
  prompt.question = question;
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
        CanShareTab(tab)) {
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

  given_tab_ = turn_task_ ? attachments.given_tab : tabs::TabHandle::Null();
  if (tabs::TabInterface* const tab = given_tab_.Get()) {
    content::WebContents* const contents = tab->GetContents();
    prompt.given_title = base::UTF16ToUTF8(contents->GetTitle());
    prompt.given_url = contents->GetLastCommittedURL().spec();
    sources.Append(base::DictValue()
                       .Set("type", "given")
                       .Set(kTab, given_tab_.raw_value())
                       .Set("title", prompt.given_title)
                       .Set("url", prompt.given_url));
  }

  base::DictValue& message = AddMessage(/*is_answer=*/false);
  message.Set(kText, question);
  message.Set(kSources, std::move(sources));
  if (turn_task_) {
    turn_task_->choice = service_->GetAvailable(turn_task_->choice);
    if (turn_task_->profile.empty()) {
      turn_task_->profile = service_->GetSpaceProfile(space_);
    }
    message.Set(kAgentProfile,
                service_->GetAgentProfileName(turn_task_->profile));
  }
  base::DictValue& answer = AddMessage(/*is_answer=*/true);
  answer.Set(kText, "");
  if (turn_task_) {
    answer.Set(kTask,
               base::DictValue()
                   .Set(kState, kWorking)
                   .Set("program", GetProgramName(turn_task_->choice.program)));
  }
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
    UpdateTask(kStopped);
    // The program can't always be told to stop.
    Close();
    is_busy_ = false;
    NotifyChanged();
  }
}

void Conversation::SetMode(AgentMode mode) {
  turn_task_->mode = mode;
  if (task_) {
    task_->SetMode(mode);
  }
}

std::vector<std::string> Conversation::GetRequests() const {
  std::vector<std::string> requests;
  for (const base::Value& value : base::Reversed(messages_)) {
    const base::DictValue& message = value.GetDict();
    const std::string* const text = message.FindString(kText);
    if (text && !message.FindBool(kIsAnswer).value_or(false)) {
      requests.insert(requests.begin(), *text);
    }
    if (requests.size() == kMaxRequests) {
      break;
    }
  }
  return requests;
}

void Conversation::Clear() {
  Close();
  is_busy_ = false;
  proposal_.reset();
  known_tabs_.clear();
  messages_.clear();
  choice_.reset();
  picture_.clear();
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
      // The browser closed in the middle of it.
      if (base::DictValue* const task = message.GetDict().FindDict(kTask)) {
        const std::string* const state = task->FindString(kState);
        if (!state || *state == kWorking) {
          task->Set(kState, kFailed);
        }
      }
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
  // What can use the browser and what can't aren't the same.
  if (process_ &&
      (open_choice_ != (turn_task_ ? turn_task_->choice : GetChoice()) ||
       (task_ ? task_->profile() : std::string()) !=
           (turn_task_ ? turn_task_->profile : std::string()))) {
    Close();
  }
  if (process_ || !turn_task_) {
    SendWith(std::move(prompt), std::move(pages), std::nullopt);
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&FindOtherServers, turn_task_->choice.program),
      base::BindOnce(&Conversation::SendWith, turn_factory_.GetWeakPtr(),
                     std::move(prompt), std::move(pages)));
}

void Conversation::SendWith(
    Prompt prompt,
    std::vector<SharedPage> pages,
    std::optional<std::vector<std::string>> other_servers) {
  const bool is_new = !process_;
  if (const std::string_view error = Open(std::move(other_servers));
      !error.empty()) {
    Fail(error);
    return;
  }
  if (task_) {
    task_->SetMode(turn_task_->mode);
    task_->Begin();
    task_->Give(std::exchange(given_tab_, tabs::TabHandle::Null()));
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
      BuildPrompt(prompt, base::HexEncode(base::RandBytesAsVector(8))),
      picture_);
  Flush();
}

std::string_view Conversation::Open(
    std::optional<std::vector<std::string>> other_servers) {
  idle_timer_.Stop();
  if (process_) {
    return std::string_view();
  }
  const AgentChoice choice = turn_task_ ? turn_task_->choice : GetChoice();
  const base::FilePath path = service_->GetPath(choice.program);
  if (path.empty()) {
    return "missing";
  }
  AgentLaunch launch;
  if (turn_task_) {
    if (!CanUseBrowser(choice.program) || !other_servers) {
      return "not_isolated";
    }
    auto task =
        AgentTask::Create(service_->GetAgents(), choice.program,
                          turn_task_->profile, turn_task_->mode,
                          base::BindRepeating(&Conversation::OnTaskChanged,
                                              base::Unretained(this)));
    if (!task.has_value()) {
      return task.error();
    }
    task_ = std::move(*task);
    BrowserAccess access;
    access.bridge = service_->GetBridge();
    access.key = task_->key();
    access.other_servers = std::move(*other_servers);
    access.tools = base::WriteJson(AgentTask::GetTools()).value_or("");
    const std::string instructions = GetTaskInstructions();
    launch = GetTaskLaunch(choice, path, service_->GetTasksDirectory(space_),
                           instructions, access);
    protocol_ = AgentProtocol::Create(choice, launch.directory, instructions,
                                      AgentTask::GetTools());
  } else {
    launch = GetConversationLaunch(
        choice, path, service_->GetProgramsDirectory(), GetAiInstructions());
    protocol_ =
        AgentProtocol::Create(choice, launch.directory, GetAiInstructions());
  }
  open_choice_ = choice;
  has_told_id_ = false;
  process_ = std::make_unique<AgentProcess>(
      std::move(launch),
      // They go with the process.
      base::BindRepeating(&Conversation::OnLine, base::Unretained(this)),
      base::BindOnce(&Conversation::OnExit, base::Unretained(this)));
  protocol_->Start(/*only_models=*/false);
  return std::string_view();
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
  std::vector<AgentToolCall> calls = protocol_->TakeToolCalls();
  Flush();
  for (const AgentEvent& event : events) {
    if (!is_busy_ && event.type != AgentEvent::Type::kNotIsolated) {
      continue;
    }
    switch (event.type) {
      case AgentEvent::Type::kText:
        answer_ += event.text;
        // In a task, it isn't known until the end whether it's the answer.
        if (!task_ && !update_timer_.IsRunning()) {
          update_timer_.Start(
              FROM_HERE, kUpdateDelay,
              base::BindOnce(&Conversation::UpdateAnswer,
                             base::Unretained(this), /*is_complete=*/false));
        }
        break;
      case AgentEvent::Type::kTool:
        if (!answer_.empty()) {
          said_ = std::exchange(answer_, std::string());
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
  for (AgentToolCall& call : calls) {
    if (is_busy_ && task_) {
      task_->CallTool(std::move(call),
                      base::BindOnce(&Conversation::OnToolCalled,
                                     turn_factory_.GetWeakPtr()));
    }
  }
}

void Conversation::OnToolCalled(const base::Value& id,
                                const AgentToolResult& result) {
  if (protocol_) {
    protocol_->AnswerTool(id, result);
    Flush();
  }
}

void Conversation::OnTaskChanged() {
  if (!is_busy_ || !turn_task_) {
    return;
  }
  if (const Agent* const agent = task_->GetAgent();
      agent && agent->order() == Agent::Order::kStop) {
    // From the window with what it does, for example.
    Stop();
    return;
  }
  UpdateTask(kWorking);
  service_->NotifyAnswerChanged(space_, GetAnswer());
}

void Conversation::UpdateTask(std::string_view state) {
  base::DictValue* const shown = GetAnswer().FindDict(kTask);
  if (!shown || !turn_task_) {
    return;
  }
  shown->Set(kState, state);
  if (task_) {
    if (state != kWorking) {
      task_->End();
    }
    shown->Merge(task_->Describe());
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
  if (turn_task_ && answer_.empty()) {
    answer_ = std::move(said_);
  }
  UpdateAnswer(/*is_complete=*/true);
  is_busy_ = false;
  if (turn_task_) {
    UpdateTask(kDone);
    idle_timer_.Start(FROM_HERE, kTimeOpen, this, &Conversation::Close);
    NotifyChanged();
    return;
  }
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
    UpdateTask(kFailed);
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
    task_.reset();
    return;
  }
  service_->CleanUp(open_choice_.program, protocol_->conversation());
  protocol_.reset();
  AgentProcess::CloseSoon(std::move(process_));
  // After it, what the program asks for is refused.
  task_.reset();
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
    GetAnswer().Set(
        kText, turn_task_ ? answer_ : SplitProposal(answer_, is_complete).text);
    service_->NotifyAnswerChanged(space_, GetAnswer());
  }
}

void Conversation::NotifyChanged() {
  service_->NotifyConversationChanged(space_);
}

}  // namespace munkin
