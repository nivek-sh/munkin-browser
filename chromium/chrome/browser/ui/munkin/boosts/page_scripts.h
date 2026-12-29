// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_PAGE_SCRIPTS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_PAGE_SCRIPTS_H_

#include <string>

namespace munkin {

// These run in a page, where its own scripts can't see them. What they return
// may still be anything that the page wants.
//
// The part of a page that someone chooses is an object with its "selector",
// its "name" and, if there are more like it, the selector for all of them in
// "similar" and how many there are in "count".

// Lets people choose a part with the mouse or with the keyboard, and returns
// it, or null if they don't want to. `help` is shown next to it.
std::u16string GetPickScript(const std::u16string& help);
// Makes that one return null.
std::u16string GetStopPickingScript();

// Returns the part at a point of the view of the page, whose width is
// `view_width`, or null.
std::u16string GetPartAtScript(int x, int y, int view_width);

// Returns text with the parts that can be seen.
std::u16string GetOutlineScript();

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_PAGE_SCRIPTS_H_
