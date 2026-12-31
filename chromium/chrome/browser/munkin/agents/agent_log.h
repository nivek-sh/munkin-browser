// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/scoped_refptr.h"
#include "base/time/time.h"

namespace base {
class SequencedTaskRunner;
}  // namespace base

namespace munkin {

// Something that an agent has done, or has tried to do, or that it has asked
// the person. It never has the text of a page.
struct AgentLogEntry {
  AgentLogEntry();
  AgentLogEntry(const AgentLogEntry&);
  AgentLogEntry(AgentLogEntry&&);
  AgentLogEntry& operator=(const AgentLogEntry&);
  AgentLogEntry& operator=(AgentLogEntry&&);
  ~AgentLogEntry();

  base::Time time;
  // Tells apart the ones that work at the same time. Nothing else has it.
  std::string agent;
  // The names, because it can be read after they are gone.
  std::string program;
  std::string profile;
  // The tool, or kAsked and what it has asked for.
  std::string tool;
  // Empty if it has nothing to do with one.
  std::string space;
  std::string site;
  // What the page calls the element that it's on, or empty if there's none.
  std::string element;
  // The name of a file or of a key, if there's one, or what the person has
  // answered.
  std::string detail;
  // How many characters it has read or typed. It never says which ones.
  std::optional<int> characters;
  // Empty if it went well, or a code like "site_not_allowed".
  std::string error;
};

// What goes before AgentLogEntry::tool when it's a question.
inline constexpr std::string_view kAsked = "ask_";
// AgentLogEntry::tool of a tab that the person has given to the agent, and
// AgentLogEntry::detail of a page that has gone back to its tab.
inline constexpr std::string_view kGivenTab = "tab_given";
inline constexpr std::string_view kBackInTab = "tab";
// AgentLogEntry::detail of the questions that the person hasn't been asked. It
// was the mode of the agent, its full access, or the AI that looks at them.
inline constexpr std::string_view kModeReply = "mode";
inline constexpr std::string_view kFullAccessReply = "full_access";
inline constexpr std::string_view kReviewReply = "review";

// What an agent has done without resting for long.
struct AgentRun {
  AgentRun();
  AgentRun(AgentRun&&);
  AgentRun& operator=(AgentRun&&);
  ~AgentRun();

  // There's one at least, the oldest first.
  std::vector<AgentLogEntry> entries;
};

// Returns what each agent has done in `entries`, the last one first.
std::vector<AgentRun> GetAgentRuns(std::vector<AgentLogEntry> entries);

// Keeps what agents do, in a file for each day.
class AgentLog {
 public:
  // Nothing is kept if `days_to_keep` is 0.
  AgentLog(const base::FilePath& directory, int days_to_keep);
  AgentLog(const AgentLog&) = delete;
  AgentLog& operator=(const AgentLog&) = delete;
  ~AgentLog();

  void Add(AgentLogEntry entry);
  // Runs `callback` with each one, also if nothing is kept.
  using AddedCallbackList =
      base::RepeatingCallbackList<void(const AgentLogEntry&)>;
  base::CallbackListSubscription RegisterAdded(
      AddedCallbackList::CallbackType callback) {
    return added_callbacks_.Add(std::move(callback));
  }

  // What is too old goes away when a day starts.
  void SetDaysToKeep(int days) { days_to_keep_ = days; }
  bool KeepsAnything() const { return days_to_keep_ > 0; }

  void Read(base::OnceCallback<void(std::vector<AgentRun>)> callback);
  // Deletes what the program called `program` has done, or all of them if it's
  // empty.
  void Delete(const std::string& program, base::OnceClosure callback);
  // Deletes what all of them have done from `begin` until before `end`.
  void DeleteBetween(base::Time begin,
                     base::Time end,
                     base::OnceClosure callback);

 private:
  const base::FilePath directory_;
  int days_to_keep_;
  AddedCallbackList added_callbacks_;
  const scoped_refptr<base::SequencedTaskRunner> runner_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_LOG_H_
