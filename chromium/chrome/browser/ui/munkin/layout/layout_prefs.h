// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LAYOUT_LAYOUT_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_LAYOUT_LAYOUT_PREFS_H_

namespace munkin {

// Whether vertical tabs take the whole height of the window, next to the top
// bar. Otherwise they start below it, as in Helium.
inline constexpr char kFullHeightTabsPref[] = "munkin.layout.full_height_tabs";

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LAYOUT_LAYOUT_PREFS_H_
