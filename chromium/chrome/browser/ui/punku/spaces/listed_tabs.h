// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_SPACES_LISTED_TABS_H_
#define CHROME_BROWSER_UI_PUNKU_SPACES_LISTED_TABS_H_

class BrowserWindowInterface;

namespace punku {

// Shows in the vertical tab strip of `browser` the tabs that it lists, and
// hides the rest, like the ones of other spaces and the glances.
void UpdateListedTabs(BrowserWindowInterface* browser);

// Lays out the tabs of the horizontal tab strip, which leaves no room for the
// ones that it doesn't list.
void LayOutListedTabs(BrowserWindowInterface* browser);

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_SPACES_LISTED_TABS_H_
