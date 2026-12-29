// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_PREFS_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_PREFS_H_

namespace munkin {

// Whether folders can show their pages in a strip, which also takes the place
// of Chromium's split view.
inline constexpr char kStripPref[] = "munkin.strip.enabled";

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_PREFS_H_
