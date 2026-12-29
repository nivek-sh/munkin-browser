// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_FILE_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_FILE_H_

#include <optional>
#include <string>
#include <string_view>

#include "chrome/browser/ui/munkin/boosts/boost.h"

namespace base {
class FilePath;
}  // namespace base

namespace munkin {

// A boost to give to someone else.
struct SharedBoost {
  std::string site;
  Boost boost;
  // Whether the file had styles that could load things, which are left out.
  bool is_cut = false;
};

std::string BoostToJson(const SharedBoost& shared);
// Returns nothing if `json` isn't a boost.
std::optional<SharedBoost> BoostFromJson(std::string_view json);

// These block.
bool WriteBoost(const base::FilePath& path, const SharedBoost& shared);
std::optional<SharedBoost> ReadBoost(const base::FilePath& path);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_FILE_H_
