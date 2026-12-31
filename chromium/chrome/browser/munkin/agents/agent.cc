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
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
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
      questions_(service->GetPatience(program_),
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

void Agent::OnSettingsChanged() {
  page_tools_.pages().CloseNotAllowed();
  ShareQuestion();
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

void Agent::CallTool(const std::string& tool,
                     base::DictValue arguments,
                     CallToolCallback callback) {
  AgentSettings& settings = service_->settings();
  const AgentProfile* const profile = GetProfile();
  const AuthorizedProgram* const program = settings.FindProgram(program_);
  const base::Time now = base::Time::Now();
  AgentLogEntry entry;
  entry.time = now;
  entry.program = program ? program->name : std::string();
  entry.profile = profile ? profile->name : std::string();
  entry.tool = tool;
  ToolAnswer answer(service_->GetWeakPtr(), std::move(entry),
                    std::move(callback));
  if (!profile) {
    answer.Fail("not_authorized",
                "The person has changed what this program can do in Munkin.");
    return;
  }
  if (questions_.is_paused()) {
    answer.Fail("paused", kPausedMessage);
    return;
  }
  if (now - program->last_used > kTimeBetweenUses) {
    settings.SetUsed(program_, now);
  }

  if (tool == "spaces_list") {
    ListSpaces(*profile, std::move(answer));
  } else if (tool == "tabs_list") {
    ListTabs(*profile, arguments, std::move(answer));
  } else {
    page_tools_.Call(tool, arguments, std::move(answer));
  }
}

void Agent::OnReplied(const AgentQuestion& question,
                      const AgentAnswer& answer) {
  using Kind = AgentQuestion::Kind;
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

  AgentProfile profile = *current;
  if (is_site && (answer.reply == AgentReply::kAlways ||
                  answer.reply == AgentReply::kNever)) {
    for (auto& [space, permissions] : profile.spaces) {
      // A tab that is pinned in all the spaces is in none.
      if (permissions.access == SpaceAccess::kNone ||
          (!question.space.empty() && question.space != space)) {
        continue;
      }
      std::vector<std::string>& sites = answer.reply == AgentReply::kAlways
                                            ? permissions.allowed_sites
                                            : permissions.blocked_sites;
      if (!std::ranges::contains(sites, site)) {
        sites.push_back(site);
      }
    }
  } else if (question.kind == Kind::kUpload &&
             (answer.reply == AgentReply::kAlways ||
              answer.reply == AgentReply::kAlwaysFolder)) {
    const base::FilePath path = answer.reply == AgentReply::kAlways
                                    ? answer.file
                                    : answer.file.DirName();
    if (!CanListPath(path)) {
      return;
    }
    profile.uploads = FileAccess::kListed;
    if (!std::ranges::contains(profile.files, path)) {
      profile.files.push_back(path);
    }
  }
  if (profile != *current) {
    // This may not be here after it.
    service_->settings().SaveProfile(profile);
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
                    .Set("other_sites", permissions->second.asks_for_others
                                            ? "ask"
                                            : "blocked"));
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
    const bool is_allowed = decision == SiteDecision::kAllowed;
    value.Set("allowed", is_allowed);
    if (decision == SiteDecision::kAsk) {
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
    pages.Append(
        base::DictValue()
            .Set("id", page->id())
            .Set("space", page->space())
            .Set("title", CleanPageText(base::UTF16ToUTF8(
                              page->web_contents()->GetTitle())))
            .Set("url", page->web_contents()->GetLastCommittedURL().spec()));
  }
  answer.Succeed(base::DictValue()
                     .Set("tabs", std::move(list))
                     .Set("your_pages", std::move(pages)));
}

}  // namespace munkin
