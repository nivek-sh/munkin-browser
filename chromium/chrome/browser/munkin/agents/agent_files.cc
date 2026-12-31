// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_files.h"

#include <windows.h>

#include <algorithm>
#include <utility>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/strings/string_util.h"
#include "chrome/browser/munkin/agents/agent_profile.h"

namespace munkin {

namespace {

// More than these don't help anybody to choose.
constexpr size_t kMaxFiles = 300;
// To stop in folders that have a disk inside.
constexpr int kMaxSeen = 20'000;

std::optional<base::FilePath> GetRealPath(const base::FilePath& path) {
  base::FilePath real;
  return base::NormalizeFilePath(path, &real) ? std::make_optional(real)
                                              : std::nullopt;
}

// Whether it's of this computer: like C:\, and not like \\computer\folder.
bool IsLocal(const base::FilePath& path) {
  const base::FilePath::StringType& value = path.value();
  return value.size() > 3 && base::IsAsciiAlpha(value[0]) && value[1] == ':' &&
         (value[2] == '\\' || value[2] == '/') &&
         // The rest would be another part of the same file.
         value.find(':', 2) == base::FilePath::StringType::npos;
}

// Not what people think of as a file of theirs.
bool IsOdd(const base::FileEnumerator::FileInfo& info) {
  constexpr DWORD kOddAttributes =
      FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_OFFLINE;
  return (info.find_data().dwFileAttributes & kOddAttributes) ||
         info.GetName().MatchesExtension(FILE_PATH_LITERAL(".lnk")) ||
         info.GetName().MatchesExtension(FILE_PATH_LITERAL(".url"));
}

}  // namespace

std::vector<AgentFile> ListAgentFiles(
    const std::vector<base::FilePath>& allowed,
    const base::FilePath& folder) {
  std::vector<AgentFile> files;
  const auto add = [&](AgentFile file) {
    if (files.size() < kMaxFiles &&
        (folder.empty() || folder.IsParent(file.name))) {
      files.push_back(std::move(file));
    }
  };
  int seen = 0;
  for (const base::FilePath& each : allowed) {
    const std::optional<base::FilePath> root = GetRealPath(each);
    if (!root || !CanListPath(*root)) {
      continue;
    }
    if (!base::DirectoryExists(*root)) {
      if (std::optional<AgentFile> file = FindAgentFile(*root)) {
        file->name = each.BaseName();
        add(*std::move(file));
      }
      continue;
    }
    base::FileEnumerator enumerator(*root, /*recursive=*/true,
                                    base::FileEnumerator::FILES);
    for (base::FilePath path = enumerator.Next();
         !path.empty() && files.size() < kMaxFiles && ++seen < kMaxSeen;
         path = enumerator.Next()) {
      const base::FileEnumerator::FileInfo info = enumerator.GetInfo();
      const std::optional<base::FilePath> real =
          IsOdd(info) ? std::nullopt : GetRealPath(path);
      base::FilePath name = each.BaseName();
      if (real && IsPathInside(*root, *real) &&
          root->AppendRelativePath(path, &name)) {
        add({.path = *real,
             .name = std::move(name),
             .size = info.GetSize(),
             .modified = info.GetLastModifiedTime()});
      }
    }
  }
  std::ranges::sort(files, std::ranges::greater(), &AgentFile::modified);
  return files;
}

std::optional<AgentFile> FindAgentFile(const base::FilePath& path) {
  if (!IsLocal(path) || path.ReferencesParent()) {
    return std::nullopt;
  }
  const std::optional<base::FilePath> real = GetRealPath(path);
  base::File::Info info;
  if (!real || !base::GetFileInfo(*real, &info) || info.is_directory) {
    return std::nullopt;
  }
  return AgentFile{.path = *real,
                   .name = real->BaseName(),
                   .size = info.size,
                   .modified = info.last_modified};
}

bool IsFileAllowed(const AgentFile& file,
                   const std::vector<base::FilePath>& allowed) {
  return std::ranges::any_of(allowed, [&](const base::FilePath& each) {
    const std::optional<base::FilePath> root = GetRealPath(each);
    return root && CanListPath(*root) && IsPathInside(*root, file.path);
  });
}

bool IsPrivateFile(const base::FilePath& path) {
  return !CanListPath(path) ||
         std::ranges::any_of(path.GetComponents(),
                             [](const base::FilePath::StringType& part) {
                               return part.starts_with(FILE_PATH_LITERAL('.'));
                             });
}

base::FilePath ParseAgentPath(std::string_view text) {
  const base::FilePath path =
      base::FilePath::FromUTF8Unsafe(text).NormalizePathSeparators();
  return IsLocal(path) && !path.ReferencesParent() ? path : base::FilePath();
}

}  // namespace munkin
