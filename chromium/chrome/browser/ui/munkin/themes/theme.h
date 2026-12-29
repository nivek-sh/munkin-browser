// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/values.h"
#include "third_party/skia/include/core/SkColor.h"

namespace munkin {

// What a window looks like. The colors of the text, the tabs and the buttons
// aren't here, because they're worked out to be readable on it.
struct Theme {
  enum class Mode {
    // The one that the browser has, which may be the one of the system.
    kAuto,
    kLight,
    kDark,
  };

  static constexpr size_t kMaxColors = 3;

  Theme();
  Theme(const Theme&);
  Theme(Theme&&);
  Theme& operator=(const Theme&);
  Theme& operator=(Theme&&);
  ~Theme();

  // Returns nothing if `value` isn't a theme. It may come from a file that
  // someone else has written.
  static std::optional<Theme> FromValue(const base::DictValue& value);
  base::DictValue ToValue() const;

  friend bool operator==(const Theme&, const Theme&) = default;

  // From 1 to kMaxColors, opaque. The first one is also the accent color.
  std::vector<SkColor> colors;
  // Where the gradient goes, in degrees: 0 is up, and 90 is to the right.
  int angle = 180;
  // From 0 to 1.
  double grain = 0;
  Mode mode = Mode::kAuto;
};

// Colors as they are written in a theme: a number sign and six digits.
std::optional<SkColor> ParseColor(std::string_view text);
std::string FormatColor(SkColor color);

// The color of the text on a theme.
SkColor GetThemeTextColor(bool dark_mode);

// Returns the colors of `theme` as they are painted: darker in dark mode, and
// lighter otherwise, as much as it takes to read the text anywhere on them.
std::vector<SkColor> GetThemeBackgroundColors(const Theme& theme,
                                              bool dark_mode);

// Returns the one color that is most like all of `colors`.
SkColor GetAverageColor(const std::vector<SkColor>& colors);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_THEME_H_
