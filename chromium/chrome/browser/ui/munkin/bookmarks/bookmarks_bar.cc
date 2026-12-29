// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmarks_bar.h"

#include "chrome/browser/bookmarks/bookmark_bar_utils.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service_factory.h"
#include "chrome/browser/bookmarks/bookmark_parent_folder.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_group_sync/tab_group_sync_service_factory.h"
#include "chrome/browser/ui/munkin/bookmarks/bookmark_place.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/prefs/pref_service.h"
#include "components/saved_tab_groups/public/tab_group_sync_service.h"

namespace munkin {

bool IsBookmarksBarLeftEmpty(Profile* profile) {
  const PrefService& prefs = *profile->GetPrefs();
  const BookmarkMergedSurfaceService* const service =
      BookmarkMergedSurfaceServiceFactory::GetForProfile(profile);
  if (!IsBookmarksColumnOn(prefs) || !service || !service->loaded()) {
    return false;
  }
  for (const bookmarks::BookmarkNode* node :
       service->GetChildren(BookmarkParentFolder::BookmarkBarFolder())) {
    if (IsShownInBookmarksBar(prefs, *node)) {
      return false;
    }
  }
  if (chrome::ShouldShowAppsShortcutInBookmarkBar(profile) ||
      (prefs.GetBoolean(bookmarks::prefs::kShowManagedBookmarksInBookmarkBar) &&
       service->GetChildrenCount(BookmarkParentFolder::ManagedFolder()) > 0)) {
    return false;
  }
  tab_groups::TabGroupSyncService* const groups =
      tab_groups::TabGroupSyncServiceFactory::GetForProfile(profile);
  return !groups || groups->GetAllGroups().empty() ||
         !chrome::ShouldShowTabGroupsInBookmarkBar(profile);
}

}  // namespace munkin
