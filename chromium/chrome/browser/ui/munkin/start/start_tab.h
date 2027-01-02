// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_START_START_TAB_H_
#define CHROME_BROWSER_UI_MUNKIN_START_START_TAB_H_

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

// Returns whether nobody has used `tab` since it opened.
bool IsUnusedNewTab(const tabs::TabInterface* tab);

// Returns whether `tab` is only there because a window can't be without tabs.
// There's nothing in it, apart from the search, so the person doesn't see any
// tab. It stops being one as soon as it goes somewhere.
bool IsStartTab(const tabs::TabInterface* tab);

// Returns whether a normal window stays open, with a start tab, when `tab`
// closes and there's nothing else to show. Closing an empty one closes it.
bool LeavesStartTab(const tabs::TabInterface* tab, bool is_user_closing);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_START_START_TAB_H_
