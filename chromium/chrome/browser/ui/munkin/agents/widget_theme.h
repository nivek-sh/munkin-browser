// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_WIDGET_THEME_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_WIDGET_THEME_H_

class ThemeService;

namespace views {
class Widget;
}

namespace munkin {

// Makes `widget`, which isn't of any window of the browser, light or dark as
// they are, which can be different from how Windows is.
void UseThemeOf(const ThemeService& service, views::Widget& widget);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_WIDGET_THEME_H_
