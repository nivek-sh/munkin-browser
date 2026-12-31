// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_settings.h"

#include <array>
#include <memory>
#include <optional>

#include "base/test/bind.h"
#include "chrome/common/munkin/agent_key.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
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
                                     AskPlace::kProgram,
                                     AgentMode::kSupervised));
  EXPECT_THAT(settings().programs()[0].other_profiles, ElementsAre("2"));
  EXPECT_FALSE(settings().RemoveProfile("1"));
  EXPECT_FALSE(settings().RemoveProfile("2"));
  EXPECT_TRUE(settings().RemoveProfile("3"));
  settings().RemoveProgram(program);
  EXPECT_TRUE(settings().RemoveProfile("2"));
}

TEST_F(AgentSettingsTest, AddsSites) {
  AgentProfile profile = Profile("1", "a");
  profile.spaces["x"].access = SpaceAccess::kAct;
  profile.spaces["y"].access = SpaceAccess::kRead;
  profile.spaces["z"].access = SpaceAccess::kNone;
  settings().SaveProfile(profile);
  const auto permissions = [&](const std::string& space) {
    return settings().FindProfile("1")->spaces.at(space);
  };
  const GURL url("https://a.com/b");
  EXPECT_FALSE(settings().AddSite("2", "x", url, /*is_allowed=*/true));
  EXPECT_TRUE(settings().AddSite("1", "x", url, /*is_allowed=*/true));
  EXPECT_THAT(permissions("x").allowed_sites, ElementsAre("a.com"));
  EXPECT_THAT(permissions("y").allowed_sites, IsEmpty());

  // It's only in one of the lists.
  EXPECT_TRUE(settings().AddSite("1", "", url, /*is_allowed=*/false));
  EXPECT_THAT(permissions("x").allowed_sites, IsEmpty());
  EXPECT_THAT(permissions("x").blocked_sites, ElementsAre("a.com"));
  EXPECT_THAT(permissions("y").blocked_sites, ElementsAre("a.com"));
  EXPECT_THAT(permissions("z").blocked_sites, IsEmpty());

  // The ones that are blocked win.
  const GURL inside("https://b.a.com");
  EXPECT_FALSE(settings().AddSite("1", "x", inside, /*is_allowed=*/true));
  EXPECT_THAT(permissions("x").allowed_sites, IsEmpty());
  EXPECT_TRUE(settings().AddSite("1", "x", url, /*is_allowed=*/true));
  settings().SetBlockedSites({"c.com"});
  EXPECT_FALSE(settings().AddSite("1", "x", GURL("https://c.com"),
                                  /*is_allowed=*/true));
  EXPECT_THAT(permissions("x").allowed_sites, ElementsAre("a.com"));
}

TEST_F(AgentSettingsTest, ForgetsASite) {
  AgentProfile profile = Profile("1", "a");
  for (const char* space : {"x", "y"}) {
    SpacePermissions& permissions = profile.spaces[space];
    permissions.access = SpaceAccess::kAct;
    permissions.allowed_sites = {"a.com", "c.com"};
    permissions.blocked_sites = {"b.a.com"};
  }
  settings().SaveProfile(profile);
  const GURL url("https://b.a.com");
  settings().BlockSiteEverywhere(url);
  settings().BlockSiteEverywhere(url);
  EXPECT_THAT(settings().blocked_sites(), ElementsAre("b.a.com"));

  // The wider one, which is why it can go, isn't there either.
  settings().ForgetSite("1", "x", url);
  const auto& spaces = settings().FindProfile("1")->spaces;
  EXPECT_THAT(spaces.at("x").allowed_sites, ElementsAre("c.com"));
  EXPECT_THAT(spaces.at("x").blocked_sites, IsEmpty());
  EXPECT_THAT(spaces.at("y").allowed_sites, ElementsAre("a.com", "c.com"));
  EXPECT_THAT(settings().blocked_sites(), IsEmpty());

  // Its profile may not be there anymore.
  settings().BlockSiteEverywhere(url);
  settings().ForgetSite("", "x", url);
  EXPECT_THAT(settings().blocked_sites(), IsEmpty());
}

