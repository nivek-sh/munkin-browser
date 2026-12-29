// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PLACE_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PLACE_H_

class PrefRegistrySimple;
class PrefService;

namespace bookmarks {
class BookmarkModel;
class BookmarkNode;
}  // namespace bookmarks

namespace munkin {

inline constexpr char kBookmarksColumnPref[] = "munkin.bookmarks.column";
inline constexpr char kBookmarksColumnWidthPref[] =
    "munkin.bookmarks.column_width";
// The ids of the folders that are open in the column.
inline constexpr char kOpenBookmarkFoldersPref[] =
    "munkin.bookmarks.open_folders";

// Where a bookmark of the bookmarks bar is shown while the column is on. Both
// places have the same bookmarks, so nothing moves when it's turned off.
enum class BookmarkPlace { kBar, kColumn };

void RegisterBookmarksColumnPrefs(PrefRegistrySimple* registry);

bool IsBookmarksColumnOn(const PrefService& prefs);
void ToggleBookmarksColumn(PrefService& prefs);

// The ones without a name go in the bar, unless someone has moved them.
BookmarkPlace GetBookmarkPlace(const bookmarks::BookmarkNode& node);
void SetBookmarkPlace(bookmarks::BookmarkModel& model,
                      const bookmarks::BookmarkNode& node,
                      BookmarkPlace place);

// Only what's right in the bookmarks bar can be in one place or the other.
bool HasBookmarkPlace(const bookmarks::BookmarkNode& node);

// Whether the bookmarks bar has to show `node`, which is right in it.
bool IsShownInBookmarksBar(const PrefService& prefs,
                           const bookmarks::BookmarkNode& node);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_PLACE_H_
