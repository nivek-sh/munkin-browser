// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/uuid.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/browser/munkin/agents/question_text.h"
#include "chrome/browser/munkin/agents/tool_answer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kTimeBetweenUses = base::Minutes(1);

// Nobody reads a question and answers it in less. Some programs say yes on
// their own when the person has let them do anything: T3 Code does it for
// Codex.
constexpr base::TimeDelta kTimeToAnswerInProgram = base::Seconds(1);

// How long after the last thing that it does an agent without pages may still
// be at it.
constexpr base::TimeDelta kTimeToRest = base::Minutes(1);

PageError MakeStoppedError() {
  return {"stopped",
          "The person has stopped you in Munkin, and your pages are closed. "
          "You can't do anything else there until they let you. Don't try "
          "again: tell them where you were."};
}

// Returns what the question of `kind` is about for what is written down, or
// empty for the ones that already are there because of their tool.
std::string_view GetLogName(AgentQuestion::Kind kind) {
  using Kind = AgentQuestion::Kind;
  switch (kind) {
    case Kind::kVisit:
    case Kind::kFrame:
      return "visit";
    case Kind::kRead:
      return "read";
    case Kind::kUse:
      return "use";
    case Kind::kSend:
      return "send";
    case Kind::kDialog:
      return "dialog";
    case Kind::kDownload:
      return "download";
    case Kind::kUpload:
      return "upload";
    case Kind::kHelp:
    case Kind::kPaused:
      return std::string_view();
  }
}

std::string_view GetLogName(AgentReply reply) {
  switch (reply) {
    case AgentReply::kNo:
      return "no";
    case AgentReply::kNever:
      return "never";
    case AgentReply::kOnce:
      return "once";
    case AgentReply::kWhileConnected:
      return "connected";
    case AgentReply::kAlways:
    case AgentReply::kAlwaysFolder:
      return "always";
  }
}

std::string_view GetAccessName(SpaceAccess access) {
  return access == SpaceAccess::kAct ? "act" : "read";
}

}  // namespace

Agent::Agent(AgentsService* service,
             std::string program,
             std::string profile,
             std::string client,
             mojo::PendingRemote<mojom::AgentProgram> asker)
    : service_(*service),
      program_(std::move(program)),
      profile_(std::move(profile)),
      client_(std::move(client)),
      log_id_(base::Uuid::GenerateRandomV4().AsLowercaseString()),
      steps_(base::BindRepeating(&AgentsService::OnActivity,
                                 base::Unretained(service))),
      questions_(service->GetPatience(program_),
                 base::BindRepeating(&Agent::Review, base::Unretained(this)),
                 base::BindRepeating(&Agent::OnReplied, base::Unretained(this)),
                 base::BindRepeating(&AgentsService::OnQuestionsChanged,
                                     base::Unretained(service))),
      page_tools_(
          service,
          &questions_,
          base::BindRepeating(&Agent::GetProfile, base::Unretained(this))) {
  if (asker) {
    asker_.Bind(std::move(asker));
  }
}

Agent::~Agent() {
  // The calls that the pages were working on have nobody to answer to.
  receiver_.reset();
}

mojo::PendingRemote<mojom::AgentHost> Agent::Bind(
    base::OnceClosure on_disconnect) {
  mojo::PendingRemote<mojom::AgentHost> remote =
      receiver_.BindNewPipeAndPassRemote();
  receiver_.set_disconnect_handler(std::move(on_disconnect));
  return remote;
}

const AgentProfile* Agent::GetProfile() const {
  const AgentSettings& settings = service_->settings();
  const AuthorizedProgram* const program = settings.FindProgram(program_);
  if (!settings.is_on() || !program) {
    return nullptr;
  }
  if (profile_.empty() || profile_ == program->profile) {
    return settings.FindProfile(program->profile);
  }
  return std::ranges::contains(program->other_profiles, profile_)
             ? settings.FindProfile(profile_)
             : nullptr;
}

bool Agent::IsSameAs(const std::string& program,
                     const std::string& profile,
                     const std::string& client) const {
  return program_ == program && profile_ == profile && client_ == client;
}

