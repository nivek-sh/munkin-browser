// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_file.h"

#include <optional>

#include "base/files/file_path.h"
#include "base/files/scoped_temp_dir.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

TEST(BoostFileTest, KeepsEverything) {
  SharedBoost shared = {.site = "news.example.com"};
  shared.boost.color = SK_ColorGREEN;
  shared.boost.hidden = {{.selector = "#a", .name = "Á \"b\""}};
  shared.boost.css = "a{color:red}";

  base::ScopedTempDir directory;
  ASSERT_TRUE(directory.CreateUniqueTempDir());
  const base::FilePath path = directory.GetPath().AppendASCII("a.json");
  ASSERT_TRUE(WriteBoost(path, shared));
  const std::optional<SharedBoost> read = ReadBoost(path);
  ASSERT_TRUE(read);
  EXPECT_EQ(shared.site, read->site);
  EXPECT_EQ(shared.boost, read->boost);
  EXPECT_FALSE(read->is_cut);
}

TEST(BoostFileTest, LeavesOutWhatLoadsThings) {
  const std::optional<SharedBoost> shared = BoostFromJson(
      R"({"munkin_boost": 1, "site": "example.com", "dark": true, "on": false,
          "css": "a{background:url(//spy.example)}"})");
  ASSERT_TRUE(shared);
  EXPECT_TRUE(shared->is_cut);
  EXPECT_EQ("", shared->boost.css);
  EXPECT_TRUE(shared->boost.is_dark);
  EXPECT_TRUE(shared->boost.is_on);
}

TEST(BoostFileTest, RejectsOtherFiles) {
  for (const char* const json :
       {"", "[]", "{}", R"({"site": "example.com"})", R"({"munkin_boost": 1})",
        R"({"munkin_boost": 2, "site": "example.com"})",
        R"({"munkin_boost": 1, "site": "not a site"})",
        R"({"munkin_boost": 1, "site": "example.com/path"})"}) {
    EXPECT_FALSE(BoostFromJson(json)) << json;
  }
  EXPECT_FALSE(ReadBoost(base::FilePath()));
}

}  // namespace munkin
