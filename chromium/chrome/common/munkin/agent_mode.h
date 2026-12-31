// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_COMMON_MUNKIN_AGENT_MODE_H_
#define CHROME_COMMON_MUNKIN_AGENT_MODE_H_

#include <optional>
#include <string_view>

namespace munkin {

// How much an agent does without asking the person. They are the ones of the
// AI programs, for what there is in a browser. None of them opens what the
// person has closed, like the sites that they block.
enum class AgentMode {
  // It asks about each new site, and about what is delicate.
  kSupervised,
  // It goes to sites, reads tabs and downloads files on its own. It asks about
  // what is delicate, like sending something or buying.
  kBrowse,
  // The same, but another AI looks at what is delicate first, and the person
  // only gets what it isn't sure about.
  kAuto,
  // It doesn't ask.
  kFull,
};

// To write it down, and for the programs. They can't change.
std::string_view GetAgentModeName(AgentMode mode);
// Returns nothing if `name` isn't one of them.
std::optional<AgentMode> FindAgentMode(std::string_view name);

}  // namespace munkin

#endif  // CHROME_COMMON_MUNKIN_AGENT_MODE_H_
