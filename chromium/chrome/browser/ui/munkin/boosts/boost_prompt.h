// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PROMPT_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PROMPT_H_

#include <optional>
#include <string>
#include <string_view>

#include "chrome/browser/ui/munkin/boosts/boost.h"

namespace munkin {

// Returns what the AI has to know to change boosts.
std::string GetBoostInstructions();

// Returns the message that asks for `request` about the page at `url`, whose
// parts are in `outline`. `mark` tells what comes from the page apart, so it
// has to be random.
std::string BuildBoostPrompt(std::string_view request,
                             std::string_view url,
                             std::string_view outline,
                             const Boost& current,
                             std::string_view mark);

struct BoostAnswer {
  // What the AI says, for the person.
  std::string text;
  // `current` with what it proposes to change, if it's anything.
  std::optional<Boost> boost;
};
BoostAnswer ParseBoostAnswer(std::string_view answer, const Boost& current);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_PROMPT_H_
