// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/space_tabs.h"

#include <optional>
#include <utility>

#include "base/auto_reset.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/scoped_tabbed_browser_displayer.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// Opens `url`, or adds `contents` if there are.
void Open(Profile* profile,
          const std::string& space,
          const GURL& url,
          std::unique_ptr<content::WebContents> contents) {
  chrome::ScopedTabbedBrowserDisplayer displayer(profile);
  BrowserWindowInterface* const browser = displayer.browser_window_interface();
  if (!browser) {
    return;
  }
  SpacesService* const service = SpacesServiceFactory::GetForProfile(profile);
  WindowSpaces* const spaces =
      service ? service->GetOrCreate(browser) : nullptr;
  const std::optional<size_t> index =
      spaces ? service->GetIndex(space) : std::nullopt;
  std::optional<base::AutoReset<std::optional<std::string>>> new_tabs;
  if (index) {
    new_tabs.emplace(spaces->PutNewTabsIn(space));
  }
  NavigateParams params(browser, url, ui::PAGE_TRANSITION_LINK);
  params.disposition = ui::mojom::WindowOpenDisposition::kNewForegroundTab;
  if (contents) {
    params.contents_to_insert = std::move(contents);
  } else if (index) {
    params.storage_partition_config =
        GetNewTabPartition(profile, service->spaces()[*index]);
  }
  Navigate(&params);
}

}  // namespace

void OpenTabInSpace(Profile* profile,
                    const std::string& space,
                    const GURL& url) {
  Open(profile, space, url, nullptr);
}

void AddTabInSpace(Profile* profile,
                   const std::string& space,
                   std::unique_ptr<content::WebContents> contents) {
  const GURL url = contents->GetVisibleURL();
  Open(profile, space, url, std::move(contents));
}

void ActivateTab(tabs::TabInterface* tab) {
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  TabStripModel* const model = browser->GetTabStripModel();
  model->ActivateTabAt(model->GetIndexOfTab(tab));
  browser->GetWindow()->Activate();
}

}  // namespace munkin
