// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_process.h"

#include <windows.h>

#include <array>
#include <optional>
#include <utility>

#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/process/launch.h"
#include "base/process/process.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/single_thread_task_runner.h"
#include "base/task/single_thread_task_runner_thread_mode.h"
#include "base/task/thread_pool.h"
#include "base/threading/scoped_blocking_call.h"
#include "base/time/time.h"

namespace munkin {

namespace {

// More than what a line of any of them needs.
constexpr size_t kMaxLineSize = 16 * 1024 * 1024;
constexpr base::TimeDelta kTimeToClose = base::Seconds(3);

std::wstring Quote(const std::string& arg) {
  return arg.empty() ? L"\"\""
                     : base::CommandLine::QuoteForCommandLineToArgvW(
                           base::UTF8ToWide(arg));
}

// Creates a pipe whose end for the program is `inherited`.
bool CreatePipeFor(bool program_reads,
                   base::win::ScopedHandle* inherited,
                   base::File* ours) {
  HANDLE read = nullptr;
  HANDLE write = nullptr;
  if (!::CreatePipe(&read, &write, nullptr, 0)) {
    return false;
  }
  inherited->Set(program_reads ? read : write);
  *ours = base::File(program_reads ? write : read);
  return ::SetHandleInformation(inherited->get(), HANDLE_FLAG_INHERIT,
                                HANDLE_FLAG_INHERIT);
}

void ReadLines(base::File output,
               base::RepeatingCallback<void(const std::string&)> on_line,
               base::OnceClosure on_exit) {
  std::string pending;
  std::array<uint8_t, 16 * 1024> buffer;
  while (true) {
    const std::optional<size_t> size = output.ReadAtCurrentPos(buffer);
    if (!size || *size == 0) {
      break;
    }
    size_t start = pending.size();
    pending.append(base::as_string_view(base::span(buffer).first(*size)));
    for (size_t end = pending.find('\n', start); end != std::string::npos;
         end = pending.find('\n')) {
      on_line.Run(std::string(base::TrimWhitespaceASCII(
          std::string_view(pending).substr(0, end), base::TRIM_ALL)));
      pending.erase(0, end + 1);
    }
    if (pending.size() > kMaxLineSize) {
      break;
    }
  }
  std::move(on_exit).Run();
}

}  // namespace

std::wstring GetAgentCommandLine(const AgentLaunch& launch) {
  std::wstring line = base::StrCat({L"\"", launch.program.value(), L"\""});
  for (const std::string& arg : launch.args) {
    base::StrAppend(&line, {L" ", Quote(arg)});
  }
  if (!launch.program.MatchesExtension(L".cmd")) {
    return line;
  }
  // The arguments are either from agent_program.cc or a safe id, so none of
  // them mean anything to it.
  base::FilePath system;
  base::PathService::Get(base::DIR_SYSTEM, &system);
  return base::StrCat({L"\"", system.Append(L"cmd.exe").value(),
                       L"\" /d /s /c \"", line, L"\""});
}

// Opens the program and writes to it, where it can wait.
class AgentProcess::Input {
 public:
  Input() = default;
  ~Input() = default;

  void Open(const AgentLaunch& launch,
            HANDLE job,
            LineCallback on_line,
            base::OnceClosure on_exit) {
    base::File output;
    if (!Launch(launch, job, &output)) {
      std::move(on_exit).Run();
      return;
    }
    // It reads until the program closes, so it has a thread of its own.
    base::ThreadPool::CreateSingleThreadTaskRunner(
        {base::MayBlock(), base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN},
        base::SingleThreadTaskRunnerThreadMode::DEDICATED)
        ->PostTask(FROM_HERE,
                   base::BindOnce(&ReadLines, std::move(output),
                                  std::move(on_line), std::move(on_exit)));
  }

  void Write(const std::vector<std::string>& lines) {
    if (!input_.IsValid()) {
      return;
    }
    for (const std::string& line : lines) {
      // If it has closed, that's what `on_exit` tells.
      if (!input_.WriteAtCurrentPosAndCheck(
              base::as_byte_span(base::StrCat({line, "\n"})))) {
        input_.Close();
        return;
      }
    }
  }

  void Close() { input_.Close(); }

