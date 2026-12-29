// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LAYOUT_FULL_HEIGHT_TABS_H_
#define CHROME_BROWSER_UI_MUNKIN_LAYOUT_FULL_HEIGHT_TABS_H_

class BrowserWindowInterface;

namespace munkin {

// Whether `browser` has vertical tabs, and they take the whole height of the
// window.
bool HasFullHeightTabs(BrowserWindowInterface* browser);

// The width of the address in a top bar next to them, of `top_bar_width`.
int GetCenteredAddressWidth(int top_bar_width);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LAYOUT_FULL_HEIGHT_TABS_H_
