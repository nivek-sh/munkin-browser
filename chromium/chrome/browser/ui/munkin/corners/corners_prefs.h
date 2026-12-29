// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_CORNERS_CORNERS_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_CORNERS_CORNERS_PREFS_H_

namespace munkin {

// One of munkin::Corners. It's in the local state because the menus and the
// dialogs don't belong to a profile.
inline constexpr char kCornersPref[] = "munkin.layout.corners";

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_CORNERS_CORNERS_PREFS_H_
