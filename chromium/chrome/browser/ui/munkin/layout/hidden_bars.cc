// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/layout/hidden_bars.h"

#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"

namespace munkin {

bool IsBarHidden(const PrefService& prefs, Bar bar) {
  return prefs.GetBoolean(prefs::kHeliumZenMode) &&
         !prefs.GetBoolean(bar == Bar::kTop
                               ? prefs::kHeliumZenModeTopChromePinned
                               : prefs::kHeliumZenModeSidebarPinned);
}

void ToggleBar(PrefService& prefs, Bar bar) {
  const bool hide_top = IsBarHidden(prefs, Bar::kTop) != (bar == Bar::kTop);
  const bool hide_tabs = IsBarHidden(prefs, Bar::kTabs) != (bar == Bar::kTabs);
  const bool hide_any = hide_top || hide_tabs;
  // Zen mode goes first when turning it off, and last when turning it on, so
  // that the other bar never moves. With no bar hidden, the pins go back to
  // their defaults, so that turning zen mode on by itself hides both.
  if (!hide_any) {
    prefs.SetBoolean(prefs::kHeliumZenMode, false);
  }
  prefs.SetBoolean(prefs::kHeliumZenModeTopChromePinned, hide_any && !hide_top);
  prefs.SetBoolean(prefs::kHeliumZenModeSidebarPinned, hide_any && !hide_tabs);
  if (hide_any) {
    prefs.SetBoolean(prefs::kHeliumZenMode, true);
  }
}

}  // namespace munkin
