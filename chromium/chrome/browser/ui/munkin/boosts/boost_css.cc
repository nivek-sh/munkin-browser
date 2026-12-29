// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_css.h"

#include <algorithm>
#include <array>
#include <vector>

#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"

namespace munkin {

namespace {

using Channels = std::array<double, 3>;

// Each channel of the result comes from the three of the original, plus an
// offset.
struct ColorMatrix {
  std::array<Channels, 3> rows;
  Channels offset;
};

constexpr Channels kLuminance = {0.2126, 0.7152, 0.0722};

// How much of the original colors is left at most, how pale white becomes, and
// how dark black does.
constexpr double kMaxTint = 0.85;
constexpr double kLightTint = 0.35;
constexpr double kDarkTint = 0.12;

struct Tint {
  ColorMatrix page;
  // What undoes it, as far as it can be undone.
  ColorMatrix media;
};

// Mixes every color with the one that has the same luminance in a scale that
// goes from a very dark `color` to a very light one. White stays light and
// black stays dark, so the text can still be read, in dark pages too.
Tint GetTint(SkColor color, int intensity) {
  const double amount = kMaxTint * intensity / Boost::kMaxIntensity;
  const Channels tint = {SkColorGetR(color) / 255.0, SkColorGetG(color) / 255.0,
                         SkColorGetB(color) / 255.0};
  Channels dark;
  Channels range;
  double luminance = 1 - amount;
  for (size_t i = 0; i < 3; ++i) {
    dark[i] = kDarkTint * tint[i];
    range[i] = 1 - kLightTint * (1 - tint[i]) - dark[i];
    luminance += amount * kLuminance[i] * range[i];
  }

  Tint result;
  for (size_t i = 0; i < 3; ++i) {
    result.page.offset[i] = amount * dark[i];
    for (size_t j = 0; j < 3; ++j) {
      const double same = i == j ? 1 : 0;
      const double mixed = amount * range[i] * kLuminance[j];
      result.page.rows[i][j] = (1 - amount) * same + mixed;
      result.media.rows[i][j] = (same - mixed / luminance) / (1 - amount);
    }
  }
  for (size_t i = 0; i < 3; ++i) {
    result.media.offset[i] = 0;
    for (size_t j = 0; j < 3; ++j) {
      result.media.offset[i] -= result.media.rows[i][j] * result.page.offset[j];
    }
  }
  return result;
}

// The shape of a filter and what goes around the change of colors.
struct FilterParts {
  std::string_view attributes;
  std::string_view after;
};

// Only what the element takes up.
constexpr FilterParts kMediaFilter = {
    .attributes = R"(x="0" y="0" width="100%" height="100%")",
    .after = ""};

// The page can be longer or shorter than its root, so the filter reaches much
// further than any page. Something that can't be seen fills all of it, because
// otherwise what's outside the root may not be painted.
constexpr FilterParts kPageFilter = {
    .attributes = R"(filterUnits="userSpaceOnUse" x="-1000000" y="-1000000" )"
                  R"(width="9000000" height="9000000")",
    .after =
        R"(<feColorMatrix values="0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 .001"/>)"
        R"(<feMerge><feMergeNode/>)"
        R"(<feMergeNode in="b"/></feMerge>)"};

std::string ToFilter(const ColorMatrix& matrix, const FilterParts& parts) {
  std::string values;
  for (size_t i = 0; i < 3; ++i) {
    base::StringAppendF(&values, "%.4f %.4f %.4f 0 %.4f ", matrix.rows[i][0],
                        matrix.rows[i][1], matrix.rows[i][2], matrix.offset[i]);
  }
  const std::string svg = base::StrCat(
      {R"(<svg xmlns="http://www.w3.org/2000/svg"><filter id="a" )",
       R"(color-interpolation-filters="sRGB" )", parts.attributes,
       R"(><feColorMatrix result="b" values=")", values, R"(0 0 0 1 0"/>)",
       parts.after, "</filter></svg>"});
  return base::StrCat({"url(\"data:image/svg+xml,",
                       base::EscapeAllExceptUnreserved(svg), "#a\")"});
}

// A filter in the root covers the whole page and doesn't change where anything
// is. Photos and videos get the opposite one before.
std::string GetTintCss(const Boost& boost) {
  const Tint tint = GetTint(*boost.color, boost.intensity);
  return base::StrCat({"@media screen{:root:not(:has(:fullscreen)){filter:",
                       ToFilter(tint.page, kPageFilter),
                       "!important}"
                       ":root:not(:has(:fullscreen)) :is(img,video,canvas,"
                       "iframe[allowfullscreen],iframe[allow*=\"fullscreen\"],"
                       ":empty[style*=\"background-image\"]){filter:",
                       ToFilter(tint.media, kMediaFilter), "!important}}\n"});
}

// The icons that are letters of a font of their own have to keep it, and code
// needs a font with a fixed width.
constexpr std::string_view kNotText =
    "i[class],pre,pre *,code,code *,kbd,samp,textarea,.fa,.fas,.far,.fab,"
    ".notranslate,[class*=\"icon\" i],[class*=\"symbol\" i],"
    "[class*=\"glyph\" i],[class*=\"fa-\"]";

std::string GetFontCss(Boost::Font font) {
  std::string_view family;
  std::string_view skipped = kNotText;
  switch (font) {
    case Boost::Font::kOriginal:
      return std::string();
    case Boost::Font::kSerif:
      family = "Georgia,Cambria,serif";
      break;
    case Boost::Font::kRound:
      family = "\"Trebuchet MS\",Verdana,sans-serif";
      break;
    case Boost::Font::kMono:
      family = "Consolas,Menlo,monospace";
      break;
  }
  return base::StrCat(
      {"*:not(", skipped, "){font-family:", family, "!important}\n"});
}

// Whether what's inside a block that starts like `prelude` can't be important:
// the steps of an animation, or what describes something.
bool IsDescription(std::string_view prelude) {
  const std::string text = base::ToLowerASCII(
      base::TrimWhitespaceASCII(prelude, base::TRIM_LEADING));
  if (!text.starts_with('@')) {
    return false;
  }
  static constexpr auto kWithRules =
      std::to_array<std::string_view>({"@media", "@supports", "@container",
                                       "@layer", "@scope", "@starting-style"});
  for (std::string_view name : kWithRules) {
    if (text.starts_with(name)) {
      return false;
    }
  }
  return true;
}

bool IsDeclaration(std::string_view text) {
  text = base::TrimWhitespaceASCII(text, base::TRIM_ALL);
  if (text.empty() || text.starts_with('@') ||
      text.find(':') == std::string_view::npos) {
    return false;
  }
  const size_t mark = text.rfind('!');
  return mark == std::string_view::npos ||
         !base::EqualsCaseInsensitiveASCII(
             base::TrimWhitespaceASCII(text.substr(mark + 1), base::TRIM_ALL),
             "important");
}

}  // namespace

std::string GetBoostCss(const Boost& boost) {
  if (!boost.is_on) {
    return std::string();
  }
  std::string css;
  if (boost.color) {
    css += GetTintCss(boost);
  }
  css += GetFontCss(boost.font);
  for (const Boost::HiddenPart& part : boost.hidden) {
    // In a rule of their own, because one that isn't valid spoils its rule.
    base::StrAppend(&css, {part.selector, "{display:none!important}\n"});
  }
  // At the end, so that whatever is wrong in it can't affect the rest.
  css += MakeImportant(boost.css);
  return css;
}

std::string MakeImportant(std::string_view css) {
  std::string result;
  // What there is since the last block or declaration, without comments.
  std::string part;
  // The blocks that are open, and whether they're descriptions.
  std::vector<bool> blocks;
  int parentheses = 0;

  const auto end_declaration = [&]() {
    if (!blocks.empty() && !blocks.back() && IsDeclaration(part)) {
      result += " !important";
    }
    part.clear();
    parentheses = 0;
  };

  for (size_t i = 0; i < css.size(); ++i) {
    const char c = css[i];
    if (c == '/' && css.substr(i).starts_with("/*")) {
      const size_t end = css.find("*/", i + 2);
      const size_t next = end == std::string_view::npos ? css.size() : end + 2;
      result += css.substr(i, next - i);
      i = next - 1;
      continue;
    }
    if (c == '\\' && i + 1 < css.size()) {
      result += css.substr(i, 2);
      part += css.substr(i, 2);
      ++i;
      continue;
    }
    if (c == '"' || c == '\'') {
      size_t end = i + 1;
      while (end < css.size() && css[end] != c && css[end] != '\n') {
        end += css[end] == '\\' ? 2 : 1;
      }
      const std::string_view text = css.substr(i, end + 1 - i);
      result += text;
      // Only that there was one, because it can have anything.
      part += "\"\"";
      i = end;
      continue;
    }
    if (c == '(') {
      ++parentheses;
    } else if (c == ')') {
      parentheses = std::max(0, parentheses - 1);
    } else if (parentheses == 0) {
      if (c == '{') {
        blocks.push_back((!blocks.empty() && blocks.back()) ||
                         IsDescription(part));
        part.clear();
        result += c;
        continue;
      }
      if (c == ';' || c == '}') {
        end_declaration();
        if (c == '}' && !blocks.empty()) {
          blocks.pop_back();
        }
        result += c;
        continue;
      }
    }
    part += c;
    result += c;
  }
  // The last one may still be missing its end.
  end_declaration();
  return result;
}

}  // namespace munkin
