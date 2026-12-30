// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_
#define CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_

#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "chrome/common/munkin/agent_key.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "chrome/munkin_mcp/mcp_server.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace munkin {

// Calls the tools of the browser. It connects with the first call, and again
// with the next one if the browser has closed or if it wasn't open.
class BrowserConnection {
 public:
  // `profile` is the name of an agent profile, or empty for the usual one.
  // `version` is the one of the bridge.
  BrowserConnection(AgentKey key, std::string profile, std::string version);
  BrowserConnection(const BrowserConnection&) = delete;
  BrowserConnection& operator=(const BrowserConnection&) = delete;
  ~BrowserConnection();

  void CallTool(const std::string& tool,
                base::DictValue arguments,
                const std::string& client,
                McpServer::OutputCallback callback);

 private:
  struct Call {
    std::string tool;
    base::DictValue arguments;
    McpServer::OutputCallback callback;
  };

  void Connect(const std::string& client);
  void OnConnected(
      base::expected<mojo::PendingRemote<mojom::AgentHost>, mojom::ConnectError>
          result);
  void Send(Call call);
  // Answers the calls that are waiting for the connection.
  void Fail(const std::string& error);

  const AgentKey key_;
  const std::string profile_;
  const std::string version_;
  mojo::Remote<mojom::AgentDoor> door_;
  mojo::Remote<mojom::AgentHost> host_;
  std::vector<Call> waiting_;
};

}  // namespace munkin

#endif  // CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_
