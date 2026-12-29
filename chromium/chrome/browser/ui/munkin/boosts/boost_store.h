// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_STORE_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_STORE_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "chrome/browser/ui/munkin/boosts/boost.h"

class PrefRegistrySimple;
class PrefService;

namespace munkin {

// The boosts of every site, as site_rules.h names them, without a path. A site
// has one for every space, and maybe others for only one of them.
inline constexpr char kBoostsPref[] = "munkin.boosts";

void RegisterBoostPrefs(PrefRegistrySimple* registry);

// Returns the boost for the pages of `site` in the space with the id `space`,
// which is an empty string where there are no spaces. It's an empty one if the
// site has none.
Boost GetBoost(const PrefService& prefs,
               std::string_view site,
               std::string_view space);

// Whether that boost is only for that space.
bool HasOwnBoost(const PrefService& prefs,
                 std::string_view site,
                 std::string_view space);

// Changes the one that GetBoost() returns.
void SetBoost(PrefService& prefs,
              std::string_view site,
              std::string_view space,
              const Boost& boost);

// Gives the space a boost of its own, that starts like the one that it had, or
// takes it away.
void SetHasOwnBoost(PrefService& prefs,
                    std::string_view site,
                    std::string_view space,
                    bool has_own);

struct StoredBoost {
  std::string site;
  // Empty if it's for all of them.
  std::string space;
  Boost boost;
};
// Returns all of them, by site.
std::vector<StoredBoost> GetAllBoosts(const PrefService& prefs);

// These are about exactly one of them.
void ReplaceBoost(PrefService& prefs, const StoredBoost& stored);
void RemoveBoost(PrefService& prefs,
                 std::string_view site,
                 std::string_view space);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_STORE_H_