TEST_F(AgentSettingsTest, OwnProgramsOnlyLastWhileTheyRun) {
  settings().SaveProfile(Profile("1", "a"));
  EXPECT_FALSE(settings().HasPrograms());
  EXPECT_FALSE(
      settings()
          .AddOwnProgram("Claude", "claude", "9", AgentMode::kSupervised)
          .has_value());
  const auto own =
      settings().AddOwnProgram("Claude", "claude", "1", AgentMode::kSupervised);
  ASSERT_TRUE(own.has_value());
  EXPECT_TRUE(settings().HasPrograms());
  EXPECT_THAT(settings().programs(), IsEmpty());
  const std::optional<AgentKey> key = AgentKey::Parse(own->key);
  ASSERT_TRUE(key.has_value());
  const AuthorizedProgram* const found =
      settings().FindProgramBySecret(key->secret);
  ASSERT_TRUE(found);
  EXPECT_EQ(found, settings().FindProgram(own->id));
  EXPECT_EQ(found->ask_place, AskPlace::kMunkin);
  // The others are written down.
  settings().AddProgram("Codex", "codex", "1");
  Reopen();
  EXPECT_THAT(settings().programs(), SizeIs(1));
  EXPECT_FALSE(settings().FindProgramBySecret(key->secret));

  const auto other =
      settings().AddOwnProgram("Claude", "claude", "1", AgentMode::kFull);
  EXPECT_EQ(settings().FindProgram(other->id)->mode, AgentMode::kFull);
  settings().SetOwnMode(other->id, AgentMode::kAuto);
  EXPECT_EQ(settings().FindProgram(other->id)->mode, AgentMode::kAuto);
  settings().RemoveOwnProgram(other->id);
  EXPECT_FALSE(settings().FindProgram(other->id));
}

TEST_F(AgentSettingsTest, MakesAProfileForASpace) {
  settings().SaveProfile(Profile("1", "Only Shopping"));
  const std::string id = settings().AddSpaceProfile("x", "Only Shopping");
  EXPECT_EQ(id, AgentSettings::GetSpaceProfileId("x"));
  const AgentProfile* profile = settings().FindProfile(id);
  ASSERT_TRUE(profile);
  EXPECT_EQ(profile->name, "Only Shopping 2");
  ASSERT_THAT(profile->spaces, SizeIs(1));
  EXPECT_EQ(profile->spaces.at("x").access, SpaceAccess::kAct);
  EXPECT_TRUE(profile->spaces.at("x").asks_for_others);

  // It's the same one after changing it.
  AgentProfile changed = *profile;
  changed.name = "Mine";
  settings().SaveProfile(changed);
  EXPECT_EQ(settings().AddSpaceProfile("x", "Only Shopping"), id);
  EXPECT_EQ(settings().FindProfile(id)->name, "Mine");

  settings().RemoveSpace("x");
  EXPECT_FALSE(settings().FindProfile(id));
}

TEST_F(AgentSettingsTest, HasLimits) {
  EXPECT_EQ(settings().max_agents(), 4);
  EXPECT_EQ(settings().days_to_keep(), 30);
  settings().SetMaxAgents(0);
  settings().SetDaysToKeep(-1);
  EXPECT_EQ(settings().max_agents(), 1);
  EXPECT_EQ(settings().days_to_keep(), 0);
  settings().SetMaxAgents(1000);
  EXPECT_EQ(settings().max_agents(), AgentSettings::kMostAgents);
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
    settings().EditProgram(program, "Claude", "1", {}, place,
                           AgentMode::kSupervised);
    Reopen();
    EXPECT_EQ(settings().programs()[0].ask_place, place);
    EXPECT_EQ(GetAskPlace(GetAskPlaceName(place)), place);
  }
  EXPECT_EQ(GetAskPlace("other"), AskPlace::kProgram);
}

TEST_F(AgentSettingsTest, RemembersTheMode) {
  settings().SaveProfile(Profile("1", "a"));
  settings().AddProgram("Claude", "claude", "1");
  const std::string program = settings().programs()[0].id;
  EXPECT_EQ(settings().programs()[0].mode, AgentMode::kSupervised);
  for (const std::optional<AgentMode> mode :
       std::to_array<std::optional<AgentMode>>(
           {std::nullopt, AgentMode::kFull, AgentMode::kAuto,
            AgentMode::kBrowse, AgentMode::kSupervised})) {
    settings().EditProgram(program, "Claude", "1", {}, AskPlace::kProgram,
                           mode);
    Reopen();
    EXPECT_EQ(settings().programs()[0].mode, mode);
    EXPECT_EQ(GetProgramMode(GetProgramModeName(mode)), mode);
  }
  EXPECT_EQ(GetProgramMode("other"), AgentMode::kSupervised);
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
