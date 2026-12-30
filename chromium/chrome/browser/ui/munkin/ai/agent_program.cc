// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_program.h"

#include <algorithm>

#include "base/base_paths.h"
#include "base/containers/span.h"
#include "base/environment.h"
#include "base/files/file_util.h"
#include "base/json/json_writer.h"
#include "base/path_service.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "build/build_config.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kInstructionsFile[] =
    FILE_PATH_LITERAL("instructions.md");
constexpr base::FilePath::CharType kSettingsFile[] =
    FILE_PATH_LITERAL("settings.json");

struct ProgramInfo {
  std::string_view id;
  std::string_view name;
  std::string_view executable;
  // Where npm leaves the actual program, next to the script that runs it.
  std::string_view npm_path;
};

const ProgramInfo& GetInfo(AgentProgram program) {
  static constexpr auto kInfo = std::to_array<ProgramInfo>({
      {"claude", "Claude Code", "claude",
       "node_modules/@anthropic-ai/claude-code/bin/claude.exe"},
      {"codex", "Codex", "codex",
       "node_modules/@openai/codex/node_modules/@openai/codex-win32-x64/vendor/"
       "x86_64-pc-windows-msvc/bin/codex.exe"},
      {"antigravity", "Antigravity", "agy", ""},
      {"opencode", "OpenCode", "opencode",
       "node_modules/@opencode/cli/bin/opencode.exe"},
  });
  return base::span(kInfo)[static_cast<size_t>(program)];
}

base::FilePath FromAscii(std::string_view path) {
  return base::FilePath::FromASCII(path).NormalizePathSeparators();
}

// The folders where the installers leave these programs. The ones of `PATH`
// don't have them until the browser is opened again.
std::vector<base::FilePath> GetFolders() {
  std::vector<base::FilePath> folders;
  const std::unique_ptr<base::Environment> environment =
      base::Environment::Create();
#if BUILDFLAG(IS_WIN)
  constexpr char kSeparator[] = ";";
#else
  constexpr char kSeparator[] = ":";
#endif
  for (const std::string& folder : base::SplitString(
           environment->GetVar("PATH").value_or(std::string()), kSeparator,
           base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    folders.push_back(base::FilePath::FromUTF8Unsafe(folder));
  }
  base::FilePath home;
  if (base::PathService::Get(base::DIR_HOME, &home)) {
    folders.push_back(home.Append(FromAscii(".local/bin")));
    folders.push_back(home.Append(FromAscii(".bun/bin")));
    folders.push_back(home.Append(FromAscii("scoop/shims")));
    folders.push_back(home.Append(FromAscii("AppData/Roaming/npm")));
    folders.push_back(home.Append(FromAscii("AppData/Local/agy/bin")));
    folders.push_back(home.Append(FromAscii("AppData/Local/pnpm")));
  }
  // One that isn't absolute depends on where the browser was opened.
  std::erase_if(folders, [](const base::FilePath& folder) {
    return !folder.IsAbsolute();
  });
  return folders;
}

base::DictValue GetDenyAll() {
  return base::DictValue()
      .Set("action", "*")
      .Set("resource", "*")
      .Set("effect", "deny");
}

std::string ToJson(const base::DictValue& value) {
  return base::WriteJson(value).value_or("{}");
}

}  // namespace

// static
std::optional<AgentChoice> AgentChoice::FromValue(
    const base::DictValue& value) {
  const std::string* const id = value.FindString("program");
  const std::optional<AgentProgram> program =
      GetProgramFromId(id ? *id : std::string());
  if (!program) {
    return std::nullopt;
  }
  const std::string* const model = value.FindString("model");
  const std::string* const effort = value.FindString("effort");
  return AgentChoice{.program = *program,
                     .model = model ? *model : std::string(),
                     .effort = effort ? *effort : std::string()};
}

