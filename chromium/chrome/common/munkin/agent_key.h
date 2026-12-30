// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_COMMON_MUNKIN_AGENT_KEY_H_
#define CHROME_COMMON_MUNKIN_AGENT_KEY_H_

#include <optional>
#include <string>
#include <string_view>

#include "components/named_mojo_ipc_server/endpoint_options.h"
#include "mojo/public/cpp/platform/named_platform_channel.h"

namespace munkin {

// What lets a program use the browser. It's a single argument in the settings
// of the program, that says both where to call and who is calling.
struct AgentKey {
  // Returns no value if `text` isn't a key.
  static std::optional<AgentKey> Parse(std::string_view text);
  std::string ToString() const;

  // Returns a new secret for `channel`.
  static AgentKey Create(std::string_view channel);
  static std::string CreateChannel();

  friend bool operator==(const AgentKey&, const AgentKey&) = default;

  // Which profile of the browser. It isn't secret.
  std::string channel;
  std::string secret;
};

bool IsAgentChannel(std::string_view channel);

// The pipe of a profile of the browser, where it listens to programs.
mojo::NamedPlatformChannel::ServerName GetAgentPipeName(
    std::string_view channel);

// Which one of the message pipes of the invitation is the AgentDoor.
inline constexpr char kAgentDoorPipe[] = "munkin.agents";

}  // namespace munkin

#endif  // CHROME_COMMON_MUNKIN_AGENT_KEY_H_
