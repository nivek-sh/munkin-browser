// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_program.h"

#include <algorithm>
#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using testing::Contains;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;

constexpr base::FilePath::CharType kPath[] = FILE_PATH_LITERAL("program");
constexpr base::FilePath::CharType kDirectory[] =
    FILE_PATH_LITERAL("directory");

AgentLaunch Launch(const AgentChoice& choice) {
  return GetConversationLaunch(choice, base::FilePath(kPath),
                               base::FilePath(kDirectory), "Be brief.");
}

std::optional<AgentLaunch> LaunchCleanUp(AgentProgram program,
                                         const std::string& conversation) {
  return GetCleanUpLaunch(program, conversation, base::FilePath(kPath),
                          base::FilePath(kDirectory));
}

TEST(AgentProgramTest, IdsGoBothWays) {
  for (const AgentProgram program : kAgentPrograms) {
    EXPECT_EQ(program, GetProgramFromId(GetProgramId(program)));
  }
  EXPECT_FALSE(GetProgramFromId("").has_value());
  EXPECT_FALSE(GetProgramFromId("other").has_value());
}

TEST(AgentProgramTest, SafeIds) {
  EXPECT_TRUE(IsSafeId("gpt-6.1"));
  EXPECT_TRUE(IsSafeId("anthropic/claude-opus:free@1"));
  EXPECT_FALSE(IsSafeId(""));
  EXPECT_FALSE(IsSafeId("--dangerous"));
  EXPECT_FALSE(IsSafeId("a b"));
  EXPECT_FALSE(IsSafeId("a&calc"));
  EXPECT_FALSE(IsSafeId("a\"b"));
  EXPECT_FALSE(IsSafeId("a%PATH%"));
  EXPECT_FALSE(IsSafeId(std::string(200, 'a')));
}

TEST(AgentProgramTest, OnlySafeChoicesReachTheCommandLine) {
  const AgentLaunch good =
      Launch({AgentProgram::kClaude, "claude-opus-5-6", "high"});
  EXPECT_THAT(good.args, Contains("claude-opus-5-6"));
  EXPECT_THAT(good.args, Contains("high"));

  for (const AgentProgram program : kAgentPrograms) {
    const AgentLaunch bad = Launch({program, "a & calc", "--tools"});
    EXPECT_THAT(bad.args, Not(Contains(HasSubstr("calc"))));
    EXPECT_THAT(bad.args, Not(Contains("--model")));
    EXPECT_THAT(bad.args, Not(Contains("--effort")));
  }
}

TEST(AgentProgramTest, ClaudeHasNoToolsNorSettings) {
  const AgentLaunch launch = Launch({AgentProgram::kClaude, "", ""});
  for (const char* const arg : {"--tools", "--setting-sources"}) {
    const auto found = std::ranges::find(launch.args, arg);
    ASSERT_NE(found, launch.args.end());
    ASSERT_NE(found + 1, launch.args.end());
    EXPECT_EQ("", *(found + 1));
  }
  EXPECT_THAT(launch.args, Contains("--strict-mcp-config"));
}

TEST(AgentProgramTest, AntigravityTakesTheEffortInTheModel) {
  EXPECT_THAT(Launch({AgentProgram::kAntigravity, "gemini-4-pro", "low"}).args,
              Contains("gemini-4-pro-low"));
  EXPECT_THAT(Launch({AgentProgram::kAntigravity, "gemini-4-pro", ""}).args,
              Contains("gemini-4-pro"));
}

TEST(AgentProgramTest, AsksForTheModelsWithoutTools) {
  for (const AgentProgram program : kAgentPrograms) {
    const AgentLaunch conversation = Launch({program, "", ""});
    const std::vector<AgentLaunch> launches =
        GetModelsLaunches(program, base::FilePath(kPath),
                          base::FilePath(kDirectory), "Be brief.");
    ASSERT_FALSE(launches.empty());
    for (const AgentLaunch& launch : launches) {
      // With the same files, that take the tools away.
      EXPECT_EQ(conversation.files, launch.files);
      EXPECT_EQ(conversation.directory, launch.directory);
    }
    if (program == AgentProgram::kAntigravity) {
      EXPECT_THAT(launches[0].args, Contains("acp"));
    } else if (program == AgentProgram::kOpenCode) {
      // Only what doesn't change anything.
      ASSERT_EQ(2u, launches.size());
      EXPECT_THAT(launches[0].args, ElementsAre("api", "model.default"));
      EXPECT_THAT(launches[1].args, ElementsAre("api", "model.list"));
    } else {
      EXPECT_EQ(conversation.args, launches[0].args);
    }
  }
}

TEST(AgentProgramTest, OnlyCleansUpOneConversation) {
  for (const AgentProgram program :
       {AgentProgram::kAntigravity, AgentProgram::kOpenCode}) {
    EXPECT_FALSE(LaunchCleanUp(program, "").has_value());
    EXPECT_FALSE(LaunchCleanUp(program, "--all").has_value());
    const std::optional<AgentLaunch> launch = LaunchCleanUp(program, "ses_1");
    ASSERT_TRUE(launch.has_value());
    EXPECT_EQ("ses_1", launch->args.back());
  }
  EXPECT_FALSE(LaunchCleanUp(AgentProgram::kClaude, "id").has_value());
}

}  // namespace
}  // namespace munkin
