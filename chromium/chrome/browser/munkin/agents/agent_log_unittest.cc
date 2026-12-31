// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_log.h"

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/i18n/time_formatting.h"
#include "base/run_loop.h"
#include "base/strings/strcat.h"
#include "base/test/task_environment.h"
#include "base/test/test_future.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;

AgentLogEntry MakeEntry(base::Time time,
                        const std::string& agent,
                        const std::string& tool,
                        const std::string& program = "Claude") {
  AgentLogEntry entry;
  entry.time = time;
  entry.agent = agent;
  entry.program = program;
  entry.tool = tool;
  return entry;
}

std::vector<std::string> GetTools(const AgentRun& run) {
  std::vector<std::string> tools;
  for (const AgentLogEntry& entry : run.entries) {
    tools.push_back(entry.tool);
  }
  return tools;
}

class MunkinAgentLogTest : public testing::Test {
 public:
  void SetUp() override { ASSERT_TRUE(directory_.CreateUniqueTempDir()); }

  std::vector<AgentRun> Read(AgentLog& log) {
    base::test::TestFuture<std::vector<AgentRun>> runs;
    log.Read(runs.GetCallback());
    return runs.Take();
  }

  void Delete(AgentLog& log, const std::string& program) {
    base::RunLoop loop;
    log.Delete(program, loop.QuitClosure());
    loop.Run();
  }

  base::FilePath GetFile(base::Time day) {
    return directory_.GetPath().AppendASCII(
        base::StrCat({base::TimeFormatAsIso8601(day).substr(0, 10), ".jsonl"}));
  }

 protected:
  base::test::TaskEnvironment task_environment_;
  base::ScopedTempDir directory_;
};

TEST_F(MunkinAgentLogTest, GroupsWhatAnAgentDoes) {
  const base::Time start = base::Time::UnixEpoch();
  const auto after = [&](int minutes) {
    return start + base::Minutes(minutes);
  };
  const std::vector<AgentRun> runs = GetAgentRuns(
      {MakeEntry(start, "a", "1"), MakeEntry(after(1), "b", "2"),
       MakeEntry(after(2), "a", "3"), MakeEntry(after(10), "b", "4"),
       // It rests, and it's at something else later.
       MakeEntry(after(60), "a", "5")});
  ASSERT_EQ(runs.size(), 3u);
  EXPECT_THAT(GetTools(runs[0]), ElementsAre("5"));
  EXPECT_THAT(GetTools(runs[1]), ElementsAre("2", "4"));
  EXPECT_THAT(GetTools(runs[2]), ElementsAre("1", "3"));
}

TEST_F(MunkinAgentLogTest, KeepsAllAfterStartingAgain) {
  AgentLogEntry entry = MakeEntry(base::Time::Now(), "a", "type");
  entry.profile = "Shopping";
  entry.space = "b";
  entry.site = "a.com";
  entry.element = "\"Name\"\n";
  entry.characters = 12;
  entry.error = "timeout";
  AgentLog(directory_.GetPath(), 30).Add(entry);
  task_environment_.RunUntilIdle();

  AgentLog log(directory_.GetPath(), 30);
  const std::vector<AgentRun> runs = Read(log);
  ASSERT_EQ(runs.size(), 1u);
  ASSERT_EQ(runs[0].entries.size(), 1u);
  const AgentLogEntry& read = runs[0].entries[0];
  EXPECT_LT((read.time - entry.time).magnitude(), base::Milliseconds(2));
  EXPECT_EQ(read.profile, entry.profile);
  EXPECT_EQ(read.space, entry.space);
  EXPECT_EQ(read.site, entry.site);
  EXPECT_EQ(read.element, entry.element);
  EXPECT_EQ(read.characters, entry.characters);
  EXPECT_EQ(read.error, entry.error);
}

TEST_F(MunkinAgentLogTest, Deletes) {
  const base::Time now = base::Time::Now();
  AgentLog log(directory_.GetPath(), 30);
  log.Add(MakeEntry(now, "a", "1"));
  log.Add(MakeEntry(now, "b", "2", "Codex"));
  log.Add(MakeEntry(now - base::Days(3), "a", "3"));
  Delete(log, "Claude");
  const std::vector<AgentRun> runs = Read(log);
  ASSERT_EQ(runs.size(), 1u);
  EXPECT_THAT(GetTools(runs[0]), ElementsAre("2"));
  EXPECT_FALSE(base::PathExists(GetFile(now - base::Days(3))));

  Delete(log, std::string());
  EXPECT_TRUE(Read(log).empty());
  EXPECT_FALSE(base::PathExists(GetFile(now)));
}

TEST_F(MunkinAgentLogTest, DeletesSomeTime) {
  const base::Time now = base::Time::Now();
  AgentLog log(directory_.GetPath(), 30);
  log.Add(MakeEntry(now - base::Days(3), "a", "1"));
  log.Add(MakeEntry(now - base::Minutes(2), "a", "2"));
  log.Add(MakeEntry(now - base::Minutes(1), "b", "3", "Codex"));
  const auto delete_between = [&](base::Time begin, base::Time end) {
    base::RunLoop loop;
    log.DeleteBetween(begin, end, loop.QuitClosure());
    loop.Run();
  };

  delete_between(now - base::Hours(1), now - base::Seconds(90));
  const std::vector<AgentRun> runs = Read(log);
  ASSERT_EQ(runs.size(), 2u);
  EXPECT_THAT(GetTools(runs[0]), ElementsAre("3"));
  EXPECT_THAT(GetTools(runs[1]), ElementsAre("1"));

  delete_between(base::Time(), base::Time::Max());
  EXPECT_TRUE(Read(log).empty());
  EXPECT_FALSE(base::PathExists(GetFile(now - base::Days(3))));
}

TEST_F(MunkinAgentLogTest, ForgetsWhatIsOld) {
  const base::Time now = base::Time::Now();
  const base::FilePath old = GetFile(now - base::Days(10));
  const base::FilePath recent = GetFile(now - base::Days(5));
  ASSERT_TRUE(base::WriteFile(old, "{}\n"));
  ASSERT_TRUE(base::WriteFile(recent, "{}\n"));
  AgentLog log(directory_.GetPath(), 30);
  Read(log);
  EXPECT_TRUE(base::PathExists(old));

  // It waits for the next day, which is when there's a new file.
  log.SetDaysToKeep(7);
  Read(log);
  EXPECT_TRUE(base::PathExists(old));
  log.Add(MakeEntry(now, "a", "1"));
  Read(log);
  EXPECT_FALSE(base::PathExists(old));
  EXPECT_TRUE(base::PathExists(recent));

  // Nothing else is kept.
  log.SetDaysToKeep(0);
  log.Add(MakeEntry(now, "a", "2"));
  const std::vector<AgentRun> runs = Read(log);
  ASSERT_EQ(runs.size(), 1u);
  EXPECT_THAT(GetTools(runs[0]), ElementsAre("1"));
  AgentLog next(directory_.GetPath(), 0);
  EXPECT_TRUE(Read(next).empty());
}

}  // namespace
}  // namespace munkin