void Agent::OnProgramGone() {
  gone_time_ = base::TimeTicks::Now();
  // First, because what waited has nobody to answer to.
  receiver_.reset();
  asker_.reset();
  shared_question_ = 0;
  answers_alone_ = false;
  waiting_calls_.clear();
  questions_.ForgetAll();
  page_tools_.OnProgramGone();
}

void Agent::ComeBack(mojo::PendingRemote<mojom::AgentProgram> asker) {
  if (asker) {
    asker_.Bind(std::move(asker));
  }
}

void Agent::Work() {
  order_ = Order::kWork;
  if (questions_.is_paused()) {
    questions_.Reply(questions_.pending()->id, AgentReply::kOnce);
  }
  for (auto& [id, call] : std::exchange(waiting_calls_, {})) {
    CallNow(call.tool, call.arguments, std::move(call.answer));
  }
  service_->OnActivity();
}

void Agent::Wait() {
  if (order_ == Order::kWork) {
    order_ = Order::kWait;
    service_->OnActivity();
  }
}

void Agent::Stop() {
  order_ = Order::kStop;
  waiting_calls_.clear();
  questions_.ForgetAll();
  page_tools_.pages().CloseAll(MakeStoppedError());
  service_->OnActivity();
}

bool Agent::IsWorking() const {
  return is_connected() && order_ != Order::kStop && HasStarted() &&
         !is_resting_ &&
         (!page_tools_.pages().pages().empty() || steps_.IsBusy() ||
          base::Time::Now() - steps_.all().back().entry.time < kTimeToRest);
}

base::ScopedClosureRunner Agent::Watch() {
  ++watchers_;
  pages().set_is_watched(true);
  for (const std::unique_ptr<AgentPage>& page : pages().pages()) {
    // They may be asleep.
    page->Use();
  }
  return base::ScopedClosureRunner(
      base::BindOnce(&Agent::StopWatching, weak_factory_.GetWeakPtr()));
}

void Agent::StopWatching() {
  pages().set_is_watched(--watchers_ > 0);
  if (!watchers_ && !is_connected()) {
    service_->ForgetGone();
  }
}

AgentPage* Agent::GetCurrentPage() {
  const std::vector<std::unique_ptr<AgentPage>>& all = pages().pages();
  for (auto page = all.rbegin(); page != all.rend(); ++page) {
    if ((*page)->helper()) {
      return page->get();
    }
  }
  for (auto step = steps_.all().rbegin(); step != steps_.all().rend(); ++step) {
    if (AgentPage* const page = pages().Find(step->page)) {
      return page;
    }
  }
  return all.empty() ? nullptr : all.back().get();
}

void Agent::TakeTab(tabs::TabInterface* tab) {
  const AuthorizedProgram* const program =
      service_->settings().FindProgram(program_);
  const AgentPage& page = pages().TakeTab(
      tab, base::UTF8ToUTF16(program ? program->name : client_));
  AgentStep step;
  step.entry = CreateLogEntry(base::Time::Now());
  step.entry.tool = kGivenTab;
  step.entry.space = page.space();
  step.entry.site = page.web_contents()->GetLastCommittedURL().host();
  step.page = page.id();
  step.is_done = true;
  steps_.Put(step);
  service_->log().Add(std::move(step.entry));
}

void Agent::OnSettingsChanged() {
  page_tools_.pages().CloseNotAllowed();
  UpdateMode();
  ShareQuestion();
}

void Agent::UpdateMode() {
  const AuthorizedProgram* const program =
      service_->settings().FindProgram(program_);
  const std::optional<AgentMode> mode =
      program ? program->mode : AgentMode::kSupervised;
  questions_.SetMode(
      mode.value_or(said_mode_.value_or(AgentMode::kSupervised)));
}

void Agent::ShareQuestion() {
  const AgentQuestion* const question = questions_.pending();
  const AuthorizedProgram* const program =
      service_->settings().FindProgram(program_);
  const AgentProfile* const profile = GetProfile();
  const bool can_ask = question && program && profile && asker_ &&
                       !answers_alone_ &&
                       CanAskInProgram(*question, program->ask_place);
  const int id = can_ask ? question->id : 0;
  if (id == shared_question_) {
    return;
  }
  if (shared_question_) {
    asker_->Forget();
  }
  shared_question_ = id;
  questions_.set_is_in_program(can_ask);
  if (can_ask) {
    asker_->Ask(GetQuestionForProgram(service_->profile(), *question,
                                      program->name, profile->name),
                mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                    base::BindOnce(&Agent::OnAnsweredInProgram,
                                   weak_factory_.GetWeakPtr(), id,
                                   base::TimeTicks::Now()),
                    mojom::ProgramAnswer::kNone));
  }
}

