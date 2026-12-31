// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_TABS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_TABS_H_

#include <optional>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "url/gurl.h"

class Profile;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

// A tab of the person that an agent can know about. It's only for the moment:
// the tab can go away at any time.
struct AgentTab {
  raw_ptr<tabs::TabInterface> tab = nullptr;
  // Empty if it's pinned in all of them.
  std::string space;
  GURL url;
  SiteDecision decision = SiteDecision::kBlocked;
};

// Returns the tabs of the spaces where `permissions` give access. There are
// none for the windows without spaces, like incognito ones.
std::vector<AgentTab> GetAgentTabs(
    Profile* profile,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere);

// Returns the one with the handle `id`, if it's one of them.
std::optional<AgentTab> FindAgentTab(
    Profile* profile,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere,
    int id);

// Returns the id of the space whose permissions count for `tab`, or an empty
// string if its window doesn't have any. A tab that is pinned in all of them is
// in the one that the window shows.
std::string GetSpaceToUse(Profile* profile, tabs::TabInterface* tab);

// Why an agent can't have a tab of the person.
enum class NoTab {
  // Nobody can: it isn't a page of the web, for example.
  kPage,
  // The person doesn't let it have any.
  kProfile,
  kSpace,
  kSite,
  kTooMany,
};

// Returns nothing if the person can give `tab` to an agent with `permissions`.
std::optional<NoTab> CheckTabToGive(
    Profile* profile,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere,
    tabs::TabInterface* tab);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_TABS_H_
