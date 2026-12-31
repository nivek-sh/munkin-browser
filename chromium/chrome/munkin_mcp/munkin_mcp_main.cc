// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include <windows.h>

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "base/at_exit.h"
#include "base/command_line.h"
#include "base/containers/span.h"
#include "base/files/file.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/logging/logging_settings.h"
#include "base/message_loop/message_pump_type.h"
#include "base/process/process.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_executor.h"
#include "base/task/single_thread_task_runner.h"
#include "base/threading/thread.h"
#include "base/time/time.h"
#include "chrome/common/munkin/agent_key.h"
#include "chrome/common/munkin/agent_mode.h"
#include "chrome/munkin_mcp/browser_connection.h"
#include "chrome/munkin_mcp/mcp_server.h"
#include "components/version_info/version_info.h"
#include "mojo/core/embedder/embedder.h"
#include "mojo/core/embedder/scoped_ipc_support.h"

namespace {

constexpr char kKeySwitch[] = "key";
constexpr char kProfileSwitch[] = "profile";
// The one that the person uses the program in, if it doesn't say it.
constexpr char kModeSwitch[] = "mode";

// How long the answers that are on their way have once there's no more to read.
constexpr base::TimeDelta kTimeToFinish = base::Seconds(10);
constexpr base::TimeDelta kTimeBetweenChecks = base::Milliseconds(20);

base::File GetStandardFile(DWORD which) {
  HANDLE copy = nullptr;
  ::DuplicateHandle(::GetCurrentProcess(), ::GetStdHandle(which),
                    ::GetCurrentProcess(), &copy, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
  return base::File(copy);
}

// Reads until the program closes the other end.
void ReadInput(base::File input,
               scoped_refptr<base::SingleThreadTaskRunner> runner,
               base::RepeatingCallback<void(std::string)> on_line,
               base::RepeatingClosure on_too_long,
               base::OnceClosure on_end) {
  munkin::LineReader reader(
      base::BindRepeating(
          [](scoped_refptr<base::SingleThreadTaskRunner> runner,
             base::RepeatingCallback<void(std::string)> on_line,
             std::string line) {
            runner->PostTask(FROM_HERE,
                             base::BindOnce(on_line, std::move(line)));
          },
          runner, std::move(on_line)),
      base::BindRepeating(
          [](scoped_refptr<base::SingleThreadTaskRunner> runner,
             base::RepeatingClosure on_too_long) {
            runner->PostTask(FROM_HERE, on_too_long);
          },
          runner, std::move(on_too_long)));
  std::array<uint8_t, 64 * 1024> buffer;
  while (input.IsValid()) {
    const std::optional<size_t> size = input.ReadAtCurrentPos(buffer);
    if (!size || *size == 0) {
      break;
    }
    reader.Add(base::as_string_view(base::span(buffer).first(*size)));
  }
  runner->PostTask(FROM_HERE, std::move(on_end));
}

void QuitWhenIdle(const munkin::McpServer* server,
                  base::TimeTicks deadline,
                  base::RepeatingClosure quit) {
  if (!server->is_busy() || base::TimeTicks::Now() >= deadline) {
    quit.Run();
    return;
  }
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&QuitWhenIdle, base::Unretained(server), deadline, quit),
      kTimeBetweenChecks);
}

}  // namespace

// The bridge between an AI program and the browser. The program opens it, with
// its key, and talks to it through the standard input and output.
int main() {
  base::AtExitManager at_exit;
  base::CommandLine::Init(0, nullptr);
  // The standard output is only for the program.
  logging::LoggingSettings logging;
  logging.logging_dest = logging::LOG_TO_STDERR;
  logging::InitLogging(logging);

  const base::CommandLine& command_line =
      *base::CommandLine::ForCurrentProcess();
  const std::optional<munkin::AgentKey> key =
      munkin::AgentKey::Parse(command_line.GetSwitchValueASCII(kKeySwitch));
  if (!key) {
    LOG(ERROR) << "This lets an AI program use Munkin. Connect the program in "
                  "the settings of Munkin, in the section for agents.";
    return 1;
  }

  mojo::core::Init();
  base::Thread ipc_thread("IPC");
  ipc_thread.StartWithOptions(
      base::Thread::Options(base::MessagePumpType::IO, 0));
  mojo::core::ScopedIPCSupport ipc_support(
      ipc_thread.task_runner(),
      mojo::core::ScopedIPCSupport::ShutdownPolicy::FAST);
  base::SingleThreadTaskExecutor executor;

  const std::string version(version_info::GetVersionNumber());
  munkin::BrowserConnection connection(
      *key, base::WideToUTF8(command_line.GetSwitchValueNative(kProfileSwitch)),
      munkin::FindAgentMode(command_line.GetSwitchValueASCII(kModeSwitch)),
      version);

  base::RunLoop run_loop;
  base::File output = GetStandardFile(STD_OUTPUT_HANDLE);
  munkin::McpServer server(
      version,
      base::BindRepeating(&munkin::BrowserConnection::CallTool,
                          base::Unretained(&connection)),
      base::BindRepeating(
          [](base::File* output, base::RepeatingClosure quit,
             const std::string& line) {
            if (!output->WriteAtCurrentPosAndCheck(
                    base::as_byte_span(base::StrCat({line, "\n"})))) {
              // There's nobody to answer to.
              quit.Run();
            }
          },
          base::Unretained(&output), run_loop.QuitClosure()));
  connection.SetAsker(
      base::BindRepeating(&munkin::McpServer::Ask, base::Unretained(&server)),
      base::BindRepeating(&munkin::McpServer::Forget,
                          base::Unretained(&server)));

  // It can be waiting for something to read forever, so the process ends
  // without waiting for it.
  base::Thread input_thread("Input");
  input_thread.Start();
  input_thread.task_runner()->PostTask(
      FROM_HERE,
      base::BindOnce(
          &ReadInput, GetStandardFile(STD_INPUT_HANDLE), executor.task_runner(),
          base::BindRepeating([](munkin::McpServer* server,
                                 std::string line) { server->Read(line); },
                              base::Unretained(&server)),
          base::BindRepeating(&munkin::McpServer::RejectLine,
                              base::Unretained(&server)),
          base::BindOnce(
              [](const munkin::McpServer* server, base::RepeatingClosure quit) {
                QuitWhenIdle(server, base::TimeTicks::Now() + kTimeToFinish,
                             std::move(quit));
              },
              base::Unretained(&server), run_loop.QuitClosure())));
  run_loop.Run();
  base::Process::TerminateCurrentProcessImmediately(0);
}
