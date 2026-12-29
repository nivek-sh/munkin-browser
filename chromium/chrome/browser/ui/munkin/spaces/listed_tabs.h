// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_LISTED_TABS_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_LISTED_TABS_H_

class BrowserWindowInterface;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

// Shows in the vertical tab strip of `browser` the tabs that it lists, and
// hides the rest, like the ones of other spaces and the glances.
void UpdateListedTabs(BrowserWindowInterface* browser);

// Lays out the tabs of the horizontal tab strip, which leaves no room for the
// ones that it doesn't list.
void LayOutListedTabs(BrowserWindowInterface* browser);

// Lays out `tab` again in the vertical tab strip, after changing its indent.
void LayOutTab(BrowserWindowInterface* browser, const tabs::TabInterface* tab);

// Paints `tab` again in whichever tab strip `browser` has.
void RepaintTab(BrowserWindowInterface* browser, const tabs::TabInterface* tab);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_LISTED_TABS_H_
