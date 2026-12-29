// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_STORE_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_STORE_H_

#include <optional>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/sessions/saved_session.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "url/gurl.h"

namespace munkin {

// What there is to tell about something archived without opening it.
struct ArchivedItem {
  // What goes in and out of the archive at once.
  enum class Type { kTab, kGroup, kSplit };

  ArchivedItem();
  ArchivedItem(const ArchivedItem&);
  ArchivedItem(ArchivedItem&&);
  ArchivedItem& operator=(const ArchivedItem&);
  ArchivedItem& operator=(ArchivedItem&&);
  ~ArchivedItem();

  std::string id;
  Type type = Type::kTab;
  base::Time archived;
  base::Time last_used;
  // The id of the space that it's from, or an empty string if there are no
  // spaces.
  std::string space;
  // The title of the page, the ones of both, or the name of the group.
  std::u16string title;
  // The address of the first tab.
  GURL url;
  int tabs = 1;
  // It has twice the size that it's shown with. It's null if the page didn't
  // have one.
  SkBitmap icon;
};

// The files of the archive of a profile. It blocks, so it lives on a sequence
// of its own.
//
// Each item is a JSON file, written so that a crash never leaves half of it,
// and nothing deletes them but Delete().
class ArchiveStore {
 public:
  explicit ArchiveStore(const base::FilePath& directory);
  ArchiveStore(const ArchiveStore&) = delete;
  ArchiveStore& operator=(const ArchiveStore&) = delete;
  ~ArchiveStore();

  // Returns the items from the newest.
  std::vector<ArchivedItem> List();

  // Returns whether it's on the disk, so that the tabs can be closed.
  bool Write(const ArchivedItem& item, SavedWindow window);

  std::optional<SavedWindow> Read(const std::string& id);
  void Delete(const std::string& id);
  void SetSpace(const std::string& id, const std::string& space);

 private:
  base::FilePath GetPath(const std::string& id) const;

  const base::FilePath directory_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_STORE_H_
