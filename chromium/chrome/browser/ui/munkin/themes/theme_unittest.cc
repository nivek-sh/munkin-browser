// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme.h"

#include <optional>
#include <vector>

#include "base/test/values_test_util.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "ui/gfx/color_utils.h"

namespace munkin {

namespace {

std::optional<Theme> Parse(const char* json) {
  return Theme::FromValue(base::test::ParseJsonDict(json));
}

}  // namespace

TEST(ThemeTest, KeepsEverything) {
  Theme theme;
  theme.colors = {SkColorSetRGB(0, 0, 10), SK_ColorRED, SK_ColorWHITE};
  theme.angle = 45;
  theme.grain = 0.25;
  theme.mode = Theme::Mode::kLight;
  EXPECT_EQ(theme, Theme::FromValue(theme.ToValue()));
}

TEST(ThemeTest, UsesDefaults) {
  const std::optional<Theme> theme = Parse(R"({"colors": ["#ff8000"]})");
  ASSERT_TRUE(theme);
  EXPECT_EQ(std::vector<SkColor>{SkColorSetRGB(0xFF, 0x80, 0)}, theme->colors);
  EXPECT_EQ(180, theme->angle);
  EXPECT_EQ(0, theme->grain);
  EXPECT_EQ(Theme::Mode::kAuto, theme->mode);
}

TEST(ThemeTest, FixesWhatIsOutOfRange) {
  const std::optional<Theme> theme = Parse(
      R"({"colors": ["#FFFFFF"], "angle": -450, "grain": 7, "mode": "pink"})");
  ASSERT_TRUE(theme);
  EXPECT_EQ(270, theme->angle);
  EXPECT_EQ(1, theme->grain);
  EXPECT_EQ(Theme::Mode::kAuto, theme->mode);
}

TEST(ThemeTest, RejectsOtherThings) {
  EXPECT_FALSE(Parse("{}"));
  EXPECT_FALSE(Parse(R"({"colors": []})"));
  EXPECT_FALSE(Parse(R"({"colors": "#FFFFFF"})"));
  EXPECT_FALSE(Parse(R"({"colors": [1]})"));
  EXPECT_FALSE(Parse(R"({"colors": ["red"]})"));
  EXPECT_FALSE(Parse(R"({"colors": ["#FFF"]})"));
  EXPECT_FALSE(Parse(R"({"colors": ["#+12345"]})"));
  EXPECT_FALSE(Parse(R"({"colors": ["#0x1234"]})"));
  EXPECT_FALSE(
      Parse(R"({"colors": ["#000000", "#000000", "#000000", "#000000"]})"));
}

// Every pair of 125 colors, in both modes.
TEST(ThemeTest, IsAlwaysReadable) {
  std::vector<SkColor> all;
  for (int i = 0; i < 125; ++i) {
    all.push_back(SkColorSetRGB(i / 25 * 63, i / 5 % 5 * 63, i % 5 * 63));
  }
  float worst = 21;
  for (const bool dark_mode : {false, true}) {
    const SkColor text = GetThemeTextColor(dark_mode);
    for (SkColor first : all) {
      for (SkColor second : all) {
        Theme theme;
        theme.colors = {first, second};
        const std::vector<SkColor> colors =
            GetThemeBackgroundColors(theme, dark_mode);
        ASSERT_EQ(2u, colors.size());
        for (int step = 0; step <= 20; ++step) {
          worst = std::min(worst, color_utils::GetContrastRatio(
                                      color_utils::AlphaBlend(
                                          colors[1], colors[0], step / 20.0f),
                                      text));
        }
      }
    }
  }
  EXPECT_GT(worst, 6.8f);
}

TEST(ThemeTest, KeepsColorsThatAreAlreadyReadable) {
  Theme theme;
  theme.colors = {SkColorSetRGB(0x20, 0x10, 0x40),
                  SkColorSetRGB(0, 0x20, 0x30)};
  EXPECT_EQ(theme.colors, GetThemeBackgroundColors(theme, /*dark_mode=*/true));
}

}  // namespace munkin
