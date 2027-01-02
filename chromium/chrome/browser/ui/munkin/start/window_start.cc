// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/start/window_start.h"

#include <algorithm>
#include <memory>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/center/center_bubble.h"
#include "chrome/browser/ui/munkin/search/centered_search.h"
#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/munkin/start/start_tab.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/multi_contents_view.h"
#include "content/public/browser/navigation_handle.h"
#include "ui/base/class_property.h"

DEFINE_UI_CLASS_PROPERTY_TYPE(munkin::WindowStart*)

namespace munkin {

namespace {

DEFINE_OWNED_UI_CLASS_PROPERTY_KEY(WindowStart, kWindowStartKey)

}  // namespace

DEFINE_USER_DATA(WindowStart);

WindowStart::WindowStart(BrowserView* browser_view,
                         BrowserWindowInterface* browser)
    : browser_view_(*browser_view),
      browser_(*browser),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  browser->GetTabStripModel()->AddObserver(this);
  pref_registrar_.Init(browser->GetProfile()->GetPrefs());
  pref_registrar_.Add(
      kCenteredSearchPref,
      base::BindRepeating(&WindowStart::Update, base::Unretained(this)));
  active_subscription_ = browser->RegisterDidBecomeActive(base::BindRepeating(
      &WindowStart::OnBecameActive, base::Unretained(this)));
}

WindowStart::~WindowStart() = default;

// static
void WindowStart::AddTo(BrowserView* browser_view,
                        BrowserWindowInterface* browser) {
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
    browser_view->SetProperty(
        kWindowStartKey, std::make_unique<WindowStart>(browser_view, browser));
  }
}

// static
WindowStart* WindowStart::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

void WindowStart::OnSearchNeeded() {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowStart::OfferSearch, weak_factory_.GetWeakPtr(),
                     /*is_needed=*/true));
}

void WindowStart::OnSearchShown() {
  TabStripModel* const model = browser_->GetTabStripModel();
  offered_tab_ = model->empty() ? tabs::TabHandle::Null()
                                : model->GetActiveTab()->GetHandle();
}

void WindowStart::OnSearchDismissed() {
  // What has been chosen, if anything, may still be opening.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&WindowStart::CloseIfDismissed,
                                weak_factory_.GetWeakPtr()));
}

void WindowStart::CloseIfDismissed() {
  TabStripModel* const model = browser_->GetTabStripModel();
  tabs::TabInterface* const active =
      model->empty() ? nullptr : model->GetActiveTab();
  // It can have closed to show another one.
  if (!IsStartTab(active) || model->closing_all() ||
      CenterBubbleView::From(&browser_.get())) {
    return;
  }
  // The pinned ones may be asleep, and nobody has asked for them.
  if (std::ranges::any_of(*model, [&](const tabs::TabInterface* tab) {
        return tab != active && !tab->IsPinned() &&
               !TabSpaces::IsTabHidden(tab);
      })) {
    active->Close();
  }
}

void WindowStart::OnTabStripModelChanged(
    TabStripModel* tab_strip_model,
    const TabStripModelChange& change,
    const TabStripSelectionChange& selection) {
  if (tab_strip_model->empty() || tab_strip_model->closing_all()) {
    content::WebContentsObserver::Observe(nullptr);
    return;
  }
  if (!selection.active_tab_changed()) {
    return;
  }
  content::WebContentsObserver::Observe(selection.new_contents);
  if (start_tab_ != tabs::TabHandle::Null()) {
    // The model can't change until it has told everyone about this.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&WindowStart::CloseIfLeft,
                                  weak_factory_.GetWeakPtr(), start_tab_));
  }
  UpdateSoon();
}

void WindowStart::OnSplitTabChanged(const SplitTabChange& change) {
  UpdateSoon();
}

void WindowStart::TabGroupedStateChanged(
    TabStripModel* tab_strip_model,
    std::optional<tab_groups::TabGroupId> old_group,
    std::optional<tab_groups::TabGroupId> new_group,
    tabs::TabInterface* tab,
    int index) {
  UpdateSoon();
}

void WindowStart::DidStartNavigation(content::NavigationHandle* navigation) {
  // It's no longer one as soon as the person goes somewhere.
  if (navigation->IsInPrimaryMainFrame()) {
    Update();
  }
}

void WindowStart::DidFinishNavigation(content::NavigationHandle* navigation) {
  if (navigation->IsInPrimaryMainFrame()) {
    Update();
  }
}

void WindowStart::OnBecameActive(BrowserWindowInterface* browser) {
  // The window is still changing.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowStart::OfferSearch, weak_factory_.GetWeakPtr(),
                     /*is_needed=*/false));
}

void WindowStart::OfferSearch(bool is_needed) {
  TabStripModel* const model = browser_->GetTabStripModel();
  if (model->empty() || model->closing_all()) {
    return;
  }
  const tabs::TabInterface* const active = model->GetActiveTab();
  // A window that wasn't active may have a start tab still without it.
  if ((is_needed ||
       (IsStartTab(active) && active->GetHandle() != offered_tab_)) &&
      browser_view_->GetWidget()->ShouldPaintAsActive() &&
      !CenterBubbleView::From(&browser_.get())) {
    ShowCenteredSearch(&browser_.get(), SearchTarget::kCurrentTab);
  }
}

void WindowStart::Update() {
  TabStripModel* const model = browser_->GetTabStripModel();
  if (model->empty() || model->closing_all()) {
    return;
  }
  tabs::TabInterface* const active = model->GetActiveTab();
  const tabs::TabHandle start_tab =
      IsStartTab(active) ? active->GetHandle() : tabs::TabHandle::Null();
  if (start_tab == start_tab_) {
    return;
  }
  start_tab_ = start_tab;
  UpdateListedTabs(&browser_.get());
  LayOutListedTabs(&browser_.get());
  browser_view_->multi_contents_view()->UpdateStartTab();
  // A page that it was showing may still be giving the focus back.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowStart::OfferSearch, weak_factory_.GetWeakPtr(),
                     /*is_needed=*/false));
}

void WindowStart::UpdateSoon() {
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&WindowStart::Update, weak_factory_.GetWeakPtr()));
}

void WindowStart::CloseIfLeft(tabs::TabHandle handle) {
  TabStripModel* const model = browser_->GetTabStripModel();
  tabs::TabInterface* const tab = handle.Get();
  if (!tab || model->closing_all() || model->count() < 2 ||
      model->GetIndexOfTab(tab) == TabStripModel::kNoTab ||
      tab->IsActivated() || tab->GetGroup() || tab->IsSplit() ||
      !IsUnusedNewTab(tab)) {
    return;
  }
  // Not one of the recently closed ones, because there was nothing in it.
  model->CloseWebContentsAt(model->GetIndexOfTab(tab),
                            TabCloseTypes::CLOSE_NONE);
}

}  // namespace munkin
