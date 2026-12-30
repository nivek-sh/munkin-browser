// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_profile.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/base_paths.h"
#include "base/json/values_util.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/common/chrome_paths.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// Enough for any person, and few enough to go through them in each page.
constexpr size_t kMaxSites = 2000;
constexpr size_t kMaxNameSize = 80;

template <typename T, size_t kSize>
using Names = std::array<std::pair<T, std::string_view>, kSize>;

constexpr Names<SpaceAccess, 3> kAccessNames = {{
    {SpaceAccess::kNone, "none"},
    {SpaceAccess::kRead, "read"},
    {SpaceAccess::kAct, "act"},
}};
constexpr Names<FileAccess, 3> kFileNames = {{
    {FileAccess::kNone, "none"},
    {FileAccess::kAsk, "ask"},
    {FileAccess::kListed, "listed"},
}};

// The first one is for what it doesn't know.
template <typename T, size_t kSize>
T FromName(const Names<T, kSize>& names, const std::string* name) {
  const auto found = std::ranges::find_if(
      names, [&](const auto& pair) { return name && pair.second == *name; });
  return found == names.end() ? names.front().first : found->first;
}

template <typename T, size_t kSize>
std::string_view ToName(const Names<T, kSize>& names, T value) {
  return std::ranges::find(names, value, &std::pair<T, std::string_view>::first)
      ->second;
}

std::vector<std::string> ReadSites(const base::ListValue* list,
                                   bool is_allowed) {
  std::vector<std::string> sites;
  if (!list) {
    return sites;
  }
  for (const base::Value& value : *list) {
    if (value.is_string() && sites.size() < kMaxSites &&
        IsAgentSite(value.GetString(), is_allowed) &&
        !std::ranges::contains(sites, value.GetString())) {
      sites.push_back(value.GetString());
    }
  }
  return sites;
}

base::ListValue WriteSites(const std::vector<std::string>& sites) {
  base::ListValue list;
  for (const std::string& site : sites) {
    list.Append(site);
  }
  return list;
}

SpacePermissions ReadPermissions(const base::DictValue& value) {
  SpacePermissions permissions;
  permissions.access = FromName(kAccessNames, value.FindString("access"));
  permissions.allowed_sites =
      ReadSites(value.FindList("allowed"), /*is_allowed=*/true);
  permissions.blocked_sites =
      ReadSites(value.FindList("blocked"), /*is_allowed=*/false);
  permissions.asks_for_others = value.FindBool("asks").value_or(false);
  permissions.requires_container =
      value.FindBool("requires_container").value_or(true);
  return permissions;
}

base::DictValue WritePermissions(const SpacePermissions& permissions) {
  return base::DictValue()
      .Set("access", ToName(kAccessNames, permissions.access))
      .Set("allowed", WriteSites(permissions.allowed_sites))
      .Set("blocked", WriteSites(permissions.blocked_sites))
      .Set("asks", permissions.asks_for_others)
      .Set("requires_container", permissions.requires_container);
}

// Whether `inner` is `outer` or something inside it.
bool Contains(const base::FilePath& outer, const base::FilePath& inner) {
#if BUILDFLAG(IS_WIN)
  const auto to_lower = [](const base::FilePath& path) {
    return base::FilePath(base::ToLowerASCII(path.value()));
  };
  return to_lower(outer) == to_lower(inner) ||
         to_lower(outer).IsParent(to_lower(inner));
#else
  return outer == inner || outer.IsParent(inner);
#endif
}

}  // namespace

SpacePermissions::SpacePermissions() = default;
SpacePermissions::SpacePermissions(const SpacePermissions&) = default;
SpacePermissions::SpacePermissions(SpacePermissions&&) = default;
SpacePermissions& SpacePermissions::operator=(const SpacePermissions&) =
    default;
SpacePermissions& SpacePermissions::operator=(SpacePermissions&&) = default;
SpacePermissions::~SpacePermissions() = default;

AgentProfile::AgentProfile() = default;
AgentProfile::AgentProfile(const AgentProfile&) = default;
AgentProfile::AgentProfile(AgentProfile&&) = default;
AgentProfile& AgentProfile::operator=(const AgentProfile&) = default;
AgentProfile& AgentProfile::operator=(AgentProfile&&) = default;
AgentProfile::~AgentProfile() = default;

