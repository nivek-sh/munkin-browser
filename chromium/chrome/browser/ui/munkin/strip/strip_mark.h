// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_MARK_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_MARK_H_

namespace gfx {
class Canvas;
}  // namespace gfx

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace views {
class View;
}  // namespace views

namespace munkin {

// Paints a line at the edge of `view`, which shows `tab` in a tab strip, if its
// page is one of the ones of a strip that the window shows.
void PaintStripMark(gfx::Canvas* canvas,
                    const views::View& view,
                    const tabs::TabInterface* tab,
                    bool is_vertical);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_MARK_H_
