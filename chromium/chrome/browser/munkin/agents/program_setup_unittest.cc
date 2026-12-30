// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/program_setup.h"

#include "base/json/json_reader.h"
#include "base/values.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

constexpr char kBridgeText[] = "C:\\Program Files\\Munkin\\munkin_mcp.exe";

base::FilePath GetBridge() {
  return base::FilePath::FromASCII(kBridgeText);
}

TEST(ProgramSetupTest, AddsTheBridgeForThePerson) {
  EXPECT_THAT(GetArgumentsToAdd(AgentProgram::kClaude, GetBridge(), "a.b"),
              ElementsAre("mcp", "add", "--scope", "user", "munkin", "--",
                          kBridgeText, "--key=a.b"));
  EXPECT_THAT(GetArgumentsToAdd(AgentProgram::kCodex, GetBridge(), "a.b"),
              ElementsAre("mcp", "add", "munkin", "--", kBridgeText,
                          "--key=a.b"));
  EXPECT_THAT(GetArgumentsToAdd(AgentProgram::kOpenCode, GetBridge(), "a.b"),
              ElementsAre("mcp", "add", "--global", "munkin", "--", kBridgeText,
                          "--key=a.b"));
}

TEST(ProgramSetupTest, RemovesTheBridgeIfTheProgramCan) {
  EXPECT_THAT(GetArgumentsToRemove(AgentProgram::kAntigravity),
              ElementsAre("mcp", "remove", "munkin"));
  EXPECT_THAT(GetArgumentsToRemove(AgentProgram::kOpenCode), IsEmpty());
}

TEST(ProgramSetupTest, TellsHowToOpenTheBridge) {
  EXPECT_EQ(GetBridgeCommand(GetBridge(), "a.b"),
            "\"C:\\Program Files\\Munkin\\munkin_mcp.exe\" --key=a.b");
  const std::optional<base::DictValue> json = base::JSONReader::ReadDict(
      GetBridgeJson(GetBridge(), "a.b"), base::JSON_PARSE_RFC);
  ASSERT_TRUE(json);
  EXPECT_EQ(*json->FindStringByDottedPath("mcpServers.munkin.command"),
            kBridgeText);
  EXPECT_THAT(*json->FindListByDottedPath("mcpServers.munkin.args"),
              ElementsAre("--key=a.b"));
}

}  // namespace
}  // namespace munkin
