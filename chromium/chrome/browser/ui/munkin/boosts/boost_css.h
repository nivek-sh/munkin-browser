// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CSS_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CSS_H_

#include <string>
#include <string_view>

namespace munkin {

struct Boost;

// Returns the style sheet for the pages of the site of `boost`, or an empty
// string if it doesn't need one. The dark mode and the size of the text aren't
// in it, because Chromium does them.
std::string GetBoostCss(const Boost& boost);

// Returns `css` with every declaration marked as important. Otherwise what
// someone writes would lose against the site's own style, which is the one that
// they want to change.
std::string MakeImportant(std::string_view css);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CSS_H_
