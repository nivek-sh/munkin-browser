// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/program_setup.h"

#include <windows.h>

#include <utility>

#include "base/base_paths.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_writer.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "base/win/scoped_handle.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"

namespace munkin {

namespace {

constexpr char kServerName[] = "munkin";
constexpr base::TimeDelta kMaxTime = base::Seconds(30);

std::string GetKeyArgument(const std::string& key) {
  return base::StrCat({"--key=", key});
}

// Runs `path` until it ends, and returns whether it went well.
bool Run(const base::FilePath& path, const std::vector<std::string>& args) {
  AgentLaunch launch;
  launch.program = path;
  launch.args = args;
  // So that what it opens closes with it.
  const base::win::ScopedHandle job(::CreateJobObject(nullptr, nullptr));
  base::SetJobObjectLimitFlags(job.get(), JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE);
  base::LaunchOptions options;
  options.start_hidden = true;
  options.job_handle = job.get();
  // The settings that it has for some folders aren't the ones to change.
  base::PathService::Get(base::DIR_HOME, &options.current_directory);
  const base::Process process =
      base::LaunchProcess(GetAgentCommandLine(launch), options);
  int exit_code = -1;
  return process.IsValid() &&
         process.WaitForExitWithTimeout(kMaxTime, &exit_code) && exit_code == 0;
}

}  // namespace

base::FilePath GetBridgePath() {
  base::FilePath folder;
  base::PathService::Get(base::DIR_EXE, &folder);
  return folder.Append(FILE_PATH_LITERAL("munkin_mcp.exe"));
}

std::vector<std::string> GetArgumentsToAdd(AgentProgram program,
                                           const base::FilePath& bridge,
                                           const std::string& key) {
  std::vector<std::string> args = {"mcp", "add"};
  switch (program) {
    case AgentProgram::kClaude:
      args.insert(args.end(), {"--scope", "user"});
      break;
    case AgentProgram::kOpenCode:
      args.push_back("--global");
      break;
    case AgentProgram::kCodex:
    case AgentProgram::kAntigravity:
      break;
  }
  args.insert(args.end(),
              {kServerName, "--", bridge.AsUTF8Unsafe(), GetKeyArgument(key)});
  return args;
}

std::vector<std::string> GetArgumentsToRemove(AgentProgram program) {
  switch (program) {
    case AgentProgram::kClaude:
      return {"mcp", "remove", "--scope", "user", kServerName};
    case AgentProgram::kCodex:
    case AgentProgram::kAntigravity:
      return {"mcp", "remove", kServerName};
    case AgentProgram::kOpenCode:
      return {};
  }
}

std::string GetBridgeCommand(const base::FilePath& bridge,
                             const std::string& key) {
  return base::StrCat(
      {"\"", bridge.AsUTF8Unsafe(), "\" ", GetKeyArgument(key)});
}

std::string GetBridgeJson(const base::FilePath& bridge,
                          const std::string& key) {
  return base::WriteJsonWithOptions(
             base::DictValue().Set(
                 "mcpServers",
                 base::DictValue().Set(
                     kServerName, base::DictValue()
                                      .Set("command", bridge.AsUTF8Unsafe())
                                      .Set("args", base::ListValue().Append(
                                                       GetKeyArgument(key))))),
             base::JsonOptions::OPTIONS_PRETTY_PRINT)
      .value_or(std::string());
}

void AddBridge(AgentProgram program,
               const base::FilePath& path,
               const std::string& key,
               base::OnceCallback<void(bool)> callback) {
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE,
      {base::MayBlock(), base::WithBaseSyncPrimitives(),
       base::TaskPriority::USER_VISIBLE,
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(
          [](AgentProgram program, const base::FilePath& path,
             const std::string& key) {
            // Some of them don't replace it. It fails if there wasn't any.
            if (const auto args = GetArgumentsToRemove(program);
                !args.empty()) {
              Run(path, args);
            }
            return Run(path, GetArgumentsToAdd(program, GetBridgePath(), key));
          },
          program, path, key),
      std::move(callback));
}

void RemoveBridge(AgentProgram program, const base::FilePath& path) {
  std::vector<std::string> args = GetArgumentsToRemove(program);
  if (args.empty()) {
    return;
  }
  base::ThreadPool::PostTask(
      FROM_HERE,
      {base::MayBlock(), base::WithBaseSyncPrimitives(),
       base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
      base::BindOnce(base::IgnoreResult(&Run), path, std::move(args)));
}

}  // namespace munkin
