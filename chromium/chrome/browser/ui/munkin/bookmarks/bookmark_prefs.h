// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PREFS_H_

class PrefRegistrySimple;

namespace munkin {

// Whether the bookmarks go in a column next to the vertical tabs, instead of in
// the bookmarks bar. They're never in both.
inline constexpr char kVerticalBookmarksPref[] = "munkin.bookmarks.column";
// Whether they hide on their own, in the column or in the bar.
inline constexpr char kAutoHideBookmarksPref[] = "munkin.bookmarks.auto_hide";
// Whether the column is open in a new window, if it doesn't hide.
inline constexpr char kBookmarksColumnOpenPref[] =
    "munkin.bookmarks.column_open";
inline constexpr char kBookmarksColumnWidthPref[] =
    "munkin.bookmarks.column_width";
// The ids of the folders that are open in the column.
inline constexpr char kOpenBookmarkFoldersPref[] =
    "munkin.bookmarks.open_folders";

void RegisterBookmarkPrefs(PrefRegistrySimple* registry);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PREFS_H_
