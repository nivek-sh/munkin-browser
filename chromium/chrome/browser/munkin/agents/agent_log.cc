// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_log.h"

#include <algorithm>
#include <string_view>
#include <utility>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/functional/function_ref.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/values.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kPattern[] = FILE_PATH_LITERAL("*.jsonl");
// The one of 2026-12-30.
constexpr size_t kDateSize = 10;

// An agent that hasn't done anything in this time is at something else.
constexpr base::TimeDelta kTimeToRest = base::Minutes(15);

// Returns the files, the oldest first.
std::vector<base::FilePath> GetFiles(const base::FilePath& directory) {
  std::vector<base::FilePath> files;
  base::FileEnumerator(directory, /*recursive=*/false,
                       base::FileEnumerator::FILES, kPattern)
      .ForEach([&](const base::FilePath& file) { files.push_back(file); });
  // Their names are dates.
  std::ranges::sort(files);
  return files;
}

void DeleteOldFiles(const base::FilePath& directory, int days_to_keep) {
  const base::Time limit = base::Time::Now() - base::Days(days_to_keep);
  for (const base::FilePath& file : GetFiles(directory)) {
    base::Time day;
    if (!days_to_keep ||
        (base::Time::FromUTCString(
             base::StrCat({file.BaseName().RemoveExtension().AsUTF8Unsafe(),
                           "T00:00:00Z"})
                 .c_str(),
             &day) &&
         day + base::Days(1) <= limit)) {
      base::DeleteFile(file);
    }
  }
}

base::DictValue ToValue(const AgentLogEntry& entry) {
  base::DictValue value =
      base::DictValue()
          .Set("time", base::TimeFormatAsIso8601(entry.time))
          .Set("agent", entry.agent)
          .Set("program", entry.program)
          .Set("profile", entry.profile)
          .Set("tool", entry.tool)
          .Set("space", entry.space)
          .Set("site", entry.site)
          .Set("element", entry.element)
          .Set("detail", entry.detail)
          .Set("error", entry.error);
  if (entry.characters) {
    value.Set("characters", *entry.characters);
  }
  return value;
}

std::optional<AgentLogEntry> FromLine(std::string_view line) {
  const std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(line, base::JSON_PARSE_RFC);
  AgentLogEntry entry;
  const std::string* const time = value ? value->FindString("time") : nullptr;
  if (!time || !base::Time::FromUTCString(time->c_str(), &entry.time)) {
    return std::nullopt;
  }
  const auto read = [&](std::string_view name) {
    const std::string* const text = value->FindString(name);
    return text ? *text : std::string();
  };
  entry.agent = read("agent");
  entry.program = read("program");
  entry.profile = read("profile");
  entry.tool = read("tool");
  entry.space = read("space");
  entry.site = read("site");
  entry.element = read("element");
  entry.detail = read("detail");
  entry.error = read("error");
  entry.characters = value->FindInt("characters");
  return entry;
}

void Write(const base::FilePath& directory,
           int days_to_keep,
           const AgentLogEntry& entry) {
  const std::string line =
      base::WriteJson(ToValue(entry)).value_or(std::string());
  const base::FilePath file = directory.AppendASCII(base::StrCat(
      {base::TimeFormatAsIso8601(entry.time).substr(0, kDateSize), ".jsonl"}));
  if (line.empty() || !base::CreateDirectory(directory)) {
    return;
  }
  base::File output(file,
                    base::File::FLAG_OPEN_ALWAYS | base::File::FLAG_APPEND);
  if (output.IsValid()) {
    output.WriteAtCurrentPosAndCheck(
        base::as_byte_span(base::StrCat({line, "\n"})));
    if (output.created()) {
      DeleteOldFiles(directory, days_to_keep);
    }
  }
}

