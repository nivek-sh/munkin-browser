// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/sessions/session_store.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <iterator>
#include <tuple>
#include <utility>

#include "base/containers/span.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/utf_string_conversions.h"
#include "base/uuid.h"

namespace munkin {

namespace {

constexpr base::FilePath::CharType kSavedDirectory[] =
    FILE_PATH_LITERAL("Saved");
constexpr base::FilePath::CharType kCopiesDirectory[] =
    FILE_PATH_LITERAL("Automatic");
constexpr base::FilePath::CharType kExtension[] = FILE_PATH_LITERAL(".json");
constexpr base::FilePath::CharType kPattern[] = FILE_PATH_LITERAL("*.json");

// Far more than what thousands of tabs need.
constexpr size_t kMaxFileSize = 256 * 1024 * 1024;

constexpr size_t kLastCopies = 5;
constexpr base::TimeDelta kHourlyCopies = base::Days(1);
constexpr base::TimeDelta kDailyCopies = base::Days(14);

// The name of an automatic copy says when it was made and what's in it, so that
// showing the list doesn't need to read them all: <time>-<windows>-<tabs>.json
base::FilePath GetCopyName(const SavedSession& session, base::Time time) {
  return base::FilePath::FromASCII(
             base::StrCat(
                 {base::NumberToString(time.InMillisecondsSinceUnixEpoch()),
                  "-", base::NumberToString(session.windows.size()), "-",
                  base::NumberToString(session.GetTabCount())}))
      .AddExtension(kExtension);
}

std::optional<SessionInfo> ParseCopyName(const base::FilePath& path) {
  const std::string name = path.BaseName().RemoveExtension().MaybeAsASCII();
  const std::vector<std::string_view> parts = base::SplitStringPiece(
      name, "-", base::KEEP_WHITESPACE, base::SPLIT_WANT_ALL);
  int64_t time = 0;
  SessionInfo info = {.path = path, .is_automatic = true};
  if (parts.size() != 3 || !base::StringToInt64(parts[0], &time) ||
      !base::StringToInt(parts[1], &info.windows) ||
      !base::StringToInt(parts[2], &info.tabs)) {
    return std::nullopt;
  }
  info.time = base::Time::FromMillisecondsSinceUnixEpoch(time);
  return info;
}

SessionInfo Describe(const base::FilePath& path, const SavedSession& session) {
  return {.path = path,
          .name = session.name,
          .time = session.time,
          .windows = static_cast<int>(session.windows.size()),
          .tabs = session.GetTabCount()};
}

std::optional<SavedSession> ReadSession(const base::FilePath& path,
                                        SessionFileUse use) {
  std::string json;
  if (!base::ReadFileToStringWithMaxSize(path, &json, kMaxFileSize)) {
    return std::nullopt;
  }
  return SessionFromJson(json, use);
}

// Returns how many of the items up to `last` aren't removed.
template <typename Item, typename IsRemoved>
size_t CountUpTo(const std::vector<Item>& items,
                 size_t last,
                 IsRemoved is_removed) {
  return std::ranges::count_if(
      base::span(items).first(std::min(last + 1, items.size())),
      std::not_fn(is_removed));
}

}  // namespace

SessionStore::SessionStore(const base::FilePath& directory)
    : saved_directory_(directory.Append(kSavedDirectory)),
      copies_directory_(directory.Append(kCopiesDirectory)) {}

SessionStore::~SessionStore() = default;

std::vector<SessionInfo> SessionStore::List() {
  std::map<base::FilePath, SessionInfo> saved;
  base::FileEnumerator files(saved_directory_, /*recursive=*/false,
                             base::FileEnumerator::FILES, kPattern);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    if (const auto known = saved_.find(path); known != saved_.end()) {
      saved.insert(*known);
    } else if (const std::optional<SavedSession> session = Read(path)) {
      saved[path] = Describe(path, *session);
    }
  }
  saved_ = std::move(saved);

  std::vector<SessionInfo> list;
  for (const auto& [path, info] : saved_) {
    list.push_back(info);
  }
  std::ranges::sort(list, [](const SessionInfo& a, const SessionInfo& b) {
    return std::tie(a.name, b.time) < std::tie(b.name, a.time);
  });
  std::ranges::move(ListCopies(), std::back_inserter(list));
  return list;
}

std::optional<SavedSession> SessionStore::Read(const base::FilePath& path) {
  std::optional<SavedSession> session =
      ReadSession(path, SessionFileUse::kProfile);
  if (session && session->windows.empty()) {
    return std::nullopt;
  }
  return session;
}

bool SessionStore::Save(SavedSession session) {
  return Add(std::move(session)).has_value();
}

bool SessionStore::Replace(const base::FilePath& path, SavedSession session) {
  const std::optional<SavedSession> old = Read(path);
  if (!old || session.windows.empty()) {
    return false;
  }
  session.name = old->name;
  session.time = base::Time::Now();
  return Write(path, session);
}

bool SessionStore::Rename(const base::FilePath& path,
                          const std::u16string& name) {
  std::optional<SavedSession> session = Read(path);
  if (!session) {
    return false;
  }
  session->name = name;
  return Write(path, *session);
}

bool SessionStore::Delete(const base::FilePath& path) {
  saved_.erase(path);
  return base::DeleteFile(path);
}

bool SessionStore::Export(const base::FilePath& path,
                          const base::FilePath& target) {
  std::optional<SavedSession> session = Read(path);
  if (session) {
    // What can't be imported isn't worth taking out, like local files.
    session = SessionFromJson(SessionToJson(*session, SessionFileUse::kOutside),
                              SessionFileUse::kOutside);
  }
  return session && !session->windows.empty() &&
         base::ImportantFileWriter::WriteFileAtomically(
             target, SessionToJson(*session, SessionFileUse::kOutside));
}

