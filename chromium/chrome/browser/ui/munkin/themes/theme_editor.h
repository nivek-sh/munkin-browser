// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_EDITOR_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_EDITOR_H_

class BrowserWindowInterface;

namespace munkin {

// Opens the bubble to change the theme of the space that `browser` shows, or
// the general one. The window looks like the theme while it's being changed.
void ShowThemeEditor(BrowserWindowInterface* browser);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_EDITOR_H_
