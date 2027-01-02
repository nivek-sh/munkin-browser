// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/start/start_tab.h"

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/search/centered_search.h"
#include "chrome/common/webui_url_constants.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/common/url_constants.h"

namespace munkin {

namespace {

bool IsSearchCentered(content::WebContents* contents) {
  return Profile::FromBrowserContext(contents->GetBrowserContext())
      ->GetPrefs()
      ->GetBoolean(kCenteredSearchPref);
}

}  // namespace

bool IsUnusedNewTab(const tabs::TabInterface* tab) {
  return tab && !tab->IsPinned() &&
         tab->GetContents()->GetVisibleURL() == chrome::kChromeUINewTabURL &&
         !tab->GetContents()->GetController().CanGoBack();
}

bool IsStartTab(const tabs::TabInterface* tab) {
  if (!IsUnusedNewTab(tab) || !tab->IsActivated() || tab->GetGroup() ||
      tab->IsSplit()) {
    return false;
  }
  content::WebContents* const contents = tab->GetContents();
  // An extension can put its own page there, and then it isn't empty.
  const content::NavigationEntry* const entry =
      contents->GetController().GetLastCommittedEntry();
  if (entry && !entry->IsInitialEntry() &&
      !entry->GetURL().SchemeIs(content::kChromeUIScheme)) {
    return false;
  }
  // Without the search in the center, the empty tab is the one to write from.
  return IsSearchCentered(contents);
}

bool LeavesStartTab(const tabs::TabInterface* tab, bool is_user_closing) {
  if (!tab || IsUnusedNewTab(tab)) {
    return false;
  }
  content::WebContents* const contents = tab->GetContents();
  // A window that opened only to download something goes away by itself.
  if (!is_user_closing && contents->GetController().IsInitialNavigation()) {
    return false;
  }
  return IsSearchCentered(contents);
}

}  // namespace munkin
