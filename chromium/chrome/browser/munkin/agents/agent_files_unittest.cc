// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_files.h"

#include <algorithm>
#include <string>
#include <vector>

#include "base/files/file_util.h"
#include "base/files/scoped_temp_dir.h"
#include "base/strings/strcat.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using ::testing::IsEmpty;
using ::testing::UnorderedElementsAre;

// Agents can't have what's in the folder for temporary files.
class AgentFilesTest : public testing::Test {
 protected:
  void SetUp() override {
    base::FilePath here;
    ASSERT_TRUE(base::GetCurrentDirectory(&here));
    ASSERT_TRUE(directory_.CreateUniqueTempDirUnderPath(here));
    ASSERT_TRUE(base::NormalizeFilePath(directory_.GetPath(), &root_));
    allowed_ = root_.AppendASCII("Allowed");
    Write(allowed_.AppendASCII("a.txt"));
    Write(allowed_.AppendASCII("inside").AppendASCII("b.txt"));
    Write(root_.AppendASCII("secret.txt"));
    Write(root_.AppendASCII("Allowed 2").AppendASCII("c.txt"));
  }

  static void Write(const base::FilePath& path) {
    ASSERT_TRUE(base::CreateDirectory(path.DirName()));
    ASSERT_TRUE(base::WriteFile(path, "text"));
  }

  static std::vector<std::string> GetNames(
      const std::vector<base::FilePath>& allowed,
      const base::FilePath& folder = {}) {
    std::vector<std::string> names;
    for (const AgentFile& file : ListAgentFiles(allowed, folder)) {
      names.push_back(file.name.AsUTF8Unsafe());
    }
    return names;
  }

  base::ScopedTempDir directory_;
  base::FilePath root_;
  base::FilePath allowed_;
};

TEST_F(AgentFilesTest, ListsWhatIsAllowed) {
  EXPECT_THAT(GetNames({allowed_}),
              UnorderedElementsAre("Allowed\\a.txt", "Allowed\\inside\\b.txt"));
  EXPECT_THAT(GetNames({root_.AppendASCII("secret.txt")}),
              UnorderedElementsAre("secret.txt"));
  EXPECT_THAT(GetNames({allowed_},
                       base::FilePath(FILE_PATH_LITERAL("Allowed\\inside"))),
              UnorderedElementsAre("Allowed\\inside\\b.txt"));
  EXPECT_THAT(GetNames({root_.AppendASCII("nothing")}), IsEmpty());
  EXPECT_THAT(GetNames({}), IsEmpty());
}

TEST_F(AgentFilesTest, KnowsWhatIsAllowed) {
  const auto is_allowed = [&](const base::FilePath& path) {
    const std::optional<AgentFile> file = FindAgentFile(path);
    return file && IsFileAllowed(*file, {allowed_});
  };
  EXPECT_TRUE(is_allowed(allowed_.AppendASCII("a.txt")));
  EXPECT_TRUE(is_allowed(allowed_.AppendASCII("inside").AppendASCII("b.txt")));
  EXPECT_FALSE(is_allowed(root_.AppendASCII("secret.txt")));
  // It only starts the same.
  EXPECT_FALSE(is_allowed(root_.AppendASCII("Allowed 2").AppendASCII("c.txt")));
  EXPECT_FALSE(is_allowed(allowed_));
  EXPECT_FALSE(
      is_allowed(allowed_.AppendASCII("..").AppendASCII("secret.txt")));
}

TEST_F(AgentFilesTest, LinksDoNotLeadOut) {
  // Windows lets anybody make these, unlike the others.
  const base::FilePath link = allowed_.AppendASCII("hard.txt");
  const base::FilePath folder = allowed_.AppendASCII("link");
  const std::wstring command =
      base::StrCat({L"cmd /c mklink /j \"", folder.value(), L"\" \"",
                    root_.AppendASCII("Allowed 2").value(), L"\" >nul"});
  ASSERT_EQ(_wsystem(command.c_str()), 0);
  const base::FilePath linked = folder.AppendASCII("c.txt");
  ASSERT_TRUE(base::PathExists(linked));
  EXPECT_THAT(GetNames({allowed_}),
              UnorderedElementsAre("Allowed\\a.txt", "Allowed\\inside\\b.txt"));
  const std::optional<AgentFile> file = FindAgentFile(linked);
  ASSERT_TRUE(file);
  EXPECT_EQ(file->path, root_.AppendASCII("Allowed 2").AppendASCII("c.txt"));
  EXPECT_FALSE(IsFileAllowed(*file, {allowed_}));
  ASSERT_TRUE(base::DeleteFile(folder));
}

TEST_F(AgentFilesTest, KnowsWhatIsPrivate) {
  EXPECT_FALSE(IsPrivateFile(
      base::FilePath(FILE_PATH_LITERAL("C:\\work\\a.b\\photo.png"))));
  for (const auto* const path :
       {FILE_PATH_LITERAL("C:\\Users\\a\\.ssh\\id_rsa"),
        FILE_PATH_LITERAL("C:\\work\\.env"),
        FILE_PATH_LITERAL("C:\\Windows\\win.ini")}) {
    EXPECT_TRUE(IsPrivateFile(base::FilePath(path))) << path;
  }
}

TEST_F(AgentFilesTest, OnlyParsesPathsOfThisComputer) {
  EXPECT_EQ(ParseAgentPath("C:/Users/a.txt").value(), L"C:\\Users\\a.txt");
  for (const char* const text :
       {"", "a.txt", "Allowed\\a.txt", "\\\\computer\\folder\\a.txt",
        "//computer/folder/a.txt", "\\\\?\\C:\\a.txt", "\\\\.\\pipe\\a",
        "C:a.txt", "C:\\a.txt:other", "C:\\Allowed\\..\\a.txt",
        "file:///C:/a.txt"}) {
    EXPECT_TRUE(ParseAgentPath(text).empty()) << text;
  }
}

}  // namespace
}  // namespace munkin
