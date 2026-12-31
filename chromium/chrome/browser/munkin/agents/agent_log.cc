// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_log.h"

#include <utility>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/values.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kPattern[] = FILE_PATH_LITERAL("*.jsonl");
// The one of 2026-12-30.
constexpr size_t kDateSize = 10;

void DeleteOldFiles(const base::FilePath& directory) {
  const base::Time limit = base::Time::Now() - AgentLog::kTimeToKeep;
  base::FileEnumerator files(directory, /*recursive=*/false,
                             base::FileEnumerator::FILES, kPattern);
  for (base::FilePath file = files.Next(); !file.empty(); file = files.Next()) {
    if (files.GetInfo().GetLastModifiedTime() < limit) {
      base::DeleteFile(file);
    }
  }
}

void Write(const base::FilePath& directory, const AgentLogEntry& entry) {
  base::DictValue values =
      base::DictValue()
          .Set("time", base::TimeFormatAsIso8601(entry.time))
          .Set("program", entry.program)
          .Set("profile", entry.profile)
          .Set("tool", entry.tool)
          .Set("space", entry.space)
          .Set("site", entry.site)
          .Set("element", entry.element)
          .Set("detail", entry.detail)
          .Set("error", entry.error);
  if (entry.characters) {
    values.Set("characters", *entry.characters);
  }
  const std::string line = base::WriteJson(values).value_or(std::string());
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
  }
}

}  // namespace

AgentLogEntry::AgentLogEntry() = default;
AgentLogEntry::AgentLogEntry(const AgentLogEntry&) = default;
AgentLogEntry::AgentLogEntry(AgentLogEntry&&) = default;
AgentLogEntry& AgentLogEntry::operator=(const AgentLogEntry&) = default;
AgentLogEntry& AgentLogEntry::operator=(AgentLogEntry&&) = default;
AgentLogEntry::~AgentLogEntry() = default;

AgentLog::AgentLog(const base::FilePath& directory)
    : directory_(directory),
      runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::BEST_EFFORT,
           base::TaskShutdownBehavior::BLOCK_SHUTDOWN})) {
  runner_->PostTask(FROM_HERE, base::BindOnce(&DeleteOldFiles, directory_));
}

AgentLog::~AgentLog() = default;

void AgentLog::Add(AgentLogEntry entry) {
  runner_->PostTask(FROM_HERE,
                    base::BindOnce(&Write, directory_, std::move(entry)));
}

}  // namespace munkin
