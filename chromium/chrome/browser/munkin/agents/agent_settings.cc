// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_settings.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/base64.h"
#include "base/json/values_util.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/uuid.h"
#include "chrome/browser/munkin/agents/agent_history_prefs.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/common/munkin/agent_key.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "crypto/secure_util.h"
#include "crypto/sha2.h"
#include "url/gurl.h"

namespace munkin {

namespace {

constexpr std::string_view kModeOfProgram = "program";

// What the ids of the profiles that only use a space begin with.
constexpr std::string_view kSpaceProfile = "space-";

constexpr char kOnPref[] = "munkin.agents.enabled";
constexpr char kChannelPref[] = "munkin.agents.channel";
constexpr char kProfilesPref[] = "munkin.agents.profiles";
constexpr char kProgramsPref[] = "munkin.agents.programs";
constexpr char kBlockedSitesPref[] = "munkin.agents.blocked_sites";
constexpr char kLastWindowPref[] = "munkin.agents.last_window";
constexpr char kMaxAgentsPref[] = "munkin.agents.max_agents";
constexpr char kDaysToKeepPref[] = "munkin.agents.days_to_keep";

constexpr size_t kMaxNameSize = 80;

std::string CleanName(const std::string& name) {
  return std::string(base::TruncateUTF8ToByteSize(
      base::TrimWhitespaceASCII(name, base::TRIM_ALL), kMaxNameSize));
}

std::string GetHash(std::string_view secret) {
  return base::Base64Encode(crypto::SHA256HashString(secret));
}

bool IsSameName(std::string_view a, std::string_view b) {
  // Enough to tell them apart when they are read.
  return base::EqualsCaseInsensitiveASCII(a, b);
}

std::optional<AuthorizedProgram> ReadProgram(const base::DictValue& value) {
  const std::string* const id = value.FindString("id");
  const std::string* const name = value.FindString("name");
  const std::string* const kind = value.FindString("kind");
  const std::string* const key_hash = value.FindString("key_hash");
  const std::string* const profile = value.FindString("profile");
  if (!id || !name || !key_hash || key_hash->empty() || !profile) {
    return std::nullopt;
  }
  AuthorizedProgram program;
  program.id = *id;
  program.name = *name;
  program.kind = kind ? *kind : std::string();
  program.key_hash = *key_hash;
  program.profile = *profile;
  if (const base::ListValue* const others = value.FindList("other_profiles")) {
    for (const base::Value& other : *others) {
      if (other.is_string()) {
        program.other_profiles.push_back(other.GetString());
      }
    }
  }
  if (const std::string* const place = value.FindString("ask_place")) {
    program.ask_place = GetAskPlace(*place);
  }
  if (const std::string* const mode = value.FindString("mode")) {
    program.mode = GetProgramMode(*mode);
  }
  program.last_used =
      base::ValueToTime(value.Find("last_used")).value_or(base::Time());
  return program;
}

base::DictValue WriteProgram(const AuthorizedProgram& program) {
  base::ListValue others;
  for (const std::string& profile : program.other_profiles) {
    others.Append(profile);
  }
  return base::DictValue()
      .Set("id", program.id)
      .Set("name", program.name)
      .Set("kind", program.kind)
      .Set("key_hash", program.key_hash)
      .Set("profile", program.profile)
      .Set("other_profiles", std::move(others))
      .Set("ask_place", GetAskPlaceName(program.ask_place))
      .Set("mode", GetProgramModeName(program.mode))
      .Set("last_used", base::TimeToValue(program.last_used));
}

}  // namespace

AuthorizedProgram::AuthorizedProgram() = default;
AuthorizedProgram::AuthorizedProgram(const AuthorizedProgram&) = default;
AuthorizedProgram::AuthorizedProgram(AuthorizedProgram&&) = default;
AuthorizedProgram& AuthorizedProgram::operator=(const AuthorizedProgram&) =
    default;
AuthorizedProgram& AuthorizedProgram::operator=(AuthorizedProgram&&) = default;
AuthorizedProgram::~AuthorizedProgram() = default;

std::string_view GetProgramModeName(std::optional<AgentMode> mode) {
  return mode ? GetAgentModeName(*mode) : kModeOfProgram;
}

std::optional<AgentMode> GetProgramMode(std::string_view name) {
  return name == kModeOfProgram ? std::nullopt
                                : std::optional(FindAgentMode(name).value_or(
                                      AgentMode::kSupervised));
}

std::string_view GetAskPlaceName(AskPlace place) {
  switch (place) {
    case AskPlace::kMunkin:
      return "munkin";
    case AskPlace::kProgram:
      return "program";
    case AskPlace::kProgramForAll:
      return "program_for_all";
  }
}

AskPlace GetAskPlace(std::string_view name) {
  for (const AskPlace place : {AskPlace::kMunkin, AskPlace::kProgramForAll}) {
    if (name == GetAskPlaceName(place)) {
      return place;
    }
  }
  return AskPlace::kProgram;
}

AgentSettings::AgentSettings(PrefService* prefs)
    : prefs_(*prefs),
      is_on_(prefs->GetBoolean(kOnPref)),
      channel_(prefs->GetString(kChannelPref)) {
  if (!IsAgentChannel(channel_)) {
    channel_ = AgentKey::CreateChannel();
    prefs->SetString(kChannelPref, channel_);
  }
  for (const base::Value& value : prefs->GetList(kProfilesPref)) {
    std::optional<AgentProfile> profile =
        value.is_dict() ? AgentProfile::FromValue(value.GetDict())
                        : std::nullopt;
    if (profile && !FindProfile(profile->id)) {
      profiles_.push_back(std::move(*profile));
    }
  }
  for (const base::Value& value : prefs->GetList(kProgramsPref)) {
    std::optional<AuthorizedProgram> program =
        value.is_dict() ? ReadProgram(value.GetDict()) : std::nullopt;
    if (program && !FindProgram(program->id)) {
      programs_.push_back(std::move(*program));
    }
  }
  for (const base::Value& value : prefs->GetList(kBlockedSitesPref)) {
    if (value.is_string() &&
        IsAgentSite(value.GetString(), /*is_allowed=*/false)) {
      blocked_sites_.push_back(value.GetString());
    }
  }
}

AgentSettings::~AgentSettings() = default;

// static
void AgentSettings::RegisterPrefs(PrefRegistrySimple* registry) {
  registry->RegisterBooleanPref(kOnPref, false);
  registry->RegisterStringPref(kChannelPref, std::string());
  registry->RegisterListPref(kProfilesPref);
  registry->RegisterListPref(kProgramsPref);
  registry->RegisterListPref(kBlockedSitesPref);
  registry->RegisterIntegerPref(kLastWindowPref,
                                static_cast<int>(LastWindow::kAsk));
  registry->RegisterIntegerPref(kMaxAgentsPref, 4);
  registry->RegisterIntegerPref(kDaysToKeepPref, 30);
  registry->RegisterBooleanPref(kDeleteAgentHistoryPref, true);
  registry->RegisterBooleanPref(kDeleteAgentHistoryOnExitPref, false);
}

base::CallbackListSubscription AgentSettings::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

void AgentSettings::SetOn(bool is_on) {
  if (is_on_ != is_on) {
    is_on_ = is_on;
    prefs_->SetBoolean(kOnPref, is_on);
    changed_callbacks_.Notify();
  }
}

AgentSettings::LastWindow AgentSettings::last_window() const {
  const int value = prefs_->GetInteger(kLastWindowPref);
  return value == static_cast<int>(LastWindow::kKeep) ||
                 value == static_cast<int>(LastWindow::kStop)
             ? static_cast<LastWindow>(value)
             : LastWindow::kAsk;
}

void AgentSettings::SetLastWindow(LastWindow last_window) {
  prefs_->SetInteger(kLastWindowPref, static_cast<int>(last_window));
  changed_callbacks_.Notify();
}

int AgentSettings::max_agents() const {
  return std::clamp(prefs_->GetInteger(kMaxAgentsPref), 1, kMostAgents);
}

void AgentSettings::SetMaxAgents(int max_agents) {
  prefs_->SetInteger(kMaxAgentsPref, max_agents);
  changed_callbacks_.Notify();
}

int AgentSettings::days_to_keep() const {
  return std::clamp(prefs_->GetInteger(kDaysToKeepPref), 0, 365);
}

void AgentSettings::SetDaysToKeep(int days) {
  prefs_->SetInteger(kDaysToKeepPref, days);
  changed_callbacks_.Notify();
}

const AgentProfile* AgentSettings::FindProfile(std::string_view id) const {
  const auto profile = std::ranges::find(profiles_, id, &AgentProfile::id);
  return profile == profiles_.end() ? nullptr : &*profile;
}

const AgentProfile* AgentSettings::FindProfileByName(
    std::string_view name) const {
  const auto profile =
      std::ranges::find_if(profiles_, [&](const AgentProfile& profile) {
        return IsSameName(profile.name, name);
      });
  return profile == profiles_.end() ? nullptr : &*profile;
}

bool AgentSettings::SaveProfile(const AgentProfile& profile) {
  const AgentProfile* const same_name = FindProfileByName(profile.name);
  if (profile.id.empty() || profile.name.empty() ||
      (same_name && same_name->id != profile.id)) {
    return false;
  }
  const auto old = std::ranges::find(profiles_, profile.id, &AgentProfile::id);
  if (old == profiles_.end()) {
    profiles_.push_back(profile);
  } else {
    *old = profile;
  }
  SaveProfiles();
  return true;
}

bool AgentSettings::RemoveProfile(std::string_view id) {
  const bool is_used =
      std::ranges::any_of(programs_, [&](const AuthorizedProgram& program) {
        return program.profile == id ||
               std::ranges::contains(program.other_profiles, id);
      });
  if (is_used || profiles_.size() < 2 || !FindProfile(id)) {
    return false;
  }
  std::erase_if(profiles_,
                [&](const AgentProfile& profile) { return profile.id == id; });
  SaveProfiles();
  return true;
}

bool AgentSettings::AddSite(std::string_view id,
                            std::string_view space,
                            const GURL& url,
                            bool is_allowed) {
  const AgentProfile* const found = FindProfile(id);
  if (!found) {
    return false;
  }
  const std::string site = GetAgentSiteOf(url);
  AgentProfile profile = *found;
  for (auto& [each, permissions] : profile.spaces) {
    if (permissions.access == SpaceAccess::kNone ||
        (!space.empty() && space != each)) {
      continue;
    }
    std::vector<std::string>& sites =
        is_allowed ? permissions.allowed_sites : permissions.blocked_sites;
    std::vector<std::string>& others =
        is_allowed ? permissions.blocked_sites : permissions.allowed_sites;
    if (!std::ranges::contains(sites, site)) {
      sites.push_back(site);
    }
    std::erase(others, site);
    if (is_allowed && DecideSite(url, permissions, blocked_sites_) !=
                          SiteDecision::kAllowed) {
      return false;
    }
  }
  if (profile != *found) {
    SaveProfile(profile);
  }
  return true;
}

void AgentSettings::ForgetSite(std::string_view id,
                               std::string_view space,
                               const GURL& url) {
  const auto matches = [&](const std::string& site) {
    return MatchesAgentSite(site, url);
  };
  if (const AgentProfile* const found = FindProfile(id)) {
    AgentProfile profile = *found;
    for (auto& [each, permissions] : profile.spaces) {
      if (space.empty() || space == each) {
        std::erase_if(permissions.allowed_sites, matches);
        std::erase_if(permissions.blocked_sites, matches);
      }
    }
    if (profile != *found) {
      SaveProfile(profile);
    }
  }
  std::vector<std::string> blocked = blocked_sites_;
  if (std::erase_if(blocked, matches)) {
    SetBlockedSites(blocked);
  }
}

void AgentSettings::BlockSiteEverywhere(const GURL& url) {
  const std::string site = GetAgentSiteOf(url);
  if (!std::ranges::contains(blocked_sites_, site)) {
    std::vector<std::string> blocked = blocked_sites_;
    blocked.push_back(site);
    SetBlockedSites(blocked);
  }
}

void AgentSettings::RemoveSpace(std::string_view space) {
  size_t removed = 0;
  for (AgentProfile& profile : profiles_) {
    removed += std::erase_if(profile.spaces, [&](const auto& permissions) {
      return permissions.first == space;
    });
  }
  // Nobody else has a use for it. It stays if some program has it.
  if (!RemoveProfile(GetSpaceProfileId(space)) && removed) {
    SaveProfiles();
  }
}

// static
std::string AgentSettings::GetSpaceProfileId(std::string_view space) {
  return base::StrCat({kSpaceProfile, space});
}

// static
bool AgentSettings::IsSpaceProfileId(std::string_view id) {
  return id.starts_with(kSpaceProfile);
}

std::string AgentSettings::AddSpaceProfile(const std::string& space,
                                           const std::string& name) {
  AgentProfile profile;
  profile.id = GetSpaceProfileId(space);
  if (FindProfile(profile.id)) {
    return profile.id;
  }
  SpacePermissions& permissions = profile.spaces[space];
  permissions.access = SpaceAccess::kAct;
  permissions.asks_for_others = true;
  const std::string clean_name = CleanName(name);
  profile.name = clean_name;
  for (int i = 2; FindProfileByName(profile.name); ++i) {
    profile.name = base::StrCat({clean_name, " ", base::NumberToString(i)});
  }
  return SaveProfile(profile) ? profile.id : std::string();
}

const AuthorizedProgram* AgentSettings::FindProgram(std::string_view id) const {
  for (const auto* const programs : {&programs_, &own_programs_}) {
    const auto program =
        std::ranges::find(*programs, id, &AuthorizedProgram::id);
    if (program != programs->end()) {
      return &*program;
    }
  }
  return nullptr;
}

const AuthorizedProgram* AgentSettings::FindProgramBySecret(
    std::string_view secret) const {
  const std::string hash = GetHash(secret);
  const AuthorizedProgram* found = nullptr;
  for (const auto* const programs : {&programs_, &own_programs_}) {
    for (const AuthorizedProgram& program : *programs) {
      if (crypto::SecureMemEqual(base::as_byte_span(program.key_hash),
                                 base::as_byte_span(hash))) {
        found = &program;
      }
    }
  }
  return found;
}

std::string AgentSettings::AddProgram(const std::string& name,
                                      const std::string& kind,
                                      const std::string& profile) {
  const std::string clean_name = CleanName(name);
  if (clean_name.empty() || !FindProfile(profile)) {
    return std::string();
  }
  const AgentKey key = AgentKey::Create(channel_);
  AuthorizedProgram program;
  program.id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  program.name = clean_name;
  program.kind = kind;
  program.key_hash = GetHash(key.secret);
  program.profile = profile;
  programs_.push_back(std::move(program));
  SavePrograms();
  return key.ToString();
}

bool AgentSettings::EditProgram(std::string_view id,
                                const std::string& name,
                                const std::string& profile,
                                const std::vector<std::string>& other_profiles,
                                AskPlace ask_place,
                                std::optional<AgentMode> mode) {
  const auto program = std::ranges::find(programs_, id, &AuthorizedProgram::id);
  const std::string clean_name = CleanName(name);
  if (program == programs_.end() || clean_name.empty() ||
      !FindProfile(profile)) {
    return false;
  }
  program->name = clean_name;
  program->profile = profile;
  program->ask_place = ask_place;
  program->mode = mode;
  program->other_profiles.clear();
  for (const std::string& other : other_profiles) {
    if (other != profile && FindProfile(other) &&
        !std::ranges::contains(program->other_profiles, other)) {
      program->other_profiles.push_back(other);
    }
  }
  SavePrograms();
  return true;
}

void AgentSettings::RemoveProgram(std::string_view id) {
  if (std::erase_if(programs_, [&](const AuthorizedProgram& program) {
        return program.id == id;
      })) {
    SavePrograms();
  }
}

std::optional<AgentSettings::OwnProgram> AgentSettings::AddOwnProgram(
    const std::string& name,
    const std::string& kind,
    const std::string& profile,
    AgentMode mode) {
  if (!FindProfile(profile)) {
    return std::nullopt;
  }
  const AgentKey key = AgentKey::Create(channel_);
  AuthorizedProgram program;
  program.id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  program.name = name;
  program.kind = kind;
  program.key_hash = GetHash(key.secret);
  program.profile = profile;
  // The person sees it next to its questions, which are in the browser.
  program.ask_place = AskPlace::kMunkin;
  program.mode = mode;
  own_programs_.push_back(program);
  changed_callbacks_.Notify();
  return OwnProgram{program.id, key.ToString()};
}

void AgentSettings::SetOwnMode(std::string_view id, AgentMode mode) {
  const auto program =
      std::ranges::find(own_programs_, id, &AuthorizedProgram::id);
  if (program != own_programs_.end() && program->mode != mode) {
    program->mode = mode;
    changed_callbacks_.Notify();
  }
}

bool AgentSettings::IsOwnProgram(std::string_view id) const {
  return std::ranges::contains(own_programs_, id, &AuthorizedProgram::id);
}

void AgentSettings::RemoveOwnProgram(std::string_view id) {
  if (std::erase_if(own_programs_, [&](const AuthorizedProgram& program) {
        return program.id == id;
      })) {
    changed_callbacks_.Notify();
  }
}

void AgentSettings::SetUsed(std::string_view id, base::Time time) {
  const auto program = std::ranges::find(programs_, id, &AuthorizedProgram::id);
  if (program != programs_.end()) {
    program->last_used = time;
    // Nobody has to know: it happens all the time.
    SavePrograms(/*notify=*/false);
  }
}

void AgentSettings::SetBlockedSites(const std::vector<std::string>& sites) {
  blocked_sites_.clear();
  base::ListValue list;
  for (const std::string& site : sites) {
    if (IsAgentSite(site, /*is_allowed=*/false) &&
        !std::ranges::contains(blocked_sites_, site)) {
      blocked_sites_.push_back(site);
      list.Append(site);
    }
  }
  prefs_->SetList(kBlockedSitesPref, std::move(list));
  changed_callbacks_.Notify();
}

void AgentSettings::SaveProfiles() {
  base::ListValue list;
  for (const AgentProfile& profile : profiles_) {
    list.Append(profile.ToValue());
  }
  prefs_->SetList(kProfilesPref, std::move(list));
  changed_callbacks_.Notify();
}

void AgentSettings::SavePrograms(bool notify) {
  base::ListValue list;
  for (const AuthorizedProgram& program : programs_) {
    list.Append(WriteProgram(program));
  }
  prefs_->SetList(kProgramsPref, std::move(list));
  if (notify) {
    changed_callbacks_.Notify();
  }
}

}  // namespace munkin
