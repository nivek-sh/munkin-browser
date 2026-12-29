// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/layout/full_height_tabs.h"

#include <algorithm>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/layout/layout_prefs.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "components/prefs/pref_service.h"

namespace munkin {

bool HasFullHeightTabs(BrowserWindowInterface* browser) {
  const auto* const tabs = tabs::VerticalTabStripStateController::From(browser);
  return tabs && tabs->ShouldDisplayVerticalTabs() &&
         browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL &&
         browser->GetProfile()->GetPrefs()->GetBoolean(kFullHeightTabsPref);
}

int GetCenteredAddressWidth(int top_bar_width) {
  return std::clamp(top_bar_width / 2, 320, 560);
}

}  // namespace munkin
