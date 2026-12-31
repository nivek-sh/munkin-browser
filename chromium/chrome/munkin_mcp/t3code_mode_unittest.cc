// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/munkin_mcp/t3code_mode.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/test/bind.h"
#include "base/test/task_environment.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using testing::ElementsAre;
using testing::EndsWith;
using testing::IsEmpty;

TEST(T3CodeThreadTest, ReadsTheMode) {
  const auto parse = [](std::string_view mode, std::string_view interaction) {
    return ParseT3CodeThread(std::string(R"({"thread":{"runtimeMode":")") +
                             std::string(mode) + R"(","interactionMode":")" +
                             std::string(interaction) + R"("}})");
  };
  EXPECT_EQ(parse("approval-required", "default"), AgentMode::kSupervised);
  EXPECT_EQ(parse("auto-accept-edits", "default"), AgentMode::kBrowse);
  EXPECT_EQ(parse("auto", "default"), AgentMode::kAuto);
  EXPECT_EQ(parse("full-access", "default"), AgentMode::kFull);
  EXPECT_EQ(parse("something-new", "default"), AgentMode::kSupervised);
  EXPECT_EQ(parse("full-access", "plan"), AgentMode::kSupervised);

  EXPECT_EQ(ParseT3CodeThread(""), std::nullopt);
  EXPECT_EQ(ParseT3CodeThread("T3 Code isn't running."), std::nullopt);
  EXPECT_EQ(ParseT3CodeThread(R"({"runtimeMode":"full-access"})"),
            std::nullopt);
}

TEST(T3CodeThreadTest, OnlyRunsWhatIsSafe) {
  const base::FilePath cli(L"C:\\Users\\a b\\.t3\\bin\\t3.cmd");
  EXPECT_THAT(GetT3CodeCommandLine(cli, "thread:1a-2b"),
              EndsWith(L"\" /d /s /c \"\"C:\\Users\\a b\\.t3\\bin\\t3.cmd\" "
                       L"thread show --json --messages 0 thread:1a-2b <nul "
                       L"2>nul\""));
  for (const char* const thread :
       {"", "a b", "a&calc", "a\"b", "%PATH%", "--help", "a\nb"}) {
    EXPECT_THAT(GetT3CodeCommandLine(cli, thread), IsEmpty()) << thread;
  }
  for (const wchar_t* const path :
       {L"", L"t3.cmd", L"C:\\a\"b\\t3.cmd", L"C:\\%TEMP%\\t3.cmd"}) {
    EXPECT_THAT(GetT3CodeCommandLine(base::FilePath(path), "1a"), IsEmpty());
  }
}

class T3CodeModeTest : public testing::Test {
 protected:
  void Get() {
    mode_.Get(base::BindLambdaForTesting(
        [&](std::optional<AgentMode> mode) { modes_.push_back(mode); }));
  }

  void Answer(std::optional<AgentMode> mode) { std::move(reading_).Run(mode); }

  base::test::TaskEnvironment environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  T3CodeMode::ModeCallback reading_;
  int reads_ = 0;
  std::vector<std::optional<AgentMode>> modes_;
  T3CodeMode mode_{
      base::BindLambdaForTesting([&](T3CodeMode::ModeCallback callback) {
        ++reads_;
        reading_ = std::move(callback);
      })};
};

TEST_F(T3CodeModeTest, WaitsForTheFirstOne) {
  Get();
  Get();
  EXPECT_THAT(modes_, IsEmpty());
  EXPECT_EQ(reads_, 1);
  Answer(AgentMode::kFull);
  EXPECT_THAT(modes_, ElementsAre(AgentMode::kFull, AgentMode::kFull));
  Get();
  EXPECT_EQ(modes_.size(), 3u);
  EXPECT_EQ(reads_, 1);
}

TEST_F(T3CodeModeTest, FollowsTheChanges) {
  Get();
  Answer(AgentMode::kFull);
  modes_.clear();

  // It asks again without making anyone wait.
  environment_.FastForwardBy(base::Seconds(15));
  Get();
  EXPECT_THAT(modes_, ElementsAre(AgentMode::kFull));
  EXPECT_EQ(reads_, 2);
  Answer(AgentMode::kSupervised);
  Get();
  EXPECT_THAT(modes_, ElementsAre(AgentMode::kFull, AgentMode::kSupervised));

  // What is old isn't good anymore.
  modes_.clear();
  environment_.FastForwardBy(base::Minutes(1));
  Get();
  EXPECT_THAT(modes_, IsEmpty());
  Answer(std::nullopt);
  EXPECT_THAT(modes_, ElementsAre(std::nullopt));
}

}  // namespace
}  // namespace munkin
