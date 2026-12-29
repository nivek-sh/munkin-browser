// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_store.h"

#include <utility>

#include "base/values.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"

namespace munkin {

namespace {

// A site has a dictionary with its general boost and with the ones of the
// spaces, by their ids.
constexpr char kGeneral[] = "all";
constexpr char kSpaces[] = "spaces";

const base::DictValue* FindGeneral(const PrefService& prefs,
                                   std::string_view site) {
  const base::DictValue* const boosts =
      prefs.GetDict(kBoostsPref).FindDict(site);
  return boosts ? boosts->FindDict(kGeneral) : nullptr;
}

const base::DictValue* FindOwn(const PrefService& prefs,
                               std::string_view site,
                               std::string_view space) {
  const base::DictValue* const boosts =
      prefs.GetDict(kBoostsPref).FindDict(site);
  const base::DictValue* const spaces =
      boosts && !space.empty() ? boosts->FindDict(kSpaces) : nullptr;
  return spaces ? spaces->FindDict(space) : nullptr;
}

}  // namespace

void RegisterBoostPrefs(PrefRegistrySimple* registry) {
  registry->RegisterDictionaryPref(kBoostsPref);
}

Boost GetBoost(const PrefService& prefs,
               std::string_view site,
               std::string_view space) {
  const base::DictValue* value = FindOwn(prefs, site, space);
  if (!value) {
    value = FindGeneral(prefs, site);
  }
  return value ? Boost::FromValue(*value) : Boost();
}

bool HasOwnBoost(const PrefService& prefs,
                 std::string_view site,
                 std::string_view space) {
  return FindOwn(prefs, site, space);
}

void SetBoost(PrefService& prefs,
              std::string_view site,
              std::string_view space,
              const Boost& boost) {
  const bool is_own = HasOwnBoost(prefs, site, space);
  // An empty one of a space means that the general one isn't for it.
  if (!is_own && boost.IsEmpty()) {
    RemoveBoost(prefs, site, "");
    return;
  }
  ReplaceBoost(prefs, {.site = std::string(site),
                       .space = is_own ? std::string(space) : std::string(),
                       .boost = boost});
}

void SetHasOwnBoost(PrefService& prefs,
                    std::string_view site,
                    std::string_view space,
                    bool has_own) {
  if (space.empty() || has_own == HasOwnBoost(prefs, site, space)) {
    return;
  }
  if (has_own) {
    ReplaceBoost(prefs, {.site = std::string(site),
                         .space = std::string(space),
                         .boost = GetBoost(prefs, site, space)});
  } else {
    RemoveBoost(prefs, site, space);
  }
}

std::vector<StoredBoost> GetAllBoosts(const PrefService& prefs) {
  std::vector<StoredBoost> all;
  for (const auto [site, value] : prefs.GetDict(kBoostsPref)) {
    if (const base::DictValue* const general = FindGeneral(prefs, site)) {
      all.push_back({.site = site, .boost = Boost::FromValue(*general)});
    }
    const base::DictValue* const spaces =
        value.is_dict() ? value.GetDict().FindDict(kSpaces) : nullptr;
    if (!spaces) {
      continue;
    }
    for (const auto [space, own] : *spaces) {
      if (own.is_dict()) {
        all.push_back({.site = site,
                       .space = space,
                       .boost = Boost::FromValue(own.GetDict())});
      }
    }
  }
  return all;
}

void ReplaceBoost(PrefService& prefs, const StoredBoost& stored) {
  ScopedDictPrefUpdate update(&prefs, kBoostsPref);
  base::DictValue* const boosts = update->EnsureDict(stored.site);
  if (stored.space.empty()) {
    boosts->Set(kGeneral, stored.boost.ToValue());
  } else {
    boosts->EnsureDict(kSpaces)->Set(stored.space, stored.boost.ToValue());
  }
}

void RemoveBoost(PrefService& prefs,
                 std::string_view site,
                 std::string_view space) {
  if (!prefs.GetDict(kBoostsPref).FindDict(site)) {
    return;
  }
  ScopedDictPrefUpdate update(&prefs, kBoostsPref);
  base::DictValue* const boosts = update->FindDict(site);
  if (space.empty()) {
    boosts->Remove(kGeneral);
  } else if (base::DictValue* const spaces = boosts->FindDict(kSpaces)) {
    spaces->Remove(space);
    if (spaces->empty()) {
      boosts->Remove(kSpaces);
    }
  }
  if (boosts->empty()) {
    update->Remove(site);
  }
}

}  // namespace munkin
