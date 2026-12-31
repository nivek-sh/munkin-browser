// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/munkin_mcp/browser_connection.h"

#include <windows.h>

#include <optional>
#include <string>
#include <string_view>

#include "base/base_paths.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/path_service.h"
#include "base/process/process.h"
#include "components/named_mojo_ipc_server/named_mojo_ipc_server_client_util.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "mojo/public/cpp/platform/platform_channel_endpoint.h"
#include "mojo/public/cpp/system/invitation.h"

namespace munkin {

namespace {

constexpr char kNotConnected[] =
    "not_connected: Munkin isn't open, or its agents are off. Ask the person "
    "to open it, or to turn them on in its settings, and try again.";
constexpr char kDisconnected[] =
    "not_connected: Munkin has closed, or it has stopped the connection.";

std::string GetMessage(mojom::ConnectError error) {
  switch (error) {
    case mojom::ConnectError::kOff:
      return kNotConnected;
    case mojom::ConnectError::kNotAuthorized:
      return "not_authorized: The person has removed this program from the "
             "settings of Munkin, or its key is wrong. They can connect it "
             "again there.";
    case mojom::ConnectError::kProfileNotAllowed:
      return "not_authorized: This program can't use the agent profile that "
             "its --profile argument asks for. The person decides it in the "
             "settings of Munkin.";
    case mojom::ConnectError::kTooManyAgents:
      return "too_many_agents: Munkin already has as many agents as it can. "
             "Another one has to finish first.";
    case mojom::ConnectError::kOtherVersion:
      return "not_connected: Munkin has been updated. The person has to open "
             "this program again.";
  }
}

mojom::ProgramAnswer ToMojom(PersonAnswer answer) {
  switch (answer) {
    case PersonAnswer::kNone:
      return mojom::ProgramAnswer::kNone;
    case PersonAnswer::kNo:
      return mojom::ProgramAnswer::kNo;
    case PersonAnswer::kOnce:
      return mojom::ProgramAnswer::kOnce;
    case PersonAnswer::kWhileConnected:
      return mojom::ProgramAnswer::kWhileConnected;
  }
}

// Returns whether the browser of the folder of this program is at the other
// end, so that nothing else gets the key.
bool IsBrowser(const mojo::PlatformChannelEndpoint& endpoint) {
  DWORD pid = 0;
  if (!::GetNamedPipeServerProcessId(
          endpoint.platform_handle().GetHandle().get(), &pid)) {
    return false;
  }
  const base::Process process =
      base::Process::OpenWithAccess(pid, PROCESS_QUERY_LIMITED_INFORMATION);
  wchar_t path[MAX_PATH * 4];
  DWORD size = std::size(path);
  base::FilePath folder;
  return process.IsValid() &&
         ::QueryFullProcessImageName(process.Handle(), 0, path, &size) &&
         base::PathService::Get(base::DIR_EXE, &folder) &&
         base::FilePath::CompareEqualIgnoreCase(
             base::FilePath(std::wstring_view(path, size)).DirName().value(),
             folder.value());
}

}  // namespace

BrowserConnection::BrowserConnection(AgentKey key,
                                     std::string profile,
                                     std::optional<AgentMode> mode,
                                     std::string version)
    : key_(std::move(key)),
      profile_(std::move(profile)),
      mode_(mode),
      version_(std::move(version)) {}

BrowserConnection::~BrowserConnection() = default;

void BrowserConnection::SetAsker(AskPersonCallback ask,
                                 base::RepeatingClosure forget) {
  ask_ = std::move(ask);
  forget_ = std::move(forget);
}

void BrowserConnection::CallTool(const std::string& tool,
                                 base::DictValue arguments,
                                 const McpClient& client,
                                 McpServer::OutputCallback callback) {
  Call call{tool, std::move(arguments), mode_ ? mode_ : client.mode,
            std::move(callback)};
  if (host_) {
    Prepare(std::move(call));
    return;
  }
  waiting_.push_back(std::move(call));
  if (!door_) {
    Connect(client);
  }
}

void BrowserConnection::Ask(mojom::ProgramQuestionPtr question,
                            AskCallback callback) {
  ask_.Run({.message = std::move(question->message),
            .answers_title = std::move(question->answers_title),
            .once = std::move(question->once),
            .while_connected =
                std::move(question->while_connected).value_or(std::string())},
           mojo::WrapCallbackWithDefaultInvokeIfNotRun(
               base::BindOnce(&ToMojom).Then(std::move(callback)),
               PersonAnswer::kNone));
}

void BrowserConnection::Forget() {
  forget_.Run();
}

void BrowserConnection::Connect(const McpClient& client) {
  mojo::PlatformChannelEndpoint endpoint =
      named_mojo_ipc_server::ConnectToServer(GetAgentPipeName(key_.channel));
  if (!endpoint.is_valid() || !IsBrowser(endpoint)) {
    Fail(kNotConnected);
    return;
  }
  mojo::IncomingInvitation invitation =
      mojo::IncomingInvitation::Accept(std::move(endpoint));
  if (!invitation.is_valid()) {
    Fail(kNotConnected);
    return;
  }
  door_.Bind(mojo::PendingRemote<mojom::AgentDoor>(
      invitation.ExtractMessagePipe(kAgentDoorPipe), /*version=*/0));
  door_.set_disconnect_handler(base::BindOnce(&BrowserConnection::Fail,
                                              base::Unretained(this),
                                              std::string(kNotConnected)));
  receiver_.reset();
  door_->Connect(
      version_, key_.secret, profile_, client.name,
      client.can_ask ? receiver_.BindNewPipeAndPassRemote()
                     : mojo::PendingRemote<mojom::AgentProgram>(),
      base::BindOnce(&BrowserConnection::OnConnected, base::Unretained(this)));
}

void BrowserConnection::OnConnected(
    base::expected<mojo::PendingRemote<mojom::AgentHost>, mojom::ConnectError>
        result) {
  if (!result.has_value()) {
    Fail(GetMessage(result.error()));
    return;
  }
  door_.reset();
  host_.Bind(std::move(result.value()));
  // What it asked goes with it.
  host_.set_disconnect_handler(base::BindOnce(
      [](BrowserConnection* connection) {
        connection->host_.reset();
        connection->receiver_.reset();
        connection->forget_.Run();
      },
      base::Unretained(this)));
  for (Call& call : std::exchange(waiting_, {})) {
    Prepare(std::move(call));
  }
}

void BrowserConnection::Prepare(Call call) {
  if (call.mode || !t3code_) {
    Send(std::move(call));
    return;
  }
  // It takes time, so only if it matters.
  auto [on_answer, on_dropped] = base::SplitOnceCallback(base::BindOnce(
      [](BrowserConnection* connection, Call call, bool follows) {
        if (!follows) {
          connection->Send(std::move(call));
          return;
        }
        connection->t3code_->Get(base::BindOnce(
            [](BrowserConnection* connection, Call call,
               std::optional<AgentMode> mode) {
              call.mode = mode;
              connection->Send(std::move(call));
            },
            base::Unretained(connection), std::move(call)));
      },
      base::Unretained(this), std::move(call)));
  host_->FollowsProgram(mojo::WrapCallbackWithDropHandler(
      std::move(on_answer), base::BindOnce(std::move(on_dropped), false)));
}

void BrowserConnection::Send(Call call) {
  if (!host_) {
    // It has gone while the call waited for the mode.
    std::move(call.callback).Run(ToolOutput(true, {kDisconnected}));
    return;
  }
  auto [on_result, on_dropped] =
      base::SplitOnceCallback(std::move(call.callback));
  host_->CallTool(
      call.tool, std::move(call.arguments),
      call.mode.transform(
          [](AgentMode mode) { return std::string(GetAgentModeName(mode)); }),
      mojo::WrapCallbackWithDropHandler(
          base::BindOnce(
              [](McpServer::OutputCallback callback,
                 mojom::ToolResultPtr result) {
                std::move(callback).Run(ToolOutput(result->is_error,
                                                   std::move(result->texts),
                                                   std::move(result->picture)));
              },
              std::move(on_result)),
          base::BindOnce(
              [](McpServer::OutputCallback callback) {
                std::move(callback).Run(ToolOutput(true, {kDisconnected}));
              },
              std::move(on_dropped))));
}

void BrowserConnection::Fail(const std::string& error) {
  door_.reset();
  for (Call& call : std::exchange(waiting_, {})) {
    std::move(call.callback).Run(ToolOutput(true, {error}));
  }
}

}  // namespace munkin