std::optional<SessionInfo> SessionStore::Import(const base::FilePath& source) {
  std::optional<SavedSession> session =
      ReadSession(source, SessionFileUse::kOutside);
  if (!session) {
    return std::nullopt;
  }
  if (session->name.empty()) {
    session->name = source.BaseName().RemoveExtension().LossyDisplayName();
  }
  const std::optional<base::FilePath> path = Add(*std::move(session));
  return path ? std::make_optional(saved_[*path]) : std::nullopt;
}

void SessionStore::SaveCopy(SavedSession session) {
  // It doesn't have a time inside, so it only changes with the tabs.
  std::string json = SessionToJson(session, SessionFileUse::kProfile);
  const base::Time now = base::Time::Now();
  if (json == last_copy_ || !WriteCopy(session, now, json)) {
    return;
  }
  last_copy_ = std::move(json);
  for (const SessionInfo& old : ChooseOldCopies(ListCopies(), now)) {
    base::DeleteFile(old.path);
  }
}

void SessionStore::DeleteCopiesSince(base::Time time) {
  for (const SessionInfo& copy : ListCopies()) {
    if (copy.time >= time) {
      base::DeleteFile(copy.path);
    }
  }
  last_copy_.clear();
}

void SessionStore::RemoveFromCopies(const std::set<GURL>& urls) {
  for (const SessionInfo& copy : ListCopies()) {
    std::optional<SavedSession> session = Read(copy.path);
    if (!session) {
      continue;
    }
    bool changed = false;
    for (SavedWindow& window : session->windows) {
      for (SavedTab& tab : window.tabs) {
        const auto is_removed = [&](const SavedPage& page) {
          return urls.contains(page.url);
        };
        // It goes to the page before the removed one, if there's one.
        const size_t left = CountUpTo(tab.pages, tab.page, is_removed);
        if (std::erase_if(tab.pages, is_removed) > 0) {
          changed = true;
          tab.page = left > 0 ? left - 1 : 0;
        }
      }
      const auto is_empty = [](const SavedTab& tab) {
        return tab.pages.empty();
      };
      const size_t left = CountUpTo(window.tabs, window.active_tab, is_empty);
      std::erase_if(window.tabs, is_empty);
      window.active_tab = left > 0 ? left - 1 : 0;
    }
    if (changed) {
      std::erase_if(session->windows, [](const SavedWindow& window) {
        return window.tabs.empty();
      });
      // The name says how many tabs there are.
      base::DeleteFile(copy.path);
      if (!session->windows.empty()) {
        WriteCopy(*session, copy.time,
                  SessionToJson(*session, SessionFileUse::kProfile));
      }
    }
  }
  last_copy_.clear();
}

// static
std::vector<SessionInfo> SessionStore::ChooseOldCopies(
    const std::vector<SessionInfo>& copies,
    base::Time now) {
  std::set<base::FilePath> kept;
  std::map<int, const SessionInfo*> hours;
  std::map<base::Time, const SessionInfo*> days;
  const auto keep_fullest = [](auto& periods, const auto& period,
                               const SessionInfo& copy) {
    const SessionInfo*& fullest = periods[period];
    if (!fullest || copy.tabs > fullest->tabs) {
      fullest = &copy;
    }
  };
  for (const SessionInfo& copy : copies) {
    if (kept.size() < kLastCopies) {
      kept.insert(copy.path);
    }
    const base::TimeDelta age = now - copy.time;
    if (age < kHourlyCopies) {
      keep_fullest(hours, (copy.time - base::Time()).InHours(), copy);
    }
    if (age < kDailyCopies) {
      keep_fullest(days, copy.time.LocalMidnight(), copy);
    }
  }
  for (const auto& [hour, copy] : hours) {
    kept.insert(copy->path);
  }
  for (const auto& [day, copy] : days) {
    kept.insert(copy->path);
  }

  std::vector<SessionInfo> old;
  std::ranges::copy_if(
      copies, std::back_inserter(old),
      [&](const SessionInfo& copy) { return !kept.contains(copy.path); });
  return old;
}

std::vector<SessionInfo> SessionStore::ListCopies() const {
  std::vector<SessionInfo> copies;
  base::FileEnumerator files(copies_directory_, /*recursive=*/false,
                             base::FileEnumerator::FILES, kPattern);
  for (base::FilePath path = files.Next(); !path.empty(); path = files.Next()) {
    if (const std::optional<SessionInfo> copy = ParseCopyName(path)) {
      copies.push_back(*copy);
    }
  }
  std::ranges::sort(copies, std::ranges::greater(), &SessionInfo::time);
  return copies;
}

bool SessionStore::WriteCopy(const SavedSession& session,
                             base::Time time,
                             std::string_view json) {
  return base::CreateDirectory(copies_directory_) &&
         base::ImportantFileWriter::WriteFileAtomically(
             copies_directory_.Append(GetCopyName(session, time)), json);
}

std::optional<base::FilePath> SessionStore::Add(SavedSession session) {
  const base::FilePath path =
      saved_directory_
          .AppendASCII(base::Uuid::GenerateRandomV4().AsLowercaseString())
          .AddExtension(kExtension);
  session.time = base::Time::Now();
  if (session.windows.empty() || !Write(path, session)) {
    return std::nullopt;
  }
  return path;
}

bool SessionStore::Write(const base::FilePath& path,
                         const SavedSession& session) {
  if (!base::CreateDirectory(path.DirName()) ||
      !base::ImportantFileWriter::WriteFileAtomically(
          path, SessionToJson(session, SessionFileUse::kProfile))) {
    return false;
  }
  saved_[path] = Describe(path, session);
  return true;
}

}  // namespace munkin
