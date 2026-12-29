// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmark_place.h"

#include <string>

#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"

namespace munkin {

namespace {

constexpr int kDefaultWidth = 220;

// Saved with the bookmark, only if it isn't in the place that it would be.
constexpr char kPlaceKey[] = "munkin.place";
constexpr char kBarValue[] = "bar";
constexpr char kColumnValue[] = "column";

BookmarkPlace GetDefaultPlace(const bookmarks::BookmarkNode& node) {
  return node.GetTitle().empty() ? BookmarkPlace::kBar : BookmarkPlace::kColumn;
}

}  // namespace

void RegisterBookmarksColumnPrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kBookmarksColumnPref, false);
  registry->RegisterIntegerPref(kBookmarksColumnWidthPref, kDefaultWidth);
  registry->RegisterListPref(kOpenBookmarkFoldersPref);
}

bool IsBookmarksColumnOn(const PrefService& prefs) {
  return prefs.GetBoolean(kBookmarksColumnPref);
}

void ToggleBookmarksColumn(PrefService& prefs) {
  prefs.SetBoolean(kBookmarksColumnPref, !IsBookmarksColumnOn(prefs));
}

BookmarkPlace GetBookmarkPlace(const bookmarks::BookmarkNode& node) {
  std::string value;
  if (node.GetMetaInfo(kPlaceKey, &value)) {
    if (value == kBarValue) {
      return BookmarkPlace::kBar;
    }
    if (value == kColumnValue) {
      return BookmarkPlace::kColumn;
    }
  }
  return GetDefaultPlace(node);
}

void SetBookmarkPlace(bookmarks::BookmarkModel& model,
                      const bookmarks::BookmarkNode& node,
                      BookmarkPlace place) {
  if (place == GetBookmarkPlace(node)) {
    return;
  }
  if (place == GetDefaultPlace(node)) {
    model.DeleteNodeMetaInfo(&node, kPlaceKey);
  } else {
    model.SetNodeMetaInfo(
        &node, kPlaceKey,
        place == BookmarkPlace::kBar ? kBarValue : kColumnValue);
  }
}

bool HasBookmarkPlace(const bookmarks::BookmarkNode& node) {
  return node.parent() &&
         node.parent()->type() == bookmarks::BookmarkNode::BOOKMARK_BAR;
}

bool IsShownInBookmarksBar(const PrefService& prefs,
                           const bookmarks::BookmarkNode& node) {
  return !IsBookmarksColumnOn(prefs) ||
         GetBookmarkPlace(node) == BookmarkPlace::kBar;
}

}  // namespace munkin