base::DictValue AgentChoice::ToValue() const {
  return base::DictValue()
      .Set("program", GetProgramId(program))
      .Set("model", model)
      .Set("effort", effort);
}

AgentLaunch::AgentLaunch() = default;
AgentLaunch::AgentLaunch(const AgentLaunch&) = default;
AgentLaunch::AgentLaunch(AgentLaunch&&) = default;
AgentLaunch& AgentLaunch::operator=(const AgentLaunch&) = default;
AgentLaunch& AgentLaunch::operator=(AgentLaunch&&) = default;
AgentLaunch::~AgentLaunch() = default;

std::string_view GetProgramId(AgentProgram program) {
  return GetInfo(program).id;
}

std::optional<AgentProgram> GetProgramFromId(std::string_view id) {
  const auto program = std::ranges::find(kAgentPrograms, id, &GetProgramId);
  return program == kAgentPrograms.end() ? std::nullopt
                                         : std::make_optional(*program);
}

std::string_view GetProgramName(AgentProgram program) {
  return GetInfo(program).name;
}

base::FilePath FindProgram(AgentProgram program) {
  const ProgramInfo& info = GetInfo(program);
  for (const base::FilePath& folder : GetFolders()) {
#if BUILDFLAG(IS_WIN)
    const base::FilePath path =
        folder.AppendASCII(base::StrCat({info.executable, ".exe"}));
    if (base::PathExists(path)) {
      return path;
    }
    const base::FilePath script =
        folder.AppendASCII(base::StrCat({info.executable, ".cmd"}));
    if (base::PathExists(script)) {
      const base::FilePath actual = folder.Append(FromAscii(info.npm_path));
      return !info.npm_path.empty() && base::PathExists(actual) ? actual
                                                                : script;
    }
#else
    const base::FilePath path = folder.AppendASCII(info.executable);
    if (base::PathIsExecutable(path)) {
      return path;
    }
#endif
  }
  return base::FilePath();
}

bool IsSafeId(std::string_view value) {
  constexpr size_t kMaxLength = 120;
  return !value.empty() && value.size() <= kMaxLength &&
         base::IsAsciiAlphaNumeric(value.front()) &&
         std::ranges::all_of(value, [](char c) {
           return base::IsAsciiAlphaNumeric(c) ||
                  std::string_view("-_./:@").contains(c);
         });
}

