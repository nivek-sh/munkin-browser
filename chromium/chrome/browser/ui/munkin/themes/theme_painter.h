// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_PAINTER_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_PAINTER_H_

namespace gfx {
class Canvas;
class RectF;
}  // namespace gfx

namespace munkin {

struct Theme;

// Paints `theme` on what `canvas` lets paint. The gradient goes from side to
// side of `bounds`.
void PaintTheme(gfx::Canvas* canvas,
                const Theme& theme,
                bool dark_mode,
                const gfx::RectF& bounds);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_PAINTER_H_
