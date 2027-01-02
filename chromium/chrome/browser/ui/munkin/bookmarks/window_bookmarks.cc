// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/window_bookmarks.h"

#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "chrome/browser/bookmarks/bookmark_bar_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/helium/helium_layout_state_controller.h"
#include "chrome/browser/ui/munkin/bookmarks/bookmark_prefs.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/common/pref_names.h"
#include "components/bookmarks/common/bookmark_bar_visibility_state.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/search/ntp_features.h"

namespace munkin {

namespace {

bool IsBarAlwaysShown(const PrefService& prefs) {
  return base::FeatureList::IsEnabled(
             ntp_features::kNtpSimplificationBookmarkBar)
             ? prefs.GetInteger(
                   bookmarks::prefs::kBookmarkBarVisibilityState) ==
                   static_cast<int>(
                       bookmarks::BookmarkBarVisibilityState::kAlwaysShow)
             : prefs.GetBoolean(bookmarks::prefs::kShowBookmarkBar);
}

bool HasBookmarksButton(BrowserWindowInterface* browser) {
  return HasVerticalTabs(browser) && !browser->GetProfile()->IsGuestSession();
}

}  // namespace

bool HasVerticalTabs(BrowserWindowInterface* browser) {
  if (const auto* const tab_strip_state =
          tabs::VerticalTabStripStateController::From(browser)) {
    return tab_strip_state->ShouldDisplayVerticalTabs();
  }
  // The bookmarks bar asks before the window has one.
  return browser->GetProfile()->GetPrefs()->GetInteger(prefs::kHeliumLayout) ==
         static_cast<int>(HeliumLayoutType::kVertical);
}

bool AreTabGroupsInBookmarksBar(BrowserWindowInterface* browser) {
  return chrome::ShouldShowTabGroupsInBookmarkBar(browser->GetProfile()) &&
         !HasVerticalTabs(browser);
}

std::optional<bool> IsBookmarksBarOpen(BrowserWindowInterface* browser) {
  if (!HasBookmarksButton(browser)) {
    return std::nullopt;
  }
  const PrefService& prefs = *browser->GetProfile()->GetPrefs();
  if (prefs.GetBoolean(kVerticalBookmarksPref)) {
    return false;
  }
  if (prefs.GetBoolean(kAutoHideBookmarksPref)) {
    const auto* const bookmarks = WindowBookmarks::From(browser);
    return bookmarks && bookmarks->IsOpen();
  }
  return IsBarAlwaysShown(prefs);
}

DEFINE_USER_DATA(WindowBookmarks);

WindowBookmarks::WindowBookmarks(BrowserWindowInterface* browser)
    : browser_(*browser),
      is_column_open_(browser->GetProfile()->GetPrefs()->GetBoolean(
          kBookmarksColumnOpenPref)),
      scoped_data_holder_(browser->GetUnownedUserDataHost(), *this) {
  pref_registrar_.Init(browser->GetProfile()->GetPrefs());
  for (const char* pref : {kVerticalBookmarksPref, kAutoHideBookmarksPref}) {
    pref_registrar_.Add(pref,
                        base::BindRepeating(&WindowBookmarks::OnPlaceChanged,
                                            base::Unretained(this)));
  }
  for (const char* pref : {bookmarks::prefs::kBookmarkBarVisibilityState,
                           bookmarks::prefs::kShowBookmarkBar}) {
    pref_registrar_.Add(pref, base::BindRepeating(
                                  [](WindowBookmarks* bookmarks) {
                                    bookmarks->changed_callbacks_.Notify();
                                  },
                                  base::Unretained(this)));
  }
  mode_subscription_ = tabs::VerticalTabStripStateController::From(browser)
                           ->RegisterOnModeChanged(base::BindRepeating(
                               [](WindowBookmarks* bookmarks,
                                  tabs::VerticalTabStripStateController*) {
                                 bookmarks->is_revealed_ = false;
                                 bookmarks->changed_callbacks_.Notify();
                               },
                               base::Unretained(this)));
}

WindowBookmarks::~WindowBookmarks() = default;

// static
WindowBookmarks* WindowBookmarks::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

bool WindowBookmarks::HasButton() const {
  return HasBookmarksButton(&browser_.get());
}

bool WindowBookmarks::IsInColumn() const {
  return HasButton() &&
         pref_registrar_.prefs()->GetBoolean(kVerticalBookmarksPref);
}

bool WindowBookmarks::IsAutoHide() const {
  return HasButton() &&
         pref_registrar_.prefs()->GetBoolean(kAutoHideBookmarksPref);
}

bool WindowBookmarks::IsOpen() const {
  if (IsAutoHide()) {
    return is_revealed_;
  }
  return IsInColumn() ? is_column_open_
                      : IsBarAlwaysShown(*pref_registrar_.prefs());
}

void WindowBookmarks::SetOpen(bool open) {
  if (IsOpen() == open) {
    return;
  }
  if (IsAutoHide()) {
    is_revealed_ = open;
  } else if (IsInColumn()) {
    is_column_open_ = open;
    pref_registrar_.prefs()->SetBoolean(kBookmarksColumnOpenPref, open);
  } else {
    // Tells everyone that it has changed, as in the rest of the windows.
    chrome::ToggleBookmarkBarWhenVisible(browser_->GetProfile());
    return;
  }
  changed_callbacks_.Notify();
}

base::CallbackListSubscription WindowBookmarks::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

void WindowBookmarks::OnPlaceChanged() {
  is_revealed_ = false;
  // Whoever moves the bookmarks wants to see where they go.
  if (HasButton() && !IsAutoHide() && browser_->IsActive()) {
    SetOpen(true);
  }
  changed_callbacks_.Notify();
}

bool ToggleBookmarks(BrowserWindowInterface* browser) {
  WindowBookmarks* const bookmarks = WindowBookmarks::From(browser);
  if (!bookmarks || !bookmarks->HasButton()) {
    return false;
  }
  bookmarks->SetOpen(!bookmarks->IsOpen());
  return true;
}

}  // namespace munkin
