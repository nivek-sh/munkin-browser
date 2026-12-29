// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/ui/munkin/themes/theme.h"

namespace munkin {

namespace {

constexpr char kIsOn[] = "on";
constexpr char kColor[] = "color";
constexpr char kIntensity[] = "intensity";
constexpr char kDark[] = "dark";
constexpr char kFont[] = "font";
constexpr char kTextSize[] = "text_size";
constexpr char kHidden[] = "hidden";
constexpr char kSelector[] = "selector";
constexpr char kName[] = "name";
constexpr char kCss[] = "css";

constexpr size_t kMaxSelectorSize = 1000;
constexpr size_t kMaxNameSize = 100;

constexpr auto kFonts = base::MakeFixedFlatMap<std::string_view, Boost::Font>({
    {"mono", Boost::Font::kMono},
    {"round", Boost::Font::kRound},
    {"serif", Boost::Font::kSerif},
});

// Returns `css` with the characters that are written as escapes, like "\75".
std::string Unescape(std::string_view css) {
  std::string text;
  for (size_t i = 0; i < css.size(); ++i) {
    if (css[i] != '\\') {
      text += css[i];
      continue;
    }
    size_t end = i + 1;
    while (end < css.size() && end < i + 7 && base::IsHexDigit(css[end])) {
      ++end;
    }
    uint32_t code = 0;
    if (end == i + 1) {
      // The next character is itself.
      continue;
    }
    base::HexStringToUInt(css.substr(i + 1, end - i - 1), &code);
    text += code < 128 ? static_cast<char>(code) : '?';
    // One space only tells where the escape ends.
    if (end < css.size() && base::IsAsciiWhitespace(css[end])) {
      ++end;
    }
    i = end - 1;
  }
  return text;
}

}  // namespace

Boost::Boost() = default;
Boost::Boost(const Boost&) = default;
Boost::Boost(Boost&&) = default;
Boost& Boost::operator=(const Boost&) = default;
Boost& Boost::operator=(Boost&&) = default;
Boost::~Boost() = default;

// static
Boost Boost::FromValue(const base::DictValue& value) {
  Boost boost;
  boost.is_on = value.FindBool(kIsOn).value_or(true);
  if (const std::string* const color = value.FindString(kColor)) {
    boost.color = ParseColor(*color);
  }
  boost.intensity =
      std::clamp(value.FindInt(kIntensity).value_or(kDefaultIntensity),
                 kMinIntensity, kMaxIntensity);
  boost.is_dark = value.FindBool(kDark).value_or(false);
  if (const std::string* const name = value.FindString(kFont)) {
    const auto font = kFonts.find(*name);
    boost.font = font == kFonts.end() ? Font::kOriginal : font->second;
  }
  boost.text_size = std::clamp(value.FindInt(kTextSize).value_or(100),
                               kMinTextSize, kMaxTextSize);
  if (const base::ListValue* const hidden = value.FindList(kHidden)) {
    for (const base::Value& item : *hidden) {
      const base::DictValue* const part = item.GetIfDict();
      const std::string* const selector =
          part ? part->FindString(kSelector) : nullptr;
      if (!selector || !IsSafeSelector(*selector) ||
          boost.hidden.size() == kMaxHiddenParts) {
        continue;
      }
      const std::string* const name = part->FindString(kName);
      HiddenPart& added = boost.hidden.emplace_back();
      added.selector = *selector;
      if (name) {
        base::TruncateUTF8ToByteSize(*name, kMaxNameSize, &added.name);
      }
    }
  }
  const std::string* const css = value.FindString(kCss);
  if (css && css->size() <= kMaxCssSize) {
    boost.css = *css;
  }
  return boost;
}

base::DictValue Boost::ToValue() const {
  // Only what isn't the usual, so that the files are easy to read.
  base::DictValue value;
  if (!is_on) {
    value.Set(kIsOn, false);
  }
  if (color) {
    value.Set(kColor, FormatColor(*color));
    value.Set(kIntensity, intensity);
  }
  if (is_dark) {
    value.Set(kDark, true);
  }
  for (const auto& [name, known] : kFonts) {
    if (known == font) {
      value.Set(kFont, name);
    }
  }
  if (text_size != 100) {
    value.Set(kTextSize, text_size);
  }
  if (!hidden.empty()) {
    base::ListValue parts;
    for (const HiddenPart& part : hidden) {
      parts.Append(base::DictValue()
                       .Set(kSelector, part.selector)
                       .Set(kName, part.name));
    }
    value.Set(kHidden, std::move(parts));
  }
  if (!css.empty()) {
    value.Set(kCss, css);
  }
  return value;
}

bool Boost::IsEmpty() const {
  return !color && !is_dark && font == Font::kOriginal && text_size == 100 &&
         hidden.empty() &&
         base::TrimWhitespaceASCII(css, base::TRIM_ALL).empty();
}

bool IsSafeSelector(std::string_view selector) {
  if (base::TrimWhitespaceASCII(selector, base::TRIM_ALL).empty() ||
      selector.size() > kMaxSelectorSize ||
      selector.find("/*") != std::string_view::npos) {
    return false;
  }
  std::vector<char> open;
  char quote = 0;
  for (const char c : selector) {
    // They aren't needed, even inside a string.
    if (base::IsAsciiControl(c) ||
        std::string_view("{};\\@<").find(c) != std::string_view::npos) {
      return false;
    }
    if (quote) {
      quote = c == quote ? 0 : quote;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == '(' || c == '[') {
      open.push_back(c == '(' ? ')' : ']');
    } else if (c == ')' || c == ']') {
      if (open.empty() || open.back() != c) {
        return false;
      }
      open.pop_back();
    }
  }
  return open.empty() && !quote;
}

bool CanLoadThings(std::string_view css) {
  // With and without the escapes, because in a string they aren't undone twice.
  // Comments can't be in the middle of these words.
  static constexpr auto kWords = std::to_array<std::string_view>(
      {"url(", "src(", "image(", "image-set(", "@import", "@font-face"});
  const std::array<std::string, 2> texts = {base::ToLowerASCII(css),
                                            base::ToLowerASCII(Unescape(css))};
  return std::ranges::any_of(texts, [](const std::string& text) {
    return std::ranges::any_of(kWords, [&text](std::string_view word) {
      return text.find(word) != std::string::npos;
    });
  });
}

}  // namespace munkin
