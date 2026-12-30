// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_PROGRAM_SETUP_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_PROGRAM_SETUP_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

namespace munkin {

// Where the bridge is. It's next to the browser, so an update doesn't move it.
base::FilePath GetBridgePath();

// Returns the arguments for `program` to add the bridge to its settings, with
// `key`, or to take it out. There are none if it can't do it on its own.
std::vector<std::string> GetArgumentsToAdd(AgentProgram program,
                                           const base::FilePath& bridge,
                                           const std::string& key);
std::vector<std::string> GetArgumentsToRemove(AgentProgram program);

// Returns how to open the bridge, for the programs that aren't known: in a
// command line, and as the JSON that many of them have in their settings.
std::string GetBridgeCommand(const base::FilePath& bridge,
                             const std::string& key);
std::string GetBridgeJson(const base::FilePath& bridge, const std::string& key);

// Adds the bridge to the settings of `program`, which is at `path`, instead of
// the one that it had. Runs `callback` with whether it could.
void AddBridge(AgentProgram program,
               const base::FilePath& path,
               const std::string& key,
               base::OnceCallback<void(bool)> callback);
void RemoveBridge(AgentProgram program, const base::FilePath& path);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_PROGRAM_SETUP_H_
