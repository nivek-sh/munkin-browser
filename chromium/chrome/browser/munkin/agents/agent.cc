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
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/browser/munkin/agents/tool_answer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kTimeBetweenUses = base::Minutes(1);

std::string_view GetAccessName(SpaceAccess access) {
  return access == SpaceAccess::kAct ? "act" : "read";
}

}  // namespace

Agent::Agent(AgentsService* service,
             std::string program,
             std::string profile,
             std::string client)
    : service_(*service),
      program_(std::move(program)),
      profile_(std::move(profile)),
      client_(std::move(client)),
      page_tools_(
          service,
          base::BindRepeating(&Agent::GetProfile, base::Unretained(this))) {}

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
                    // There's no way to ask the person yet.
                    .Set("other_sites", "blocked"));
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
    base::DictValue value = base::DictValue().Set(
        "id", FormatTabId(tab.tab->GetHandle().raw_value()));
    if (tab.space.empty()) {
      value.Set("pinned_in_all_spaces", true);
    } else {
      value.Set("space", tab.space);
    }
    const bool is_allowed = tab.decision == SiteDecision::kAllowed;
    value.Set("allowed", is_allowed);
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