 private:
  bool Launch(const AgentLaunch& launch, HANDLE job, base::File* output) {
    if (launch.program.empty() || !base::CreateDirectory(launch.directory)) {
      return false;
    }
    for (const auto& [path, contents] : launch.files) {
      const base::FilePath file = launch.directory.Append(path);
      if (!base::CreateDirectory(file.DirName()) ||
          !base::WriteFile(file, contents)) {
        return false;
      }
    }

    base::win::ScopedHandle program_input;
    base::win::ScopedHandle program_output;
    if (!CreatePipeFor(/*program_reads=*/true, &program_input, &input_) ||
        !CreatePipeFor(/*program_reads=*/false, &program_output, output)) {
      return false;
    }
    SECURITY_ATTRIBUTES inherit = {.nLength = sizeof(SECURITY_ATTRIBUTES),
                                   .bInheritHandle = TRUE};
    const base::win::ScopedHandle nothing(
        ::CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      &inherit, OPEN_EXISTING, 0, nullptr));
    if (!nothing.is_valid()) {
      return false;
    }

    base::LaunchOptions options;
    options.start_hidden = true;
    options.current_directory = launch.directory;
    options.job_handle = job;
    options.stdin_handle = program_input.get();
    options.stdout_handle = program_output.get();
    options.stderr_handle = nothing.get();
    options.handles_to_inherit = {program_input.get(), program_output.get(),
                                  nothing.get()};
    const base::Process process =
        base::LaunchProcess(GetAgentCommandLine(launch), options);
    PLOG_IF(ERROR, !process.IsValid()) << "Could not open an AI program";
    return process.IsValid();
  }

  base::File input_;
};

AgentProcess::AgentProcess(AgentLaunch launch,
                           LineCallback on_line,
                           base::OnceClosure on_exit)
    : on_line_(std::move(on_line)),
      on_exit_(std::move(on_exit)),
      job_(::CreateJobObject(nullptr, nullptr)),
      input_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN})),
      input_(new Input(), base::OnTaskRunnerDeleter(input_runner_)) {
  base::SetJobObjectLimitFlags(
      job_.get(),
      JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
          (launch.leaves_children ? JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK : 0));
  // Its own copy, because this object may go first.
  HANDLE job = nullptr;
  ::DuplicateHandle(::GetCurrentProcess(), job_.get(), ::GetCurrentProcess(),
                    &job, 0, FALSE, DUPLICATE_SAME_ACCESS);
  input_runner_->PostTask(
      FROM_HERE, base::BindOnce(
                     [](Input* input, const AgentLaunch& launch,
                        base::win::ScopedHandle job, LineCallback on_line,
                        base::OnceClosure on_exit) {
                       input->Open(launch, job.get(), std::move(on_line),
                                   std::move(on_exit));
                     },
                     base::Unretained(input_.get()), std::move(launch),
                     base::win::ScopedHandle(job),
                     base::BindPostTaskToCurrentDefault(base::BindRepeating(
                         &AgentProcess::OnLine, weak_factory_.GetWeakPtr())),
                     base::BindPostTaskToCurrentDefault(base::BindOnce(
                         &AgentProcess::OnExit, weak_factory_.GetWeakPtr()))));
}

AgentProcess::~AgentProcess() {
  // It may be writing to a program that doesn't read.
  ::TerminateJobObject(job_.get(), 0);
}

void AgentProcess::Write(const std::vector<std::string>& lines) {
  if (!lines.empty()) {
    input_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&Input::Write, base::Unretained(input_.get()), lines));
  }
}

// static
void AgentProcess::CloseSoon(std::unique_ptr<AgentProcess> process) {
  process->on_line_.Reset();
  process->on_exit_.Reset();
  process->input_runner_->PostTask(
      FROM_HERE,
      base::BindOnce(&Input::Close, base::Unretained(process->input_.get())));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce([](std::unique_ptr<AgentProcess>) {}, std::move(process)),
      kTimeToClose);
}

void AgentProcess::OnLine(const std::string& line) {
  if (on_line_) {
    on_line_.Run(line);
  }
}

void AgentProcess::OnExit() {
  if (on_exit_) {
    std::move(on_exit_).Run();
  }
}

}  // namespace munkin
