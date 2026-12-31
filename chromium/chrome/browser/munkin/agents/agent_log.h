// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"

namespace base {
class SequencedTaskRunner;
}  // namespace base

namespace munkin {

// Something that an agent has done, or has tried to do. It never has the text
// of a page.
struct AgentLogEntry {
  AgentLogEntry();
  AgentLogEntry(const AgentLogEntry&);
  AgentLogEntry(AgentLogEntry&&);
  AgentLogEntry& operator=(const AgentLogEntry&);
  AgentLogEntry& operator=(AgentLogEntry&&);
  ~AgentLogEntry();

  base::Time time;
  // The names, because it can be read after they are gone.
  std::string program;
  std::string profile;
  std::string tool;
  // Empty if it has nothing to do with one.
  std::string space;
  std::string site;
  // What the page calls the element that it's on, or empty if there's none.
  std::string element;
  // The name of a file or of a key, if there's one.
  std::string detail;
  // How many characters it has read or typed. It never says which ones.
  std::optional<int> characters;
  // Empty if it went well, or a code like "site_not_allowed".
  std::string error;
};

// Keeps what agents do, in a file for each day.
class AgentLog {
 public:
  explicit AgentLog(const base::FilePath& directory);
  AgentLog(const AgentLog&) = delete;
  AgentLog& operator=(const AgentLog&) = delete;
  ~AgentLog();

  void Add(AgentLogEntry entry);

  static constexpr base::TimeDelta kTimeToKeep = base::Days(30);

 private:
  const base::FilePath directory_;
  const scoped_refptr<base::SequencedTaskRunner> runner_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_
