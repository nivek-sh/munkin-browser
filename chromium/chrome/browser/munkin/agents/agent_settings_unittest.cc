// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_settings.h"

#include <memory>

#include "base/test/bind.h"
#include "chrome/common/munkin/agent_key.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::Not;
using ::testing::SizeIs;

AgentProfile Profile(const std::string& id, const std::string& name) {
  AgentProfile profile;
  profile.id = id;
  profile.name = name;
  return profile;
}

class AgentSettingsTest : public testing::Test {
 protected:
  AgentSettingsTest() {
    AgentSettings::RegisterPrefs(prefs_.registry());
    Reopen();
  }

  void Reopen() { settings_ = std::make_unique<AgentSettings>(&prefs_); }
  AgentSettings& settings() { return *settings_; }

  TestingPrefServiceSimple prefs_;
  std::unique_ptr<AgentSettings> settings_;
};

TEST_F(AgentSettingsTest, StartsOff) {
  EXPECT_FALSE(settings().is_on());
  const std::string channel = settings().channel();
  EXPECT_TRUE(IsAgentChannel(channel));
  Reopen();
  EXPECT_EQ(settings().channel(), channel);
}

TEST_F(AgentSettingsTest, ProfileNamesAreDifferent) {
  EXPECT_TRUE(settings().SaveProfile(Profile("1", "Work")));
  EXPECT_FALSE(settings().SaveProfile(Profile("2", "work")));
  EXPECT_TRUE(settings().SaveProfile(Profile("2", "Home")));
  EXPECT_FALSE(settings().SaveProfile(Profile("2", "WORK")));
  EXPECT_TRUE(settings().SaveProfile(Profile("1", "WORK")));
  EXPECT_EQ(settings().FindProfileByName("work")->id, "1");
  Reopen();
  EXPECT_THAT(settings().profiles(), SizeIs(2));
}

TEST_F(AgentSettingsTest, OnlyRemovesProfilesThatNobodyUses) {
  settings().SaveProfile(Profile("1", "a"));
  EXPECT_FALSE(settings().RemoveProfile("1"));
  settings().SaveProfile(Profile("2", "b"));
  settings().SaveProfile(Profile("3", "c"));
  settings().AddProgram("Claude", "claude", "1");
  const std::string program = settings().programs()[0].id;
  EXPECT_TRUE(settings().EditProgram(program, "Claude", "1", {"2", "1", "9"},
                                     AskPlace::kProgram));
  EXPECT_THAT(settings().programs()[0].other_profiles, ElementsAre("2"));
  EXPECT_FALSE(settings().RemoveProfile("1"));
  EXPECT_FALSE(settings().RemoveProfile("2"));
  EXPECT_TRUE(settings().RemoveProfile("3"));
  settings().RemoveProgram(program);
  EXPECT_TRUE(settings().RemoveProfile("2"));
}

TEST_F(AgentSettingsTest, KnowsAProgramByItsKey) {
  settings().SaveProfile(Profile("1", "a"));
  EXPECT_EQ(settings().AddProgram("Claude", "claude", "9"), "");
  EXPECT_EQ(settings().AddProgram(" ", "claude", "1"), "");
  const std::optional<AgentKey> first =
      AgentKey::Parse(settings().AddProgram("Claude", "claude", "1"));
  const std::optional<AgentKey> second =
      AgentKey::Parse(settings().AddProgram("Codex", "codex", "1"));
  ASSERT_TRUE(first && second);
  EXPECT_EQ(first->channel, settings().channel());
  EXPECT_NE(first->secret, second->secret);

  Reopen();
  EXPECT_EQ(settings().FindProgramBySecret(first->secret)->name, "Claude");
  EXPECT_EQ(settings().FindProgramBySecret(second->secret)->name, "Codex");
  EXPECT_FALSE(settings().FindProgramBySecret(""));
  EXPECT_FALSE(settings().FindProgramBySecret(first->channel));

  // It isn't written anywhere.
  EXPECT_THAT(prefs_.GetList("munkin.agents.programs").DebugString(),
              Not(HasSubstr(first->secret)));

  settings().RemoveProgram(settings().programs()[0].id);
  EXPECT_FALSE(settings().FindProgramBySecret(first->secret));
  EXPECT_TRUE(settings().FindProgramBySecret(second->secret));
}

TEST_F(AgentSettingsTest, RemembersWhereToAsk) {
  settings().SaveProfile(Profile("1", "a"));
  settings().AddProgram("Claude", "claude", "1");
  const std::string program = settings().programs()[0].id;
  EXPECT_EQ(settings().programs()[0].ask_place, AskPlace::kProgram);
  for (const AskPlace place :
       {AskPlace::kMunkin, AskPlace::kProgramForAll, AskPlace::kProgram}) {
    settings().EditProgram(program, "Claude", "1", {}, place);
    Reopen();
    EXPECT_EQ(settings().programs()[0].ask_place, place);
    EXPECT_EQ(GetAskPlace(GetAskPlaceName(place)), place);
  }
  EXPECT_EQ(GetAskPlace("other"), AskPlace::kProgram);
}

TEST_F(AgentSettingsTest, ForgetsSpaces) {
  AgentProfile profile = Profile("1", "a");
  profile.spaces["x"].access = SpaceAccess::kAct;
  profile.spaces["y"].access = SpaceAccess::kRead;
  settings().SaveProfile(profile);
  settings().RemoveSpace("x");
  Reopen();
  EXPECT_THAT(settings().profiles()[0].spaces, SizeIs(1));
  EXPECT_TRUE(settings().profiles()[0].spaces.contains("y"));
}

TEST_F(AgentSettingsTest, TellsAboutChanges) {
  int changes = 0;
  const auto subscription = settings().RegisterChanged(
      base::BindLambdaForTesting([&] { ++changes; }));
  settings().SaveProfile(Profile("1", "a"));
  settings().AddProgram("Claude", "claude", "1");
  settings().SetOn(true);
  settings().SetOn(true);
  settings().SetBlockedSites({"bank.com", "bank.com", "not a site", "ru"});
  EXPECT_EQ(changes, 4);
  EXPECT_THAT(settings().blocked_sites(), ElementsAre("bank.com", "ru"));
  settings().SetUsed(settings().programs()[0].id, base::Time::Now());
  EXPECT_EQ(changes, 4);
  Reopen();
  EXPECT_TRUE(settings().is_on());
  EXPECT_FALSE(settings().programs()[0].last_used.is_null());
  EXPECT_THAT(settings().blocked_sites(), ElementsAre("bank.com", "ru"));
}

TEST(AgentKeyTest, GoesInOneArgument) {
  const AgentKey key = AgentKey::Create(AgentKey::CreateChannel());
  EXPECT_EQ(AgentKey::Parse(key.ToString()), key);
  EXPECT_NE(AgentKey::Create(key.channel), key);
  for (const std::string& text :
       {std::string(), std::string("."), key.secret, key.ToString() + "a",
        key.ToString() + "\\", "..\\" + key.ToString(),
        "ABCDEF0123456789." + key.secret}) {
    EXPECT_FALSE(AgentKey::Parse(text)) << text;
  }
}

}  // namespace
}  // namespace munkin
