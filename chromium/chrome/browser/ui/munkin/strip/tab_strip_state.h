// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_TAB_STRIP_STATE_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_TAB_STRIP_STATE_H_

#include <string>
#include <string_view>

#include "components/tabs/public/tab_interface.h"

namespace munkin {

// How a tab goes in the strip of its folder. It keeps it when it goes to
// another folder or window.
struct TabStripState {
  bool operator==(const TabStripState&) const = default;

  // Whether its page takes the whole view instead of a half.
  bool is_whole = false;
  // Whether its page isn't there, because the tab has been put to sleep.
  bool is_out = false;
};

TabStripState GetTabStripState(tabs::TabHandle tab);
void SetTabStripState(tabs::TabHandle tab, const TabStripState& state);

// What the session remembers of it, which is empty if there's nothing.
inline constexpr char kTabStripSessionKey[] = "munkin.strip";
std::string GetTabStripSessionValue(tabs::TabHandle tab);
TabStripState ParseTabStripSessionValue(std::string_view value);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_TAB_STRIP_STATE_H_
