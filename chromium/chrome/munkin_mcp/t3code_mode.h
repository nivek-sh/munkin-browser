// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_MUNKIN_MCP_T3CODE_MODE_H_
#define CHROME_MUNKIN_MCP_T3CODE_MODE_H_

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "chrome/common/munkin/agent_mode.h"

namespace munkin {

// The mode that the person has chosen in T3 Code for the conversation where
// the program runs. Most programs don't say theirs, but T3 Code gives all of
// them the id of the conversation, and it has a command that tells about it.
class T3CodeMode {
 public:
  // It's nothing if T3 Code doesn't say it.
  using ModeCallback = base::OnceCallback<void(std::optional<AgentMode>)>;
  using Reader = base::RepeatingCallback<void(ModeCallback)>;

  // Returns null if the program isn't inside T3 Code.
  static std::unique_ptr<T3CodeMode> Create();

  explicit T3CodeMode(Reader read);
  T3CodeMode(const T3CodeMode&) = delete;
  T3CodeMode& operator=(const T3CodeMode&) = delete;
  ~T3CodeMode();

  // The command takes more than a second, so it answers with what it knows if
  // it's from a moment ago. The callbacks run in the order of the calls.
  void Get(ModeCallback callback);

 private:
  void OnRead(std::optional<AgentMode> mode);

  const Reader read_;
  std::optional<AgentMode> mode_;
  // When it was read. Null before the first time.
  base::TimeTicks time_;
  bool is_reading_ = false;
  std::vector<ModeCallback> waiting_;
  base::WeakPtrFactory<T3CodeMode> weak_factory_{this};
};

// The parts of it, for the tests.

// Returns the command that tells about a conversation, or nothing if what T3
// Code has given isn't what it should be. `cli` is the path of its command.
std::wstring GetT3CodeCommandLine(const base::FilePath& cli,
                                  std::string_view thread);
// Reads what it writes.
std::optional<AgentMode> ParseT3CodeThread(std::string_view json);

}  // namespace munkin

#endif  // CHROME_MUNKIN_MCP_T3CODE_MODE_H_
