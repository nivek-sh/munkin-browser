// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_COMMANDS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_COMMANDS_H_

namespace munkin {

// See the comment in space_commands.h.
inline constexpr int kToggleBookmarksColumnCommand = 34550;

// Only for the menu of a bookmark.
inline constexpr int kMoveBookmarkToColumnCommand = 34551;
inline constexpr int kMoveBookmarkToBarCommand = 34552;

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_COMMANDS_H_
