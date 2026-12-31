// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_
#define CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/functional/callback.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "chrome/common/munkin/agent_key.h"
#include "chrome/common/munkin/agent_mode.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "chrome/munkin_mcp/mcp_server.h"
#include "chrome/munkin_mcp/t3code_mode.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace munkin {

// Calls the tools of the browser. It connects with the first call, and again
// with the next one if the browser has closed or if it wasn't open.
class BrowserConnection : public mojom::AgentProgram {
 public:
  using AskPersonCallback =
      base::RepeatingCallback<void(PersonQuestion, McpServer::AnswerCallback)>;

  // `profile` is the name of an agent profile, or empty for the usual one.
  // `mode` is the one that the person wants, or nothing if it's the one that
  // the program says. `version` is the one of the bridge.
  BrowserConnection(AgentKey key,
                    std::string profile,
                    std::optional<AgentMode> mode,
                    std::string version);
  BrowserConnection(const BrowserConnection&) = delete;
  BrowserConnection& operator=(const BrowserConnection&) = delete;
  ~BrowserConnection() override;

  // Has to be called before any tool. `ask` asks the person inside the program,
  // and `forget` takes the question away.
  void SetAsker(AskPersonCallback ask, base::RepeatingClosure forget);

  void CallTool(const std::string& tool,
                base::DictValue arguments,
                const McpClient& client,
                McpServer::OutputCallback callback);

  // mojom::AgentProgram:
  void Ask(mojom::ProgramQuestionPtr question, AskCallback callback) override;
  void Forget() override;

 private:
  struct Call {
    std::string tool;
    base::DictValue arguments;
    std::optional<AgentMode> mode;
    McpServer::OutputCallback callback;
  };

  void Connect(const McpClient& client);
  void OnConnected(base::expected<mojo::PendingRemote<mojom::AgentHost>,
                                  mojom::ConnectError> result);
  // Finds out the mode, if the program hasn't said it.
  void Prepare(Call call);
  void Send(Call call);
  // Answers the calls that are waiting for the connection.
  void Fail(const std::string& error);

  const AgentKey key_;
  const std::string profile_;
  const std::optional<AgentMode> mode_;
  const std::string version_;
  // Null if the program isn't inside T3 Code.
  const std::unique_ptr<T3CodeMode> t3code_ = T3CodeMode::Create();
  mojo::Remote<mojom::AgentDoor> door_;
  mojo::Remote<mojom::AgentHost> host_;
  std::vector<Call> waiting_;
  AskPersonCallback ask_;
  base::RepeatingClosure forget_;
  mojo::Receiver<mojom::AgentProgram> receiver_{this};
};

}  // namespace munkin

#endif  // CHROME_MUNKIN_MCP_BROWSER_CONNECTION_H_
