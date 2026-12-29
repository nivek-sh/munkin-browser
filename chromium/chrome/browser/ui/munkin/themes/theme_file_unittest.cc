// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_file.h"

#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

Theme MakeTheme() {
  Theme theme;
  theme.colors = {SK_ColorRED, SK_ColorBLUE};
  theme.angle = 45;
  theme.grain = 0.25;
  theme.mode = Theme::Mode::kDark;
  return theme;
}

}  // namespace

TEST(ThemeFileTest, KeepsEverything) {
  base::ScopedTempDir directory;
  ASSERT_TRUE(directory.CreateUniqueTempDir());
  const base::FilePath path = directory.GetPath().AppendASCII("theme.json");
  ASSERT_TRUE(WriteTheme(path, MakeTheme()));
  EXPECT_EQ(MakeTheme(), ReadTheme(path));
}

TEST(ThemeFileTest, RejectsOtherFiles) {
  EXPECT_FALSE(ThemeFromJson(""));
  EXPECT_FALSE(ThemeFromJson("[]"));
  EXPECT_FALSE(ThemeFromJson(R"({"munkin_theme": 1})"));
  EXPECT_FALSE(ThemeFromJson(R"({"colors": ["#FFFFFF"]})"));
  EXPECT_FALSE(ThemeFromJson(R"({"munkin_theme": 2, "colors": ["#FFFFFF"]})"));
  EXPECT_TRUE(ThemeFromJson(R"({"munkin_theme": 1, "colors": ["#FFFFFF"]})"));
}

TEST(ThemeFileTest, RejectsHugeFiles) {
  base::ScopedTempDir directory;
  ASSERT_TRUE(directory.CreateUniqueTempDir());
  const base::FilePath path = directory.GetPath().AppendASCII("theme.json");
  ASSERT_TRUE(base::WriteFile(
      path, ThemeToJson(MakeTheme()) + std::string(100 * 1024, ' ')));
  EXPECT_FALSE(ReadTheme(path));
}

TEST(ThemeFileTest, RejectsWhatIsMissing) {
  EXPECT_FALSE(ReadTheme(base::FilePath(FILE_PATH_LITERAL("missing.json"))));
}

}  // namespace munkin
