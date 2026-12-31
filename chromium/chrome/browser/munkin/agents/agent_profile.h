// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PROFILE_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PROFILE_H_

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

class GURL;

namespace munkin {

// What an agent can do in a space.
enum class SpaceAccess {
  // The space doesn't exist for it.
  kNone,
  // It sees the tabs of the person, and reads them.
  kRead,
  // It also opens pages of its own, and uses them.
  kAct,
};

struct SpacePermissions {
  SpacePermissions();
  SpacePermissions(const SpacePermissions&);
  SpacePermissions(SpacePermissions&&);
  SpacePermissions& operator=(const SpacePermissions&);
  SpacePermissions& operator=(SpacePermissions&&);
  ~SpacePermissions();

  friend bool operator==(const SpacePermissions&,
                         const SpacePermissions&) = default;

  SpaceAccess access = SpaceAccess::kNone;
  // As in agent_sites.h. The blocked ones win.
  std::vector<std::string> allowed_sites;
  std::vector<std::string> blocked_sites;
  // What happens with the sites that are in neither list. If it doesn't ask
  // the person, they are blocked.
  bool asks_for_others = true;
  // Whether it can only open pages if the space has a container of its own.
  bool requires_container = false;
};

enum class FileAccess {
  // The person chooses each file.
  kAsk,
  // The agent chooses among the ones that they have chosen before.
  kListed,
  kNone,
};

// Everything that an agent can do, with a name. The person makes them, and
// chooses one for each program.
struct AgentProfile {
  static constexpr int kMaxPages = 12;

  AgentProfile();
  AgentProfile(const AgentProfile&);
  AgentProfile(AgentProfile&&);
  AgentProfile& operator=(const AgentProfile&);
  AgentProfile& operator=(AgentProfile&&);
  ~AgentProfile();

  // Returns nothing if `value` isn't a profile. What can't be understood of one
  // is as strict as it can be.
  static std::optional<AgentProfile> FromValue(const base::DictValue& value);
  base::DictValue ToValue() const;

  friend bool operator==(const AgentProfile&, const AgentProfile&) = default;

  // Never changes, unlike the name.
  std::string id;
  std::string name;
  // By their ids. The ones that aren't here have no access.
  std::map<std::string, SpacePermissions> spaces;
  // SpacePermissions::asks_for_others of the ones that aren't here yet.
  bool asks_by_default = true;
  FileAccess uploads = FileAccess::kAsk;
  // Files and folders, only for FileAccess::kListed.
  std::vector<base::FilePath> files;
  // These are blocked if it doesn't ask.
  bool asks_to_download = true;
  bool asks_to_send_forms = true;
  // Whether the person can give it their tabs.
  bool takes_tabs = false;
  int max_pages = 6;
  // What runs it when Munkin does it. If it isn't here, it's the same as in the
  // column of the AI. The programs that connect on their own choose theirs.
  std::optional<AgentChoice> ai;
};

// Returns whether an agent with `permissions` in a space can be in the page at
// `url`. `blocked_everywhere` are the sites where no agent goes.
SiteDecision DecideSite(const GURL& url,
                        const SpacePermissions& permissions,
                        const std::vector<std::string>& blocked_everywhere);

// Returns what an agent can do with a page at `url` in `space`, or no value if
// it can't even know that the tab is there. An empty space is for the tabs that
// are pinned in all of them, which take the strictest answer of the ones with
// access.
std::optional<SiteDecision> DecideTab(
    const GURL& url,
    const std::string& space,
    const AgentProfile& permissions,
    const std::vector<std::string>& blocked_everywhere);

// Whether `inner` is `outer` or something inside it.
bool IsPathInside(const base::FilePath& outer, const base::FilePath& inner);

// Whether files in `path` can be sent without asking. It can't have the files
// of the programs of the person, nor all the ones that they have.
bool CanListPath(const base::FilePath& path);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_PROFILE_H_