void Agent::OnAnsweredInProgram(int id,
                                base::TimeTicks time,
                                mojom::ProgramAnswer answer) {
  const AgentQuestion* const question = questions_.pending();
  if (id != shared_question_ || !question || question->id != id) {
    return;
  }
  // It's still in the browser.
  questions_.set_is_in_program(false);
  if (answer == mojom::ProgramAnswer::kNone) {
    return;
  }
  if (base::TimeTicks::Now() - time < kTimeToAnswerInProgram) {
    answers_alone_ = true;
    return;
  }
  AgentReply reply = AgentReply::kNo;
  if (answer == mojom::ProgramAnswer::kOnce) {
    reply = AgentReply::kOnce;
  } else if (answer == mojom::ProgramAnswer::kWhileConnected) {
    reply = CanLastWhileConnected(*question) ? AgentReply::kWhileConnected
                                             : AgentReply::kOnce;
  }
  const base::FilePath file = question->file;
  // This may not be here after it.
  questions_.Reply(id, reply, file);
}

AgentLogEntry Agent::CreateLogEntry(base::Time time) const {
  const AgentProfile* const profile = GetProfile();
  const AuthorizedProgram* const program =
      service_->settings().FindProgram(program_);
  AgentLogEntry entry;
  entry.time = time;
  entry.agent = log_id_;
  entry.program = program ? program->name : std::string();
  entry.profile = profile ? profile->name : std::string();
  return entry;
}

void Agent::FollowsProgram(FollowsProgramCallback callback) {
  const AuthorizedProgram* const program =
      service_->settings().FindProgram(program_);
  std::move(callback).Run(program && !program->mode);
}

void Agent::CallTool(const std::string& tool,
                     base::DictValue arguments,
                     const std::optional<std::string>& mode,
                     CallToolCallback callback) {
  said_mode_ = mode ? FindAgentMode(*mode) : std::nullopt;
  UpdateMode();
  AgentSettings& settings = service_->settings();
  const AgentProfile* const profile = GetProfile();
  const AuthorizedProgram* const program = settings.FindProgram(program_);
  const base::Time now = base::Time::Now();
  AgentLogEntry entry = CreateLogEntry(now);
  entry.tool = tool;
  ToolAnswer answer(
      service_->GetWeakPtr(), std::move(entry),
      base::BindOnce(
          [](base::WeakPtr<Agent> agent, CallToolCallback callback,
             mojom::ToolResultPtr result) {
            if (agent && agent->order_ == Order::kStop && result->is_error) {
              // Whatever has happened to it, this is why.
              const PageError error = MakeStoppedError();
              result->texts = {base::StrCat({error.code, ": ", error.message})};
            }
            std::move(callback).Run(std::move(result));
          },
          weak_factory_.GetWeakPtr(), std::move(callback)));
  if (!profile) {
    answer.Fail("not_authorized",
                "The person has changed what this program can do in Munkin.");
    return;
  }
  if (order_ == Order::kStop) {
    answer.Fail(MakeStoppedError());
    return;
  }
  if (questions_.is_paused()) {
    answer.Fail("paused", kPausedMessage);
    return;
  }
  if (now - program->last_used > kTimeBetweenUses) {
    settings.SetUsed(program_, now);
  }

  if (order_ == Order::kWait) {
    const int call = ++last_waiting_call_;
    waiting_calls_.emplace(
        call, WaitingCall{tool, std::move(arguments), std::move(answer)});
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&Agent::StopWaiting, weak_factory_.GetWeakPtr(), call),
        AgentQuestions::kTimeToWait);
    return;
  }
  CallNow(tool, arguments, std::move(answer));
}

