// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LAYOUT_FLOATING_TOP_BAR_H_
#define CHROME_BROWSER_UI_MUNKIN_LAYOUT_FLOATING_TOP_BAR_H_

#include <stddef.h>

namespace views {
class View;
}

namespace munkin {

// A top bar that hides shows up over the page, as in Zen, rather than moving
// it. `bar` is a child of the window's view, at `docked_index` when it doesn't
// float, and right below `above` when it does. `tabs` are the horizontal ones,
// that may be out of the bar. Returns whether something has changed.
bool SetTopBarFloating(views::View* bar,
                       views::View* tabs,
                       views::View* above,
                       size_t docked_index,
                       bool is_floating);

// Its shadow goes with it, or it would show at the edge of the window.
void SetTopBarShadowOpacity(views::View* bar, float opacity);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LAYOUT_FLOATING_TOP_BAR_H_
