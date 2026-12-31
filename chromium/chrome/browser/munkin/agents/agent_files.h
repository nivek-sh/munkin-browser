// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_FILES_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_FILES_H_

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/time/time.h"

namespace munkin {

// The files that agents can send. All of these look at the disk, so they can't
// run in the main thread.

struct AgentFile {
  // Where it really is, without links.
  base::FilePath path;
  // Its name, from the folder that the person has chosen, which goes first.
  base::FilePath name;
  int64_t size = 0;
  base::Time modified;
};

// Returns the files in `allowed`, which are files and folders that the person
// has chosen, or only the ones inside of `folder`, which starts like
// AgentFile::name. A link inside of a folder doesn't lead out of it.
std::vector<AgentFile> ListAgentFiles(
    const std::vector<base::FilePath>& allowed,
    const base::FilePath& folder);

// Returns the file at `path`, or no value if there's none. It never looks in
// other computers: only by looking, they would know who the person is.
std::optional<AgentFile> FindAgentFile(const base::FilePath& path);

// Whether `file`, from FindAgentFile(), is one of `allowed` or is inside.
bool IsFileAllowed(const AgentFile& file,
                   const std::vector<base::FilePath>& allowed);

// Whether `path`, from FindAgentFile(), is where the computer and the programs
// keep what's theirs, like keys and sessions. An agent only gets those if the
// person chooses them.
bool IsPrivateFile(const base::FilePath& path);

// Returns the path that an agent has written, or an empty one if it can't be of
// a file in this computer.
base::FilePath ParseAgentPath(std::string_view text);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_FILES_H_
