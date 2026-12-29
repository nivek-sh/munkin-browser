// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/included_themes.h"

#include <array>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "chrome/grit/generated_resources.h"

namespace munkin {

namespace {

IncludedTheme Create(int name,
                     Theme::Mode mode,
                     std::vector<SkColor> colors,
                     int angle,
                     double grain = 0) {
  IncludedTheme included{.name = name};
  included.theme.colors = std::move(colors);
  included.theme.angle = angle;
  included.theme.grain = grain;
  included.theme.mode = mode;
  return included;
}

}  // namespace

base::span<const IncludedTheme> GetIncludedThemes() {
  using enum Theme::Mode;
  static const base::NoDestructor<std::array<IncludedTheme, 11>> themes({
      Create(IDS_MUNKIN_THEMES_NIGHT, kDark,
             {0xFF5B2A9D, 0xFF1B2F66, 0xFF0E4D5C}, 200),
      Create(IDS_MUNKIN_THEMES_OCEAN, kDark, {0xFF0B5C8A, 0xFF0A2A4F}, 180),
      Create(IDS_MUNKIN_THEMES_FOREST, kDark, {0xFF0F6B4F, 0xFF0E3A44}, 180,
             0.4),
      Create(IDS_MUNKIN_THEMES_EMBER, kDark,
             {0xFF8A2A1B, 0xFF5A1D3A, 0xFF2A1838}, 200),
      Create(IDS_MUNKIN_THEMES_GRAPHITE, kDark, {0xFF3A3A3E, 0xFF242428}, 180),
      Create(IDS_MUNKIN_THEMES_DAWN, kLight,
             {0xFFFFD0B5, 0xFFF6C1DE, 0xFFC9D4FF}, 160),
      Create(IDS_MUNKIN_THEMES_SKY, kLight, {0xFFE8F3FF, 0xFF9CC8FF}, 180, 0.3),
      Create(IDS_MUNKIN_THEMES_MINT, kLight, {0xFFDDF6E8, 0xFFA9E0CF}, 160),
      Create(IDS_MUNKIN_THEMES_LAVENDER, kLight, {0xFFEDE4FF, 0xFFC7C2FA}, 170),
      Create(IDS_MUNKIN_THEMES_ROSE, kLight, {0xFFFFE3EA, 0xFFF7B4C8}, 180,
             0.3),
      Create(IDS_MUNKIN_THEMES_SAND, kLight, {0xFFF6F1E6, 0xFFE4D3B3}, 180,
             0.4),
  });
  return *themes;
}

}  // namespace munkin
