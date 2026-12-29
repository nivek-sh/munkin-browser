// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_STORE_H_
#define CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_STORE_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/sessions/saved_session.h"
#include "url/gurl.h"

namespace munkin {

// What there is to tell about a saved session without opening it.
struct SessionInfo {
  base::FilePath path;
  // Only the ones that someone saved have a name.
  bool is_automatic = false;
  std::u16string name;
  base::Time time;
  int windows = 0;
  int tabs = 0;
};

// The files of the sessions of a profile. It blocks, so it lives on a sequence
// of its own.
//
// Each session is a JSON file, written so that a crash never leaves half of it.
// There are two folders: one for the ones that someone saves, which only go
// away when they're deleted, and one for the automatic copies, where the old
// ones make room for the new ones.
class SessionStore {
 public:
  explicit SessionStore(const base::FilePath& directory);
  SessionStore(const SessionStore&) = delete;
  SessionStore& operator=(const SessionStore&) = delete;
  ~SessionStore();

  // Returns the sessions with a name, by name, and then the automatic copies,
  // from the newest.
  std::vector<SessionInfo> List();

  std::optional<SavedSession> Read(const base::FilePath& path);

  // These return whether it worked.
  bool Save(SavedSession session);
  // Keeps the name.
  bool Replace(const base::FilePath& path, SavedSession session);
  bool Rename(const base::FilePath& path, const std::u16string& name);
  bool Delete(const base::FilePath& path);
  bool Export(const base::FilePath& path, const base::FilePath& target);

  // Returns the new session, with the name of the file if it doesn't have one.
  std::optional<SessionInfo> Import(const base::FilePath& source);

  // Does nothing if it's the same as the last copy.
  void SaveCopy(SavedSession session);

  // These clear the automatic copies when the history is cleared: the ones made
  // since `time`, or only the pages in `urls`.
  void DeleteCopiesSince(base::Time time);
  void RemoveFromCopies(const std::set<GURL>& urls);

  // Returns the copies to delete out of `copies`, which are sorted from the
  // newest. It keeps the last ones, and then the one with the most tabs of each
  // hour and of each day, so that the copies made after losing the tabs don't
  // push out the ones that still have them.
  static std::vector<SessionInfo> ChooseOldCopies(
      const std::vector<SessionInfo>& copies,
      base::Time now);

 private:
  std::vector<SessionInfo> ListCopies() const;
  bool WriteCopy(const SavedSession& session,
                 base::Time time,
                 std::string_view json);
  // Adds a session with a name, and returns where it is.
  std::optional<base::FilePath> Add(SavedSession session);
  bool Write(const base::FilePath& path, const SavedSession& session);

  const base::FilePath saved_directory_;
  const base::FilePath copies_directory_;
  // What List() has already read of the sessions with a name.
  std::map<base::FilePath, SessionInfo> saved_;
  std::string last_copy_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSION_STORE_H_