void Agent::StopWaiting(int call) {
  if (auto waiting = waiting_calls_.extract(call)) {
    waiting.mapped().answer.Fail(
        "paused",
        "The person has paused you, and hasn't let you go on yet. Call the "
        "tool again to wait for them, or stop and tell them.");
  }
}

void Agent::CallNow(const std::string& tool,
                    const base::DictValue& arguments,
                    ToolAnswer answer) {
  const AgentProfile* const profile = GetProfile();
  if (!profile) {
    return;
  }
  if (const std::string* const page = arguments.FindString("page")) {
    answer.SetPage(*page);
  }
  answer.ShowIn(steps_.GetWeakPtr());
  if (tool == "spaces_list") {
    ListSpaces(*profile, std::move(answer));
  } else if (tool == "tabs_list") {
    ListTabs(*profile, arguments, std::move(answer));
  } else {
    page_tools_.Call(tool, arguments, std::move(answer));
  }
}

void Agent::Review(const AgentQuestion& question,
                   base::OnceCallback<void(bool)> callback) {
  service_->Review(*this, question, std::move(callback));
}

void Agent::OnReplied(const AgentQuestion& question,
                      const AgentAnswer& answer) {
  using Kind = AgentQuestion::Kind;
  if (const std::string_view name = GetLogName(question.kind); !name.empty()) {
    AgentLogEntry entry = CreateLogEntry(base::Time::Now());
    entry.tool = base::StrCat({kAsked, name});
    entry.space = question.space;
    entry.site = question.url.host();
    if (question.kind == Kind::kUpload) {
      const base::FilePath& file =
          answer.file.empty() ? question.file : answer.file;
      entry.element = file.BaseName().AsUTF8Unsafe();
    } else if (question.kind == Kind::kUse ||
               question.kind == Kind::kDownload) {
      // What the others have is the text of a page.
      entry.element = question.text;
    }
    switch (answer.by) {
      case AgentAnswer::By::kPerson:
        // One that Munkin runs is connected for as long as its conversation.
        entry.detail = answer.reply == AgentReply::kWhileConnected &&
                               service_->settings().IsOwnProgram(program_)
                           ? "conversation"
                           : GetLogName(answer.reply);
        break;
      case AgentAnswer::By::kMode:
        entry.detail =
            mode() == AgentMode::kFull ? kFullAccessReply : kModeReply;
        break;
      case AgentAnswer::By::kReview:
        entry.detail = kReviewReply;
        break;
    }
    service_->log().Add(std::move(entry));
  }
  const AgentProfile* const current = GetProfile();
  if (!current) {
    return;
  }
  // The answers that last are about the site.
  const bool is_site = CanLastWhileConnected(question);
  const std::string site =
      is_site ? GetAgentSiteOf(question.url) : std::string();
  if (is_site && answer.reply == AgentReply::kWhileConnected) {
    if (question.kind == Kind::kRead) {
      page_tools_.AllowToRead(question.space, site);
    } else {
      page_tools_.pages().AllowSite(question.space, site);
    }
    return;
  }

  // This may not be here after changing the profile.
  if (is_site && (answer.reply == AgentReply::kAlways ||
                  answer.reply == AgentReply::kNever)) {
    // A tab that is pinned in all the spaces is in none.
    service_->settings().AddSite(current->id, question.space, question.url,
                                 answer.reply == AgentReply::kAlways);
  } else if (question.kind == Kind::kUpload &&
             (answer.reply == AgentReply::kAlways ||
              answer.reply == AgentReply::kAlwaysFolder)) {
    const base::FilePath path = answer.reply == AgentReply::kAlways
                                    ? answer.file
                                    : answer.file.DirName();
    if (!CanListPath(path)) {
      return;
    }
    AgentProfile profile = *current;
    profile.uploads = FileAccess::kListed;
    if (!std::ranges::contains(profile.files, path)) {
      profile.files.push_back(path);
    }
    if (profile != *current) {
      service_->settings().SaveProfile(profile);
    }
  }
}

