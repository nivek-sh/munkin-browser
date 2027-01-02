// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_WINDOW_BOOKMARKS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_WINDOW_BOOKMARKS_H_

#include <optional>
#include <string>

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/raw_ref.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;

namespace munkin {

bool HasVerticalTabs(BrowserWindowInterface* browser);

// Whether the bookmarks bar shows the saved tab groups. Vertical tabs have a
// button for them.
bool AreTabGroupsInBookmarksBar(BrowserWindowInterface* browser);

// Whether the bookmarks bar of `browser` is open, if that's for Munkin to say.
std::optional<bool> IsBookmarksBarOpen(BrowserWindowInterface* browser);

// Where the bookmarks of a window are, and whether they're open. They're in the
// bar above the page or in a column next to the tabs, never in both, and a
// button of the vertical tabs opens and closes them. Without vertical tabs
// there's no button, so the bar is as in Chromium.
//
// They may also hide on their own. Then they open over the page, and each
// window has its own. A window that can't have bookmarks doesn't have this.
class WindowBookmarks {
 public:
  DECLARE_USER_DATA(WindowBookmarks);

  explicit WindowBookmarks(BrowserWindowInterface* browser);
  WindowBookmarks(const WindowBookmarks&) = delete;
  WindowBookmarks& operator=(const WindowBookmarks&) = delete;
  ~WindowBookmarks();

  // Returns the one of `browser`, or null.
  static WindowBookmarks* From(BrowserWindowInterface* browser);

  // Whether there's a button for them. Nothing of the rest matters if not.
  bool HasButton() const;
  bool IsInColumn() const;
  bool IsAutoHide() const;

  bool IsOpen() const;
  void SetOpen(bool open);

  // `callback` is called when the result of any of them changes.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

 private:
  void OnPlaceChanged();

  const raw_ref<BrowserWindowInterface> browser_;
  // Of the ones that hide on their own.
  bool is_revealed_ = false;
  // Of the column that doesn't. A new window starts as the last one that
  // changed.
  bool is_column_open_ = false;

  PrefChangeRegistrar pref_registrar_;
  base::CallbackListSubscription mode_subscription_;
  base::RepeatingClosureList changed_callbacks_;
  ui::ScopedUnownedUserData<WindowBookmarks> scoped_data_holder_;
};

// Opens the bookmarks of `browser`, or closes them. Returns false if that's for
// Chromium to do.
bool ToggleBookmarks(BrowserWindowInterface* browser);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_WINDOW_BOOKMARKS_H_