AgentLaunch GetConversationLaunch(const AgentChoice& choice,
                                  const base::FilePath& path,
                                  const base::FilePath& directory,
                                  const std::string& instructions) {
  AgentLaunch launch;
  launch.program = path;
  launch.directory = directory.AppendASCII(GetProgramId(choice.program));
  const bool has_model = IsSafeId(choice.model);
  const bool has_effort = IsSafeId(choice.effort);

  switch (choice.program) {
    case AgentProgram::kClaude:
      // Without the settings and the servers of the person, that could give it
      // tools.
      launch.args = {"-p",
                     "--tools",
                     "",
                     "--strict-mcp-config",
                     "--setting-sources",
                     "",
                     "--disable-slash-commands",
                     "--no-chrome",
                     "--no-session-persistence",
                     "--system-prompt-file",
                     base::FilePath(kInstructionsFile).AsUTF8Unsafe(),
                     "--input-format",
                     "stream-json",
                     "--output-format",
                     "stream-json",
                     "--verbose",
                     "--include-partial-messages"};
      if (has_model) {
        launch.args.insert(launch.args.end(), {"--model", choice.model});
      }
      if (has_effort) {
        launch.args.insert(launch.args.end(), {"--effort", choice.effort});
      }
      launch.files.emplace_back(kInstructionsFile, instructions);
      break;

    case AgentProgram::kCodex:
      // The rest is in what the protocol sends.
      launch.args = {"app-server"};
      break;

    case AgentProgram::kAntigravity: {
      launch.args = {
          "--no-server",     "--disable-slash-commands",
          "--settings",      base::FilePath(kSettingsFile).AsUTF8Unsafe(),
          "--agent",         "munkin",
          "--input-format",  "stream-json",
          "--output-format", "stream-json"};
      if (has_model) {
        // The effort is part of the name of the model.
        launch.args.insert(
            launch.args.end(),
            {"--model", has_effort
                            ? base::StrCat({choice.model, "-", choice.effort})
                            : choice.model});
      } else if (has_effort) {
        launch.args.insert(launch.args.end(), {"--effort", choice.effort});
      }
      launch.args.push_back("-p=");
      launch.files.emplace_back(
          FromAscii(".agents/agents/munkin.md"),
          base::StrCat({"---\n"
                        "name: munkin\n"
                        "description: Answers questions about web pages\n"
                        "mainAgent: true\n"
                        "excludeDefaultComponents: true\n"
                        "tools: []\n"
                        "---\n",
                        instructions}));
      // In case that it still offers some.
      base::ListValue denied;
      for (const char* action : {"command(*)", "read_file(*)", "write_file(*)",
                                 "read_url(*)", "execute_url(*)", "mcp(*)"}) {
        denied.Append(action);
      }
      launch.files.emplace_back(
          kSettingsFile,
          ToJson(base::DictValue()
                     .Set("permissions", base::DictValue()
                                             .Set("allow", base::ListValue())
                                             .Set("ask", base::ListValue())
                                             .Set("deny", std::move(denied)))
                     .Set("toolPermission", "strict")));
      break;
    }

    case AgentProgram::kOpenCode:
      launch.args = {"acp"};
      // It starts a service that all its windows share.
      launch.leaves_children = true;
      launch.files.emplace_back(
          FILE_PATH_LITERAL("opencode.jsonc"),
          ToJson(base::DictValue()
                     .Set("$schema", "https://opencode.ai/config.json")
                     .Set("default_agent", "munkin")
                     .Set("permissions", base::ListValue().Append(GetDenyAll()))
                     .Set("agents",
                          base::DictValue().Set(
                              "munkin",
                              base::DictValue()
                                  .Set("description", "Munkin")
                                  .Set("mode", "primary")
                                  .Set("system", instructions)
                                  .Set("permissions", base::ListValue().Append(
                                                          GetDenyAll()))))));
      break;
  }
  return launch;
}

std::vector<AgentLaunch> GetModelsLaunches(AgentProgram program,
                                           const base::FilePath& path,
                                           const base::FilePath& directory,
                                           const std::string& instructions) {
  AgentLaunch launch = GetConversationLaunch({.program = program}, path,
                                             directory, instructions);
  if (program == AgentProgram::kAntigravity) {
    // Its own format doesn't tell them, and `agy models` doesn't tell which
    // model and which effort it uses without any.
    launch.args = {"acp", "--agent", "munkin"};
  } else if (program == AgentProgram::kOpenCode) {
    // In a conversation it only tells the efforts of the model in use, and
    // trying each one would change the model that the person has.
    AgentLaunch list = launch;
    launch.args = {"api", "model.default"};
    list.args = {"api", "model.list"};
    return {std::move(launch), std::move(list)};
  }
  return {std::move(launch)};
}

std::optional<AgentLaunch> GetCleanUpLaunch(AgentProgram program,
                                            const std::string& conversation,
                                            const base::FilePath& path,
                                            const base::FilePath& directory) {
  AgentLaunch launch;
  // Without an id, it could be about all of them.
  if (!IsSafeId(conversation)) {
    return std::nullopt;
  }
  if (program == AgentProgram::kAntigravity) {
    launch.args = {"conversations", "clean", "--yes", conversation};
  } else if (program == AgentProgram::kOpenCode) {
    launch.args = {"session", "delete", conversation};
    launch.leaves_children = true;
  } else {
    return std::nullopt;
  }
  launch.program = path;
  launch.directory = directory.AppendASCII(GetProgramId(program));
  return launch;
}

}  // namespace munkin
