// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/munkin_mcp/t3code_mode.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "base/base_paths.h"
#include "base/environment.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/threading/thread.h"
#include "base/values.h"
#include "base/win/scoped_handle.h"

namespace munkin {

namespace {

constexpr char kThreadVariable[] = "T3CODE_THREAD_ID";
constexpr char kCliVariable[] = "T3CODE_CLI_PATH";

// For how long it doesn't ask again.
constexpr base::TimeDelta kFreshTime = base::Seconds(10);
// For how long what it knows is still good while it asks again.
constexpr base::TimeDelta kMaxAge = base::Seconds(30);
constexpr base::TimeDelta kTimeToRead = base::Seconds(10);

std::optional<AgentMode> RunCommand(const std::wstring& command_line) {
  // It closes what is left if it takes too long.
  const base::win::ScopedHandle job(::CreateJobObject(nullptr, nullptr));
  base::SetJobObjectLimitFlags(job.get(), JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE);
  base::LaunchOptions options;
  options.start_hidden = true;
  options.job_handle = job.get();
  std::string output;
  int exit_code = 0;
  if (!base::GetAppOutputWithExitCodeAndTimeout(
          command_line, /*include_stderr=*/false, &output, &exit_code,
          kTimeToRead, options) ||
      exit_code != 0) {
    return std::nullopt;
  }
  return ParseT3CodeThread(output);
}

}  // namespace

std::wstring GetT3CodeCommandLine(const base::FilePath& cli,
                                  std::string_view thread) {
  // They go to the command interpreter, so nothing in them can mean anything
  // to it.
  if (!cli.IsAbsolute() || cli.value().find_first_of(L"\"%\r\n") !=
                               base::FilePath::StringType::npos) {
    return std::wstring();
  }
  if (thread.empty() || thread.starts_with('-') ||
      !std::ranges::all_of(thread, [](char c) {
        return base::IsAsciiAlphaNumeric(c) || c == '-' || c == '_' ||
               c == ':' || c == '.';
      })) {
    return std::wstring();
  }
  base::FilePath system;
  base::PathService::Get(base::DIR_SYSTEM, &system);
  // It must not read what the program writes to the bridge.
  return base::StrCat({L"\"", system.Append(L"cmd.exe").value(),
                       L"\" /d /s /c \"\"", cli.value(),
                       L"\" thread show --json --messages 0 ",
                       base::ASCIIToWide(thread), L" <nul 2>nul\""});
}

std::optional<AgentMode> ParseT3CodeThread(std::string_view json) {
  const std::optional<base::DictValue> dict =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  const base::DictValue* const thread =
      dict ? dict->FindDict("thread") : nullptr;
  const std::string* const mode =
      thread ? thread->FindString("runtimeMode") : nullptr;
  if (!mode) {
    return std::nullopt;
  }
  // While it only makes a plan it shouldn't change anything, whatever the mode
  // is for later.
  const std::string* const interaction = thread->FindString("interactionMode");
  if (interaction && *interaction == "plan") {
    return AgentMode::kSupervised;
  }
  if (*mode == "full-access") {
    return AgentMode::kFull;
  }
  if (*mode == "auto") {
    return AgentMode::kAuto;
  }
  if (*mode == "auto-accept-edits") {
    return AgentMode::kBrowse;
  }
  return AgentMode::kSupervised;
}

// static
std::unique_ptr<T3CodeMode> T3CodeMode::Create() {
  const std::unique_ptr<base::Environment> environment =
      base::Environment::Create();
  const std::wstring command_line = GetT3CodeCommandLine(
      base::FilePath::FromUTF8Unsafe(
          environment->GetVar(kCliVariable).value_or(std::string())),
      environment->GetVar(kThreadVariable).value_or(std::string()));
  if (command_line.empty()) {
    return nullptr;
  }
  auto thread = std::make_unique<base::Thread>("T3 Code");
  thread->Start();
  return std::make_unique<T3CodeMode>(base::BindRepeating(
      [](const std::unique_ptr<base::Thread>& thread,
         const std::wstring& command_line, ModeCallback callback) {
        thread->task_runner()->PostTaskAndReplyWithResult(
            FROM_HERE, base::BindOnce(&RunCommand, command_line),
            std::move(callback));
      },
      std::move(thread), command_line));
}

T3CodeMode::T3CodeMode(Reader read) : read_(std::move(read)) {}

T3CodeMode::~T3CodeMode() = default;

void T3CodeMode::Get(ModeCallback callback) {
  const base::TimeDelta age =
      time_.is_null() ? base::TimeDelta::Max() : base::TimeTicks::Now() - time_;
  // Nobody goes ahead of the ones that wait.
  if (age < kMaxAge && waiting_.empty()) {
    std::move(callback).Run(mode_);
  } else {
    waiting_.push_back(std::move(callback));
  }
  if (age >= kFreshTime && !is_reading_) {
    is_reading_ = true;
    read_.Run(base::BindOnce(&T3CodeMode::OnRead, weak_factory_.GetWeakPtr()));
  }
}

void T3CodeMode::OnRead(std::optional<AgentMode> mode) {
  is_reading_ = false;
  mode_ = mode;
  time_ = base::TimeTicks::Now();
  for (ModeCallback& callback : std::exchange(waiting_, {})) {
    std::move(callback).Run(mode);
  }
}

}  // namespace munkin