std::vector<AgentRun> ReadRuns(const base::FilePath& directory) {
  std::vector<AgentLogEntry> entries;
  for (const base::FilePath& file : GetFiles(directory)) {
    std::string text;
    base::ReadFileToString(file, &text);
    for (const std::string_view line : base::SplitStringPiece(
             text, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      if (std::optional<AgentLogEntry> entry = FromLine(line)) {
        entries.push_back(*std::move(entry));
      }
    }
  }
  return GetAgentRuns(std::move(entries));
}

// Deletes the ones that `is_to_delete` says, and what can't be understood.
void DeleteEntries(const base::FilePath& directory,
                   base::FunctionRef<bool(const AgentLogEntry&)> is_to_delete) {
  for (const base::FilePath& file : GetFiles(directory)) {
    std::string text;
    if (!base::ReadFileToString(file, &text)) {
      base::DeleteFile(file);
      continue;
    }
    std::string left;
    for (const std::string_view line : base::SplitStringPiece(
             text, "\n", base::KEEP_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
      const std::optional<AgentLogEntry> entry = FromLine(line);
      if (entry && !is_to_delete(*entry)) {
        base::StrAppend(&left, {line, "\n"});
      }
    }
    if (left.empty()) {
      base::DeleteFile(file);
    } else if (left.size() != text.size()) {
      base::ImportantFileWriter::WriteFileAtomically(file, left);
    }
  }
}

void DeleteProgram(const base::FilePath& directory,
                   const std::string& program) {
  DeleteEntries(directory, [&](const AgentLogEntry& entry) {
    return program.empty() || entry.program == program;
  });
}

void DeleteTime(const base::FilePath& directory,
                base::Time begin,
                base::Time end) {
  DeleteEntries(directory, [&](const AgentLogEntry& entry) {
    return entry.time >= begin && entry.time < end;
  });
}

}  // namespace

AgentLogEntry::AgentLogEntry() = default;
AgentLogEntry::AgentLogEntry(const AgentLogEntry&) = default;
AgentLogEntry::AgentLogEntry(AgentLogEntry&&) = default;
AgentLogEntry& AgentLogEntry::operator=(const AgentLogEntry&) = default;
AgentLogEntry& AgentLogEntry::operator=(AgentLogEntry&&) = default;
AgentLogEntry::~AgentLogEntry() = default;

AgentRun::AgentRun() = default;
AgentRun::AgentRun(AgentRun&&) = default;
AgentRun& AgentRun::operator=(AgentRun&&) = default;
AgentRun::~AgentRun() = default;

std::vector<AgentRun> GetAgentRuns(std::vector<AgentLogEntry> entries) {
  std::vector<AgentRun> runs;
  for (AgentLogEntry& entry : entries) {
    // The last one of the same agent, which is one of the last.
    const auto run =
        std::find_if(runs.rbegin(), runs.rend(), [&](const AgentRun& run) {
          const AgentLogEntry& last = run.entries.back();
          return last.agent == entry.agent && last.program == entry.program &&
                 last.profile == entry.profile;
        });
    if (run == runs.rend() ||
        entry.time - run->entries.back().time > kTimeToRest) {
      runs.emplace_back();
      runs.back().entries.push_back(std::move(entry));
    } else {
      run->entries.push_back(std::move(entry));
    }
  }
  std::ranges::stable_sort(
      runs, std::ranges::greater(),
      [](const AgentRun& run) { return run.entries.front().time; });
  return runs;
}

AgentLog::AgentLog(const base::FilePath& directory, int days_to_keep)
    : directory_(directory),
      days_to_keep_(days_to_keep),
      runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::BLOCK_SHUTDOWN})) {
  runner_->PostTask(FROM_HERE,
                    base::BindOnce(&DeleteOldFiles, directory_, days_to_keep));
}

AgentLog::~AgentLog() = default;

void AgentLog::Add(AgentLogEntry entry) {
  added_callbacks_.Notify(entry);
  if (days_to_keep_) {
    runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&Write, directory_, days_to_keep_, std::move(entry)));
  }
}

void AgentLog::Read(base::OnceCallback<void(std::vector<AgentRun>)> callback) {
  runner_->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&ReadRuns, directory_), std::move(callback));
}

void AgentLog::Delete(const std::string& program, base::OnceClosure callback) {
  runner_->PostTaskAndReply(FROM_HERE,
                            base::BindOnce(&DeleteProgram, directory_, program),
                            std::move(callback));
}

void AgentLog::DeleteBetween(base::Time begin,
                             base::Time end,
                             base::OnceClosure callback) {
  runner_->PostTaskAndReply(FROM_HERE,
                            base::BindOnce(&DeleteTime, directory_, begin, end),
                            std::move(callback));
}

}  // namespace munkin
