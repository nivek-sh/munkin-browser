// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_PUNKU_THEMES_THEME_COLOR_MIXER_H_
#define CHROME_BROWSER_UI_PUNKU_THEMES_THEME_COLOR_MIXER_H_

namespace ui {
class ColorProvider;
struct ColorProviderKey;
}  // namespace ui

namespace punku {

// Adds the colors of what is on top of the background of a theme, if `key` has
// one. WindowTheme::UpdateKey() puts it there.
void AddThemeColorMixer(ui::ColorProvider* provider,
                        const ui::ColorProviderKey& key);

}  // namespace punku

#endif  // CHROME_BROWSER_UI_PUNKU_THEMES_THEME_COLOR_MIXER_H_
