// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmark_prefs.h"

#include "components/prefs/pref_registry_simple.h"

namespace munkin {

namespace {

constexpr int kDefaultWidth = 220;

}  // namespace

void RegisterBookmarkPrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kVerticalBookmarksPref, false);
  registry->RegisterBooleanPref(kAutoHideBookmarksPref, true);
  registry->RegisterBooleanPref(kBookmarksColumnOpenPref, false);
  registry->RegisterIntegerPref(kBookmarksColumnWidthPref, kDefaultWidth);
  registry->RegisterListPref(kOpenBookmarkFoldersPref);
}

}  // namespace munkin