void Agent::ListSpaces(const AgentProfile& profile, ToolAnswer answer) {
  const std::vector<AgentTab> tabs = GetAgentTabs(
      service_->profile(), profile, service_->settings().blocked_sites());
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(service_->profile());
  base::ListValue list;
  for (size_t i = 0; spaces && i < spaces->spaces().size(); ++i) {
    const std::string& id = spaces->spaces()[i].id;
    const auto permissions = profile.spaces.find(id);
    if (permissions == profile.spaces.end() ||
        permissions->second.access == SpaceAccess::kNone) {
      continue;
    }
    base::ListValue sites;
    for (const std::string& site : permissions->second.allowed_sites) {
      sites.Append(site);
    }
    const auto count = std::ranges::count_if(tabs, [&](const AgentTab& tab) {
      return tab.space.empty() || tab.space == id;
    });
    list.Append(base::DictValue()
                    .Set("id", id)
                    .Set("name", spaces->GetDisplayName(i))
                    .Set("access", GetAccessName(permissions->second.access))
                    .Set("tabs", static_cast<int>(count))
                    .Set("allowed_sites", std::move(sites))
                    .Set("other_sites",
                         !permissions->second.asks_for_others ? "blocked"
                         : mode() == AgentMode::kSupervised   ? "ask"
                                                              : "allowed"));
  }
  answer.Succeed(base::DictValue()
                     .Set("profile", profile.name)
                     .Set("spaces", std::move(list)));
}

void Agent::ListTabs(const AgentProfile& profile,
                     const base::DictValue& arguments,
                     ToolAnswer answer) {
  const std::string* const space = arguments.FindString("space");
  if (space) {
    const auto permissions = profile.spaces.find(*space);
    if (permissions == profile.spaces.end() ||
        permissions->second.access == SpaceAccess::kNone) {
      // The same as for one that doesn't exist.
      answer.Fail("unknown_space",
                  "There's no space with this id. Use spaces_list to see the "
                  "ones that you can use.");
      return;
    }
    answer.SetPlace(*space, GURL());
  }
  base::ListValue list;
  for (const AgentTab& tab :
       GetAgentTabs(service_->profile(), profile,
                    service_->settings().blocked_sites())) {
    if (space && !tab.space.empty() && tab.space != *space) {
      continue;
    }
    const std::string id = FormatTabId(tab.tab->GetHandle().raw_value());
    base::DictValue value = base::DictValue().Set("id", id);
    if (tab.space.empty()) {
      value.Set("pinned_in_all_spaces", true);
    } else {
      value.Set("space", tab.space);
    }
    const SiteDecision decision =
        page_tools_.DecideToRead(id, tab.space, tab.url);
    AgentQuestion question(AgentQuestion::Kind::kRead);
    question.url = tab.url;
    const bool is_allowed =
        decision == SiteDecision::kAllowed ||
        (decision == SiteDecision::kAsk && CanAllowAlone(question, mode()));
    value.Set("allowed", is_allowed);
    if (decision == SiteDecision::kAsk && !is_allowed) {
      value.Set("can_ask", true);
    }
    if (is_allowed) {
      value.Set(
          "title",
          CleanPageText(base::UTF16ToUTF8(tab.tab->GetContents()->GetTitle())));
      value.Set("url", tab.url.spec());
    }
    list.Append(std::move(value));
  }
  base::ListValue pages;
  for (const std::unique_ptr<AgentPage>& page : page_tools_.pages().pages()) {
    if (space && page->space() != *space) {
      continue;
    }
    base::DictValue value =
        base::DictValue().Set("id", page->id()).Set("space", page->space());
    if (page_tools_.pages().GetTab(*page)) {
      value.Set("given_by_person", true);
    }
    const GURL& url = page->web_contents()->GetLastCommittedURL();
    if (page->helper()) {
      value.Set("used_by_person", true);
    } else if (!url.SchemeIsHTTPOrHTTPS() ||
               page_tools_.pages().Decide(page->space(), url, page.get()) ==
                   SiteDecision::kAllowed) {
      value.Set(
          "title",
          CleanPageText(base::UTF16ToUTF8(page->web_contents()->GetTitle())));
      value.Set("url", url.spec());
    }
    pages.Append(std::move(value));
  }
  answer.Succeed(base::DictValue()
                     .Set("tabs", std::move(list))
                     .Set("your_pages", std::move(pages)));
}

}  // namespace munkin
