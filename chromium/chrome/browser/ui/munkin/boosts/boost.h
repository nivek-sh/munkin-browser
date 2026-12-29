// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/values.h"
#include "third_party/skia/include/core/SkColor.h"

namespace munkin {

// What someone changes in how a site looks.
struct Boost {
  // The kinds of fonts, instead of names, so that a boost works in any system.
  enum class Font { kOriginal, kSerif, kRound, kMono };

  // A part of the page that isn't shown.
  struct HiddenPart {
    std::string selector;
    // What it's called when it's shown to people. It can be empty.
    std::string name;

    friend bool operator==(const HiddenPart&, const HiddenPart&) = default;
  };

  static constexpr int kMinIntensity = 10;
  static constexpr int kMaxIntensity = 100;
  static constexpr int kDefaultIntensity = 60;
  static constexpr int kMinTextSize = 70;
  static constexpr int kMaxTextSize = 200;
  static constexpr size_t kMaxHiddenParts = 200;
  static constexpr size_t kMaxCssSize = 64 * 1024;

  Boost();
  Boost(const Boost&);
  Boost(Boost&&);
  Boost& operator=(const Boost&);
  Boost& operator=(Boost&&);
  ~Boost();

  // Drops what isn't valid, because it may come from a file or from an AI.
  static Boost FromValue(const base::DictValue& value);
  base::DictValue ToValue() const;

  // Whether it changes nothing, even if it's on.
  bool IsEmpty() const;

  friend bool operator==(const Boost&, const Boost&) = default;

  bool is_on = true;
  std::optional<SkColor> color;
  int intensity = kDefaultIntensity;
  bool is_dark = false;
  Font font = Font::kOriginal;
  // In percent.
  int text_size = 100;
  std::vector<HiddenPart> hidden;
  std::string css;
};

// Whether `selector` can be in a rule without changing the rest of the style
// sheet. It doesn't tell if it's a valid one.
bool IsSafeSelector(std::string_view selector);

// Whether `css` could load something from the Internet. Someone else's style
// must not, because the address can tell what there is in the page.
bool CanLoadThings(std::string_view css);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_H_
