// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"

#include <map>
#include <optional>
#include <vector>

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/common/pinned_tab_container_view.h"
#include "chrome/browser/ui/views/tabs/common/split_tab_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "chrome/browser/ui/views/tabs/common/unpinned_tab_container_view.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"

namespace munkin {

namespace {

TabStripRegionView* GetTabStrip(BrowserWindowInterface* browser) {
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(browser);
  return browser_view ? browser_view->tab_strip_view() : nullptr;
}

bool IsVertical(TabStripRegionView* tab_strip) {
  return views::IsViewClass<TabStripView>(tab_strip->GetTabStripView());
}

}  // namespace

void UpdateListedTabs(BrowserWindowInterface* browser) {
  TabStripRegionView* const tab_strip = GetTabStrip(browser);
  if (!tab_strip || !IsVertical(tab_strip)) {
    return;
  }

  // The tab strip's layout and its drags skip the children that something else
  // has hidden. A child can be a tab, a split or a group.
  std::map<views::View*, bool> children;
  const TabStripModel* const model = browser->GetTabStripModel();
  for (tabs::TabInterface* tab : *model) {
    std::vector<views::View*> nested;
    views::View* view = tab_strip->GetTabAnchorView(tab->GetHandle());
    while (view &&
           !views::IsViewClass<UnpinnedTabContainerView>(view->parent()) &&
           !views::IsViewClass<PinnedTabContainerView>(view->parent())) {
      nested.push_back(view);
      view = view->parent();
    }
    if (!view) {
      continue;
    }
    // What's inside a closed folder is hidden too, except for what's viewed.
    const Folders::Look folder =
        tab->GetGroup() ? Folders::GetLook(*tab->GetGroup()) : Folders::Look();
    const bool is_listed = !folder.is_in_closed || Folders::IsTabViewed(tab);
    children[view] |=
        is_listed && !folder.is_hidden && !TabSpaces::IsTabHidden(tab);

    // A tab that was hidden on its own, before entering a split or a group, is
    // only hidden with it from then on. Collapsed groups hide their tabs too.
    const bool is_collapsed =
        tab->GetGroup() && model->IsGroupCollapsed(*tab->GetGroup());
    for (views::View* inner : nested) {
      if (views::IsViewClass<SplitTabView>(inner->parent())) {
        inner->SetVisible(true);
      } else if (!is_collapsed) {
        inner->SetVisible(is_listed);
      }
    }
  }
  for (const auto& [child, visible] : children) {
    child->SetVisible(visible);
  }
}

void LayOutTab(BrowserWindowInterface* browser, const tabs::TabInterface* tab) {
  TabStripRegionView* const tab_strip = GetTabStrip(browser);
  if (tab_strip && IsVertical(tab_strip)) {
    if (views::View* const view =
            tab_strip->GetTabAnchorView(tab->GetHandle())) {
      view->InvalidateLayout();
    }
  }
}

void RepaintTab(BrowserWindowInterface* browser,
                const tabs::TabInterface* tab) {
  TabStripRegionView* const tab_strip = GetTabStrip(browser);
  if (views::View* const view =
          tab_strip ? tab_strip->GetTabAnchorView(tab->GetHandle()) : nullptr) {
    view->SchedulePaint();
  }
}

void LayOutListedTabs(BrowserWindowInterface* browser) {
  TabStripRegionView* const tab_strip = GetTabStrip(browser);
  if (tab_strip && !IsVertical(tab_strip)) {
    // Focusing a group hides the tabs outside of it, so this lays them out
    // again.
    tab_strip->OnTabGroupFocusChanged(std::nullopt, std::nullopt);
  }
}

}  // namespace munkin
