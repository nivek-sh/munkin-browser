// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_store.h"

#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "components/prefs/testing_pref_service.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

constexpr char kSite[] = "news.example.com";

Boost WithSize(int size) {
  Boost boost;
  boost.text_size = size;
  return boost;
}

}  // namespace

class BoostStoreTest : public testing::Test {
 protected:
  BoostStoreTest() { RegisterBoostPrefs(prefs_.registry()); }

  TestingPrefServiceSimple prefs_;
};

TEST_F(BoostStoreTest, IsForEverySpace) {
  SetBoost(prefs_, kSite, "a", WithSize(120));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "a"));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "b"));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, ""));
  EXPECT_EQ(Boost(), GetBoost(prefs_, "example.com", "a"));
  EXPECT_FALSE(HasOwnBoost(prefs_, kSite, "a"));
}

TEST_F(BoostStoreTest, SpacesCanHaveTheirOwn) {
  SetBoost(prefs_, kSite, "a", WithSize(120));
  SetHasOwnBoost(prefs_, kSite, "a", true);
  EXPECT_TRUE(HasOwnBoost(prefs_, kSite, "a"));
  EXPECT_FALSE(HasOwnBoost(prefs_, kSite, "b"));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "a"));

  SetBoost(prefs_, kSite, "a", WithSize(150));
  EXPECT_EQ(WithSize(150), GetBoost(prefs_, kSite, "a"));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "b"));

  // It has none, instead of the general one.
  SetBoost(prefs_, kSite, "a", Boost());
  EXPECT_EQ(Boost(), GetBoost(prefs_, kSite, "a"));
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "b"));

  SetHasOwnBoost(prefs_, kSite, "a", false);
  EXPECT_EQ(WithSize(120), GetBoost(prefs_, kSite, "a"));
}

TEST_F(BoostStoreTest, DoesNotKeepEmptyOnes) {
  SetBoost(prefs_, kSite, "", WithSize(120));
  SetBoost(prefs_, kSite, "", Boost());
  EXPECT_TRUE(prefs_.GetDict(kBoostsPref).empty());
  SetBoost(prefs_, kSite, "", Boost());
  EXPECT_TRUE(prefs_.GetDict(kBoostsPref).empty());
}

TEST_F(BoostStoreTest, ListsAndRemovesThem) {
  ReplaceBoost(prefs_, {.site = kSite, .space = "a", .boost = WithSize(150)});
  ReplaceBoost(prefs_, {.site = kSite, .boost = WithSize(120)});
  ReplaceBoost(prefs_, {.site = "a.example", .boost = WithSize(90)});
  const std::vector<StoredBoost> all = GetAllBoosts(prefs_);
  ASSERT_EQ(3u, all.size());
  EXPECT_EQ("a.example", all[0].site);
  EXPECT_EQ("", all[1].space);
  EXPECT_EQ("a", all[2].space);
  EXPECT_EQ(WithSize(150), all[2].boost);

  RemoveBoost(prefs_, kSite, "");
  EXPECT_EQ(Boost(), GetBoost(prefs_, kSite, "b"));
  EXPECT_EQ(WithSize(150), GetBoost(prefs_, kSite, "a"));
  RemoveBoost(prefs_, kSite, "a");
  RemoveBoost(prefs_, kSite, "a");
  EXPECT_EQ(1u, GetAllBoosts(prefs_).size());
}

}  // namespace munkin
