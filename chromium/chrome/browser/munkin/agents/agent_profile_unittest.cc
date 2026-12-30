// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_profile.h"

#include "base/base_paths.h"
#include "base/path_service.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;

SpacePermissions Permissions(SpaceAccess access,
                             std::vector<std::string> allowed = {},
                             std::vector<std::string> blocked = {},
                             bool asks = true) {
  SpacePermissions permissions;
  permissions.access = access;
  permissions.allowed_sites = std::move(allowed);
  permissions.blocked_sites = std::move(blocked);
  permissions.asks_for_others = asks;
  return permissions;
}

TEST(AgentProfileTest, KeepsEverything) {
  base::FilePath home;
  ASSERT_TRUE(base::PathService::Get(base::DIR_HOME, &home));
  AgentProfile profile;
  profile.id = "1";
  profile.name = "Compras";
  profile.spaces["a"] =
      Permissions(SpaceAccess::kAct, {"github.com"}, {"com"}, false);
  profile.spaces["a"].requires_container = true;
  profile.spaces["b"] = Permissions(SpaceAccess::kNone, {"=a.com"});
  profile.asks_by_default = false;
  profile.uploads = FileAccess::kListed;
  profile.files = {home.AppendASCII("For the agent")};
  profile.asks_to_download = false;
  profile.takes_tabs = true;
  profile.max_pages = 3;
  EXPECT_EQ(AgentProfile::FromValue(profile.ToValue()), profile);
  profile.ai = {
      .program = AgentProgram::kCodex, .model = "gpt-6.1", .effort = "high"};
  EXPECT_EQ(AgentProfile::FromValue(profile.ToValue()), profile);
}

TEST(AgentProfileTest, IsStrictWithWhatItDoesNotUnderstand) {
  EXPECT_FALSE(AgentProfile::FromValue(base::DictValue()));
  EXPECT_FALSE(AgentProfile::FromValue(
      base::DictValue().Set("id", "1").Set("name", "  ")));

  const std::optional<AgentProfile> profile = AgentProfile::FromValue(
      base::DictValue()
          .Set("id", "1")
          .Set("name", " a ")
          .Set("max_pages", 1000)
          .Set("uploads", "everything")
          .Set("ai", base::DictValue()
                         .Set("program", "claude")
                         .Set("model", "--dangerous")
                         .Set("effort", "low"))
          .Set("spaces", base::DictValue().Set(
                             "x", base::DictValue()
                                      .Set("access", "all")
                                      .Set("allowed", base::ListValue()
                                                          .Append("com")
                                                          .Append(1)
                                                          .Append("a.com")
                                                          .Append("a.com")
                                                          .Append("a.com/b"))))
          .Set("files", base::ListValue().Append("relative").Append("C:\\")));
  ASSERT_TRUE(profile);
  EXPECT_EQ(profile->name, "a");
  EXPECT_EQ(profile->max_pages, AgentProfile::kMaxPages);
  EXPECT_EQ(profile->uploads, FileAccess::kNone);
  EXPECT_FALSE(profile->asks_to_download);
  EXPECT_FALSE(profile->takes_tabs);
  EXPECT_EQ(profile->ai, (AgentChoice{.effort = "low"}));
  EXPECT_TRUE(profile->files.empty());
  const SpacePermissions& space = profile->spaces.at("x");
  EXPECT_EQ(space.access, SpaceAccess::kNone);
  EXPECT_FALSE(space.asks_for_others);
  EXPECT_TRUE(space.requires_container);
  EXPECT_THAT(space.allowed_sites, ElementsAre("a.com"));
}

TEST(AgentProfileTest, DecidesAboutSites) {
  const SpacePermissions read = Permissions(
      SpaceAccess::kRead, {"google.com", "bank.com"}, {"mail.google.com"});
  const std::vector<std::string> everywhere = {"bank.com"};
  const auto decide = [&](const char* url) {
    return DecideSite(GURL(url), read, everywhere);
  };
  EXPECT_EQ(decide("https://docs.google.com/"), SiteDecision::kAllowed);
  EXPECT_EQ(decide("https://mail.google.com/"), SiteDecision::kBlocked);
  EXPECT_EQ(decide("https://my.bank.com/"), SiteDecision::kBlocked);
  EXPECT_EQ(decide("https://other.com/"), SiteDecision::kAsk);
  for (const char* const url :
       {"", "munkin://settings", "chrome://settings", "file:///c:/a",
        "about:blank", "chrome-extension://abc/page.html", "data:text/html,a",
        "javascript:alert(1)", "view-source:https://github.com/",
        "ftp://github.com/"}) {
    EXPECT_EQ(decide(url), SiteDecision::kBlocked) << url;
  }

  const SpacePermissions only_list =
      Permissions(SpaceAccess::kRead, {"google.com"}, {}, /*asks=*/false);
  EXPECT_EQ(DecideSite(GURL("https://other.com/"), only_list, {}),
            SiteDecision::kBlocked);
  const SpacePermissions none = Permissions(SpaceAccess::kNone, {"google.com"});
  EXPECT_EQ(DecideSite(GURL("https://google.com/"), none, {}),
            SiteDecision::kBlocked);
}

TEST(AgentProfileTest, DecidesAboutTabs) {
  const GURL url("https://google.com/");
  AgentProfile profile;
  profile.spaces["work"] = Permissions(SpaceAccess::kRead, {"google.com"});
  profile.spaces["home"] = Permissions(SpaceAccess::kNone, {"google.com"});
  EXPECT_EQ(DecideTab(url, "work", profile, {}), SiteDecision::kAllowed);
  // It can't know that these are there.
  EXPECT_FALSE(DecideTab(url, "home", profile, {}));
  EXPECT_FALSE(DecideTab(url, "other", profile, {}));

  // The ones that are pinned in all the spaces.
  EXPECT_EQ(DecideTab(url, "", profile, {}), SiteDecision::kAllowed);
  profile.spaces["shop"] = Permissions(SpaceAccess::kAct, {}, {"google.com"});
  EXPECT_EQ(DecideTab(url, "", profile, {}), SiteDecision::kBlocked);
  EXPECT_FALSE(DecideTab(url, "", AgentProfile(), {}));
}

TEST(AgentProfileTest, DoesNotListTheFilesOfTheComputer) {
  base::FilePath home;
  ASSERT_TRUE(base::PathService::Get(base::DIR_HOME, &home));
  base::FilePath windows;
  ASSERT_TRUE(base::PathService::Get(base::DIR_WINDOWS, &windows));
  base::FilePath app_data;
  ASSERT_TRUE(base::PathService::Get(base::DIR_ROAMING_APP_DATA, &app_data));
  for (const base::FilePath& path :
       {home, home.DirName(), windows, windows.AppendASCII("System32"),
        app_data, app_data.DirName(), app_data.AppendASCII("Claude"),
        base::FilePath(FILE_PATH_LITERAL("C:\\")),
        base::FilePath(FILE_PATH_LITERAL("c:\\WINDOWS\\Temp")),
        base::FilePath(FILE_PATH_LITERAL("Documents")),
        home.AppendASCII("Documents\\..\\..")}) {
    EXPECT_FALSE(CanListPath(path)) << path;
  }
  EXPECT_TRUE(CanListPath(home.AppendASCII("Documents")));
  EXPECT_TRUE(CanListPath(home.AppendASCII("Documents\\id.pdf")));
  EXPECT_TRUE(CanListPath(base::FilePath(FILE_PATH_LITERAL("D:\\Photos"))));
}

}  // namespace
}  // namespace munkin
