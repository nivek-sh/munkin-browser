// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LAYOUT_HIDDEN_BARS_H_
#define CHROME_BROWSER_UI_MUNKIN_LAYOUT_HIDDEN_BARS_H_

class PrefService;

namespace munkin {

// The bars of a window that can be hidden on their own. A hidden bar shows up
// when the mouse gets to its edge of the window.
enum class Bar {
  kTop,
  kTabs,
};

// This is Helium's zen mode, which hides both, with the other bar pinned. Zen
// mode is on only while a bar is hidden.
bool IsBarHidden(const PrefService& prefs, Bar bar);
void ToggleBar(PrefService& prefs, Bar bar);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LAYOUT_HIDDEN_BARS_H_
