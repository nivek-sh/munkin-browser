// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROGRAM_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROGRAM_H_

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/values.h"

namespace munkin {

// The programs that can answer. People install them and sign in to them on
// their own, and Munkin only runs them.
enum class AgentProgram { kClaude, kCodex, kAntigravity, kOpenCode };

inline constexpr std::array kAgentPrograms = {
    AgentProgram::kClaude, AgentProgram::kCodex, AgentProgram::kAntigravity,
    AgentProgram::kOpenCode};

struct AgentChoice {
  // Returns nothing if `value` doesn't have a known program.
  static std::optional<AgentChoice> FromValue(const base::DictValue& value);
  base::DictValue ToValue() const;

  friend bool operator==(const AgentChoice&, const AgentChoice&) = default;

  AgentProgram program = AgentProgram::kClaude;
  // Empty for the ones that the program uses on its own.
  std::string model;
  std::string effort;
};

// What it takes to run a program.
struct AgentLaunch {
  AgentLaunch();
  AgentLaunch(const AgentLaunch&);
  AgentLaunch(AgentLaunch&&);
  AgentLaunch& operator=(const AgentLaunch&);
  AgentLaunch& operator=(AgentLaunch&&);
  ~AgentLaunch();

  base::FilePath program;
  std::vector<std::string> args;
  // Where it runs. It only has `files`, whose paths are relative to it.
  base::FilePath directory;
  std::vector<std::pair<base::FilePath, std::string>> files;
  // Whether the processes that it starts have to outlive it, because other
  // programs use them too.
  bool leaves_children = false;
};

// What a program needs to use the browser, and nothing else.
struct BrowserAccess {
  BrowserAccess();
  BrowserAccess(const BrowserAccess&);
  BrowserAccess(BrowserAccess&&);
  BrowserAccess& operator=(const BrowserAccess&);
  BrowserAccess& operator=(BrowserAccess&&);
  ~BrowserAccess();

  // The one between the program and the browser, and its key.
  base::FilePath bridge;
  std::string key;
  // See FindOtherServers().
  std::vector<std::string> other_servers;
  // What it can do, as JSON, for the ones that don't tell the model.
  std::string tools;
};

// How the program knows the bridge. The person may have another one with the
// usual name.
inline constexpr char kBrowserServer[] = "munkin_column";

// The one for the preferences and the page.
std::string_view GetProgramId(AgentProgram program);
std::optional<AgentProgram> GetProgramFromId(std::string_view id);
// The one to show. It's a brand, so it isn't translated.
std::string_view GetProgramName(AgentProgram program);

// Returns where `program` is installed, or an empty path. It reads the disk.
base::FilePath FindProgram(AgentProgram program);

// Whether `value` can be the id of a model or an effort. It goes in a command
// line, and may come from a program or from the preferences.
bool IsSafeId(std::string_view value);

// Whether `program` can be left with only the tools of the browser.
bool CanUseBrowser(AgentProgram program);

// Whether a question to `program` can have a picture.
bool CanSeePictures(AgentProgram program);

// Returns the servers with tools that the person has in the settings of
// `program` and that it can only leave out by their names, or nothing if it
// isn't sure about them. It reads files.
std::optional<std::vector<std::string>> FindOtherServers(AgentProgram program);

// Returns the names of the ones in `settings`, which has their JSON. Exposed
// for tests.
std::optional<std::vector<std::string>> ReadServerNames(
    std::string_view settings);

// Returns how to have a conversation using the program at `path`, without any
// tool: it can't read files, run commands or use the network on its own. It
// runs in a folder of its own inside `directory`.
AgentLaunch GetConversationLaunch(const AgentChoice& choice,
                                  const base::FilePath& path,
                                  const base::FilePath& directory,
                                  const std::string& instructions);

// The same with only the tools of the browser. The files in `directory` have
// the key, so each conversation needs its own.
AgentLaunch GetTaskLaunch(const AgentChoice& choice,
                          const base::FilePath& path,
                          const base::FilePath& directory,
                          const std::string& instructions,
                          const BrowserAccess& access);

// Returns how to ask for the models, using
// `AgentProtocol::CreateForModels()`. If there are several launches, each one
// ends on its own and they go one after the other, until it's ready.
std::vector<AgentLaunch> GetModelsLaunches(AgentProgram program,
                                           const base::FilePath& path,
                                           const base::FilePath& directory,
                                           const std::string& instructions);

// Returns how to delete the copy of the conversation that the program keeps, if
// it can't be told not to have one.
std::optional<AgentLaunch> GetCleanUpLaunch(AgentProgram program,
                                            const std::string& conversation,
                                            const base::FilePath& path,
                                            const base::FilePath& directory);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_PROGRAM_H_
