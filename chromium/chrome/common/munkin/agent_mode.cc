// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/common/munkin/agent_mode.h"

namespace munkin {

std::string_view GetAgentModeName(AgentMode mode) {
  switch (mode) {
    case AgentMode::kSupervised:
      return "supervised";
    case AgentMode::kBrowse:
      return "browse";
    case AgentMode::kAuto:
      return "auto";
    case AgentMode::kFull:
      return "full-access";
  }
}

std::optional<AgentMode> FindAgentMode(std::string_view name) {
  for (const AgentMode mode : {AgentMode::kSupervised, AgentMode::kBrowse,
                               AgentMode::kAuto, AgentMode::kFull}) {
    if (name == GetAgentModeName(mode)) {
      return mode;
    }
  }
  return std::nullopt;
}

}  // namespace munkin
