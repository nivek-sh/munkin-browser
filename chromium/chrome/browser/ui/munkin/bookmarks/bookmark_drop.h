// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_DROP_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_DROP_H_

#include <stddef.h>

#include "chrome/browser/ui/munkin/bookmarks/bookmark_place.h"
#include "ui/base/dragdrop/mojom/drag_drop_types.mojom-forward.h"

class BrowserWindowInterface;
class Profile;
struct BookmarkParentFolder;

namespace bookmarks {
struct BookmarkNodeData;
}  // namespace bookmarks

namespace ui {
class DropTargetEvent;
}  // namespace ui

namespace munkin {

// Like the functions of Chromium, but what's dropped right in the bookmarks bar
// also goes to `place`. It can go there without moving among the bookmarks.
ui::mojom::DragOperation GetBookmarkDropOperation(
    Profile* profile,
    const ui::DropTargetEvent& event,
    const bookmarks::BookmarkNodeData& data,
    const BookmarkParentFolder& parent,
    size_t index,
    BookmarkPlace place);
ui::mojom::DragOperation DropBookmark(BrowserWindowInterface* browser,
                                      const bookmarks::BookmarkNodeData& data,
                                      const BookmarkParentFolder& parent,
                                      size_t index,
                                      bool copy,
                                      BookmarkPlace place);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARK_DROP_H_
