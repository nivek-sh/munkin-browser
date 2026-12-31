// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SETTINGS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SETTINGS_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/common/munkin/agent_mode.h"

class GURL;
class PrefRegistrySimple;
class PrefService;

namespace munkin {

// Where the person can answer what a program asks to do. They always can in the
// browser.
enum class AskPlace {
  kMunkin,
  // In the program too, except what can't be undone and what sends something.
  kProgram,
  kProgramForAll,
};

// A program that the person lets use the browser.
struct AuthorizedProgram {
  AuthorizedProgram();
  AuthorizedProgram(const AuthorizedProgram&);
  AuthorizedProgram(AuthorizedProgram&&);
  AuthorizedProgram& operator=(const AuthorizedProgram&);
  AuthorizedProgram& operator=(AuthorizedProgram&&);
  ~AuthorizedProgram();

  std::string id;
  // The one that the person gives it.
  std::string name;
  // The one of the known programs that it is, as in GetProgramId(), or empty.
  std::string kind;
  // Of the secret of its key, which isn't kept.
  std::string key_hash;
  // The id of its usual profile, and the ones of the others that it can ask
  // for.
  std::string profile;
  std::vector<std::string> other_profiles;
  AskPlace ask_place = AskPlace::kProgram;
  // Without a value, it's the one that the program says that it's in, or
  // supervised if it doesn't.
  std::optional<AgentMode> mode = AgentMode::kSupervised;
  // Null until it's used.
  base::Time last_used;
};

// To write them in the preferences and for the page of settings. An unknown
// name is the usual place.
std::string_view GetAskPlaceName(AskPlace place);
AskPlace GetAskPlace(std::string_view name);
// The same for AuthorizedProgram::mode. An unknown name is supervised.
std::string_view GetProgramModeName(std::optional<AgentMode> mode);
std::optional<AgentMode> GetProgramMode(std::string_view name);

// What the person has decided about agents, which stays in the preferences.
class AgentSettings {
 public:
  explicit AgentSettings(PrefService* prefs);
  AgentSettings(const AgentSettings&) = delete;
  AgentSettings& operator=(const AgentSettings&) = delete;
  ~AgentSettings();

  static void RegisterPrefs(PrefRegistrySimple* registry);

  // Runs `callback` after any change, except the ones of when a program was
  // used.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  bool is_on() const { return is_on_; }
  void SetOn(bool is_on);

  // Where this profile of the browser listens.
  const std::string& channel() const { return channel_; }

  const std::vector<AgentProfile>& profiles() const { return profiles_; }
  const AgentProfile* FindProfile(std::string_view id) const;
  // Names are different from each other, whatever their case.
  const AgentProfile* FindProfileByName(std::string_view name) const;
  // Adds `profile`, or replaces the one with its id. Returns whether it could,
  // which needs a name that isn't taken.
  bool SaveProfile(const AgentProfile& profile);
  // It can't if some program uses it, or if it's the last one.
  bool RemoveProfile(std::string_view id);
  // Lets the profile with the id `id` go to the site of `url` without asking,
  // or never, in `space`, or in all of its spaces if it's empty. Returns
  // whether it could: a wider site can be blocked.
  bool AddSite(std::string_view id,
               std::string_view space,
               const GURL& url,
               bool is_allowed);
  // Takes the site of `url` out of the lists where AddSite() puts it, and out
  // of the one for all the profiles. The wider sites that it's in go too.
  void ForgetSite(std::string_view id, std::string_view space, const GURL& url);
  // Doesn't let any agent go to the site of `url`.
  void BlockSiteEverywhere(const GURL& url);
  // Returns the id of the profile that only uses `space` and asks for each
  // site. The first time it makes it, with `name` or something like it.
  static std::string GetSpaceProfileId(std::string_view space);
  static bool IsSpaceProfileId(std::string_view id);
  std::string AddSpaceProfile(const std::string& space,
                              const std::string& name);
  // Forgets a space that doesn't exist anymore.
  void RemoveSpace(std::string_view space);

  const std::vector<AuthorizedProgram>& programs() const { return programs_; }
  const AuthorizedProgram* FindProgram(std::string_view id) const;
  // Returns null if none has it.
  const AuthorizedProgram* FindProgramBySecret(std::string_view secret) const;
  // Adds a program with a new key, and returns it. It's the only time that it
  // can be known. Returns an empty string if the profile doesn't exist.
  std::string AddProgram(const std::string& name,
                         const std::string& kind,
                         const std::string& profile);
  // Returns whether it could.
  bool EditProgram(std::string_view id,
                   const std::string& name,
                   const std::string& profile,
                   const std::vector<std::string>& other_profiles,
                   AskPlace ask_place,
                   std::optional<AgentMode> mode);
  void RemoveProgram(std::string_view id);

  // A program that Munkin runs, only while it does. It isn't in programs() nor
  // written down, but it's found like the others.
  struct OwnProgram {
    std::string id;
    std::string key;
  };
  // Returns nothing if the profile doesn't exist.
  std::optional<OwnProgram> AddOwnProgram(const std::string& name,
                                          const std::string& kind,
                                          const std::string& profile,
                                          AgentMode mode);
  void SetOwnMode(std::string_view id, AgentMode mode);
  bool IsOwnProgram(std::string_view id) const;
  void RemoveOwnProgram(std::string_view id);
  // Whether anything can connect.
  bool HasPrograms() const {
    return !programs_.empty() || !own_programs_.empty();
  }
  void SetUsed(std::string_view id, base::Time time);

  // What happens to the agents that are working when the person closes the last
  // window.
  enum class LastWindow {
    kAsk,
    // They go on without it.
    kKeep,
    kStop,
  };
  LastWindow last_window() const;
  void SetLastWindow(LastWindow last_window);

  static constexpr int kMostAgents = 12;
  // How many can be connected at once.
  int max_agents() const;
  void SetMaxAgents(int max_agents);

  // How long what they do is kept, or 0 for not to keep it.
  int days_to_keep() const;
  void SetDaysToKeep(int days);

  // The sites where no agent goes, as in agent_sites.h.
  const std::vector<std::string>& blocked_sites() const {
    return blocked_sites_;
  }
  void SetBlockedSites(const std::vector<std::string>& sites);

 private:
  void SaveProfiles();
  void SavePrograms(bool notify = true);

  const raw_ref<PrefService> prefs_;
  bool is_on_ = false;
  std::string channel_;
  std::vector<AgentProfile> profiles_;
  std::vector<AuthorizedProgram> programs_;
  std::vector<AuthorizedProgram> own_programs_;
  std::vector<std::string> blocked_sites_;
  base::RepeatingClosureList changed_callbacks_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SETTINGS_H_
