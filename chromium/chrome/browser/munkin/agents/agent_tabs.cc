// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_tabs.h"

#include <algorithm>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"

namespace munkin {

std::vector<AgentTab> GetAgentTabs(
    Profile* profile,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere) {
  std::vector<AgentTab> tabs;
  SpacesService* const spaces = SpacesServiceFactory::GetForProfile(profile);
  if (!spaces) {
    return tabs;
  }
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&](BrowserWindowInterface* browser) {
        if (!spaces->GetOrCreate(browser)) {
          return true;
        }
        const TabStripModel* const model = browser->GetTabStripModel();
        for (int i = 0; i < model->count(); ++i) {
          tabs::TabInterface* const tab = model->GetTabAtIndex(i);
          const std::string space = TabSpaces::GetSpace(tab);
          if (space.empty() && !tab->IsPinned()) {
            continue;
          }
          const GURL& url = tab->GetContents()->GetLastCommittedURL();
          if (const std::optional<SiteDecision> decision =
                  DecideTab(url, space, permissions, blocked_everywhere)) {
            tabs.push_back({tab, space, url, *decision});
          }
        }
        return true;
      });
  return tabs;
}

std::optional<AgentTab> FindAgentTab(
    Profile* profile,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere,
    int id) {
  for (AgentTab& tab : GetAgentTabs(profile, permissions, blocked_everywhere)) {
    if (tab.tab->GetHandle().raw_value() == id) {
      return std::move(tab);
    }
  }
  return std::nullopt;
}

}  // namespace munkin
