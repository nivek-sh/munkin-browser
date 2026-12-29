// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "ui/gfx/color_utils.h"

namespace munkin {

namespace {

constexpr char kColorsKey[] = "colors";
constexpr char kAngleKey[] = "angle";
constexpr char kGrainKey[] = "grain";
constexpr char kModeKey[] = "mode";

constexpr auto kModes = base::MakeFixedFlatMap<std::string_view, Theme::Mode>({
    {"auto", Theme::Mode::kAuto},
    {"dark", Theme::Mode::kDark},
    {"light", Theme::Mode::kLight},
});

constexpr SkColor kLightText = SkColorSetRGB(0xF4, 0xF4, 0xF6);
constexpr SkColor kDarkText = SkColorSetRGB(0x1B, 0x1B, 0x1F);

// More than what text needs, because some of it is on top of tabs and buttons
// that are closer to its color, or is less visible on purpose.
constexpr float kMinContrast = 7.0f;

// The gradient between two readable colors may not be readable: halfway from
// red to green there's a brown darker than both.
bool IsReadable(const std::vector<SkColor>& colors, SkColor text) {
  constexpr int kSteps = 8;
  for (size_t i = 0; i < colors.size(); ++i) {
    const SkColor next = colors[std::min(i + 1, colors.size() - 1)];
    for (int step = 0; step < kSteps; ++step) {
      const SkColor color = color_utils::AlphaBlend(
          next, colors[i], static_cast<float>(step) / kSteps);
      // Colors are rounded.
      if (color_utils::GetContrastRatio(color, text) < kMinContrast - 0.1f) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

Theme::Theme() = default;
Theme::Theme(const Theme&) = default;
Theme::Theme(Theme&&) = default;
Theme& Theme::operator=(const Theme&) = default;
Theme& Theme::operator=(Theme&&) = default;
Theme::~Theme() = default;

// static
std::optional<Theme> Theme::FromValue(const base::DictValue& value) {
  const base::ListValue* const colors = value.FindList(kColorsKey);
  if (!colors || colors->empty() || colors->size() > kMaxColors) {
    return std::nullopt;
  }
  Theme theme;
  for (const base::Value& color_value : *colors) {
    const std::string* const text = color_value.GetIfString();
    const std::optional<SkColor> color =
        text ? ParseColor(*text) : std::nullopt;
    if (!color) {
      return std::nullopt;
    }
    theme.colors.push_back(*color);
  }
  theme.angle = value.FindInt(kAngleKey).value_or(theme.angle) % 360;
  if (theme.angle < 0) {
    theme.angle += 360;
  }
  theme.grain = std::clamp(value.FindDouble(kGrainKey).value_or(0), 0.0, 1.0);
  if (const std::string* const mode = value.FindString(kModeKey)) {
    const auto it = kModes.find(*mode);
    if (it != kModes.end()) {
      theme.mode = it->second;
    }
  }
  return theme;
}

base::DictValue Theme::ToValue() const {
  base::ListValue color_values;
  for (SkColor color : colors) {
    color_values.Append(FormatColor(color));
  }
  const auto it = std::ranges::find(
      kModes, mode, [](const auto& entry) { return entry.second; });
  return base::DictValue()
      .Set(kColorsKey, std::move(color_values))
      .Set(kAngleKey, angle)
      .Set(kGrainKey, grain)
      .Set(kModeKey, it->first);
}

std::optional<SkColor> ParseColor(std::string_view text) {
  uint32_t rgb = 0;
  if (text.size() != 7 || text.front() != '#' ||
      !std::ranges::all_of(text.substr(1), base::IsHexDigit<char>) ||
      !base::HexStringToUInt(text.substr(1), &rgb)) {
    return std::nullopt;
  }
  return SkColorSetA(rgb, SK_AlphaOPAQUE);
}

std::string FormatColor(SkColor color) {
  return base::StringPrintf("#%06X", color & 0xFFFFFF);
}

SkColor GetThemeTextColor(bool dark_mode) {
  return dark_mode ? kLightText : kDarkText;
}

std::vector<SkColor> GetThemeBackgroundColors(const Theme& theme,
                                              bool dark_mode) {
  const SkColor text = GetThemeTextColor(dark_mode);
  const SkColor end = dark_mode ? SK_ColorBLACK : SK_ColorWHITE;
  std::vector<SkColor> colors;
  for (SkColor color : theme.colors) {
    colors.push_back(
        color_utils::BlendForMinContrast(color, text, end, kMinContrast).color);
  }
  while (!IsReadable(colors, text)) {
    for (SkColor& color : colors) {
      color = color_utils::AlphaBlend(end, color, 0.1f);
    }
  }
  return colors;
}

SkColor GetAverageColor(const std::vector<SkColor>& colors) {
  // The ones in the middle of the gradient take twice as much of it.
  int red = 0;
  int green = 0;
  int blue = 0;
  int total = 0;
  for (size_t i = 0; i < colors.size(); ++i) {
    const int weight = i == 0 || i + 1 == colors.size() ? 1 : 2;
    red += SkColorGetR(colors[i]) * weight;
    green += SkColorGetG(colors[i]) * weight;
    blue += SkColorGetB(colors[i]) * weight;
    total += weight;
  }
  return SkColorSetRGB(red / total, green / total, blue / total);
}

}  // namespace munkin
