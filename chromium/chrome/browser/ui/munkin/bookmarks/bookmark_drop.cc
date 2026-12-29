// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmark_drop.h"

#include "chrome/browser/bookmarks/bookmark_merged_surface_service.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service_factory.h"
#include "chrome/browser/bookmarks/bookmark_parent_folder.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/bookmarks/bookmark_drag_drop.h"
#include "chrome/browser/ui/bookmarks/bookmark_ui_operations_helper.h"
#include "chrome/browser/ui/bookmarks/bookmark_utils.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/bookmark_node_data.h"
#include "components/prefs/pref_service.h"
#include "ui/base/dragdrop/drop_target_event.h"
#include "ui/base/dragdrop/mojom/drag_drop_types.mojom.h"

namespace munkin {

using ui::mojom::DragOperation;

DragOperation GetBookmarkDropOperation(Profile* profile,
                                       const ui::DropTargetEvent& event,
                                       const bookmarks::BookmarkNodeData& data,
                                       const BookmarkParentFolder& parent,
                                       size_t index,
                                       BookmarkPlace place) {
  const DragOperation operation =
      chrome::GetBookmarkDropOperation(profile, event, data, parent, index);
  if (operation != DragOperation::kNone || data.size() != 1 ||
      parent != BookmarkParentFolder::BookmarkBarFolder() ||
      !IsBookmarksColumnOn(*profile->GetPrefs())) {
    return operation;
  }
  BookmarkMergedSurfaceService* const service =
      BookmarkMergedSurfaceServiceFactory::GetForProfile(profile);
  const bookmarks::BookmarkNode* const node =
      data.GetFirstNode(service->bookmark_model(), profile->GetPath());
  // Where it already is, but in the other place.
  return node && HasBookmarkPlace(*node) && GetBookmarkPlace(*node) != place
             ? DragOperation::kMove
             : DragOperation::kNone;
}

DragOperation DropBookmark(BrowserWindowInterface* browser,
                           const bookmarks::BookmarkNodeData& data,
                           const BookmarkParentFolder& parent,
                           size_t index,
                           bool copy,
                           BookmarkPlace place) {
  Profile* const profile = browser->GetProfile();
  BookmarkMergedSurfaceService* const service =
      BookmarkMergedSurfaceServiceFactory::GetForProfile(profile);
  const bookmarks::BookmarkNode* node =
      copy ? nullptr
           : data.GetFirstNode(service->bookmark_model(), profile->GetPath());
  const DragOperation operation =
      BookmarkUIOperationsHelperMergedSurfaces(service, &parent)
          .DropBookmarks(profile, data, index, copy,
                         chrome::BookmarkReorderDropTarget::kBookmarkBarView,
                         browser);
  if (parent == BookmarkParentFolder::BookmarkBarFolder() &&
      IsBookmarksColumnOn(*profile->GetPrefs())) {
    if (!node && index < service->GetChildrenCount(parent)) {
      node = service->GetNodeAtIndex(parent, index);
    }
    if (node && HasBookmarkPlace(*node)) {
      SetBookmarkPlace(*service->bookmark_model(), *node, place);
    }
  }
  return operation;
}

}  // namespace munkin