// static
std::optional<AgentProfile> AgentProfile::FromValue(
    const base::DictValue& value) {
  AgentProfile profile;
  const std::string* const id = value.FindString("id");
  const std::string* const name = value.FindString("name");
  if (!id || id->empty() || !name) {
    return std::nullopt;
  }
  profile.id = *id;
  profile.name = std::string(base::TruncateUTF8ToByteSize(
      base::TrimWhitespaceASCII(*name, base::TRIM_ALL), kMaxNameSize));
  if (profile.name.empty()) {
    return std::nullopt;
  }
  if (const base::DictValue* const spaces = value.FindDict("spaces")) {
    for (const auto [space, permissions] : *spaces) {
      if (permissions.is_dict()) {
        profile.spaces[space] = ReadPermissions(permissions.GetDict());
      }
    }
  }
  profile.asks_by_default = value.FindBool("asks_by_default").value_or(false);
  profile.uploads = FromName(kFileNames, value.FindString("uploads"));
  if (const base::ListValue* const files = value.FindList("files")) {
    for (const base::Value& file : *files) {
      const std::optional<base::FilePath> path = base::ValueToFilePath(file);
      if (path && CanListPath(*path) &&
          !std::ranges::contains(profile.files, *path)) {
        profile.files.push_back(*path);
      }
    }
  }
  profile.asks_to_download = value.FindBool("asks_to_download").value_or(false);
  profile.asks_to_send_forms =
      value.FindBool("asks_to_send_forms").value_or(false);
  profile.takes_tabs = value.FindBool("takes_tabs").value_or(false);
  profile.max_pages =
      std::clamp(value.FindInt("max_pages").value_or(1), 1, kMaxPages);
  if (const base::DictValue* const ai = value.FindDict("ai")) {
    profile.ai = AgentChoice::FromValue(*ai);
    if (profile.ai && !IsSafeId(profile.ai->model)) {
      profile.ai->model.clear();
    }
    if (profile.ai && !IsSafeId(profile.ai->effort)) {
      profile.ai->effort.clear();
    }
  }
  return profile;
}

base::DictValue AgentProfile::ToValue() const {
  base::DictValue all_spaces;
  for (const auto& [space, permissions] : spaces) {
    all_spaces.Set(space, WritePermissions(permissions));
  }
  base::ListValue all_files;
  for (const base::FilePath& file : files) {
    all_files.Append(base::FilePathToValue(file));
  }
  base::DictValue value = base::DictValue()
                              .Set("id", id)
                              .Set("name", name)
                              .Set("spaces", std::move(all_spaces))
                              .Set("asks_by_default", asks_by_default)
                              .Set("uploads", ToName(kFileNames, uploads))
                              .Set("files", std::move(all_files))
                              .Set("asks_to_download", asks_to_download)
                              .Set("asks_to_send_forms", asks_to_send_forms)
                              .Set("takes_tabs", takes_tabs)
                              .Set("max_pages", max_pages);
  if (ai) {
    value.Set("ai", ai->ToValue());
  }
  return value;
}

SiteDecision DecideSite(const GURL& url,
                        const SpacePermissions& permissions,
                        const std::vector<std::string>& blocked_everywhere) {
  if (permissions.access == SpaceAccess::kNone || !url.is_valid() ||
      !url.SchemeIsHTTPOrHTTPS() ||
      MatchesAnyAgentSite(blocked_everywhere, url) ||
      MatchesAnyAgentSite(permissions.blocked_sites, url)) {
    return SiteDecision::kBlocked;
  }
  if (MatchesAnyAgentSite(permissions.allowed_sites, url)) {
    return SiteDecision::kAllowed;
  }
  return permissions.asks_for_others ? SiteDecision::kAsk
                                     : SiteDecision::kBlocked;
}

std::optional<SiteDecision> DecideTab(
    const GURL& url,
    const std::string& space,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere) {
  std::optional<SiteDecision> strictest;
  for (const auto& [id, each] : permissions.spaces) {
    if ((space.empty() || id == space) && each.access != SpaceAccess::kNone) {
      const SiteDecision decision = DecideSite(url, each, blocked_everywhere);
      strictest = strictest ? std::max(*strictest, decision) : decision;
    }
  }
  return strictest;
}

bool CanListPath(const base::FilePath& path) {
  if (!path.IsAbsolute() || path.ReferencesParent() || path == path.DirName()) {
    return false;
  }
  std::vector<base::FilePath> places;
  const auto add = [&](int key) {
    if (base::FilePath place; base::PathService::Get(key, &place)) {
      places.push_back(std::move(place));
    }
  };
#if BUILDFLAG(IS_WIN)
  add(base::DIR_WINDOWS);
  add(base::DIR_ROAMING_APP_DATA);
  add(base::DIR_LOCAL_APP_DATA);
#endif
  add(chrome::DIR_USER_DATA);
  if (std::ranges::any_of(places, [&](const base::FilePath& place) {
        return Contains(place, path) || Contains(path, place);
      })) {
    return false;
  }
  base::FilePath home;
  return !base::PathService::Get(base::DIR_HOME, &home) ||
         !Contains(path, home);
}

}  // namespace munkin
