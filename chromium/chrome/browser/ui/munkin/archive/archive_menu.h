// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_MENU_H_

#include <string>
#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "ui/base/models/image_model.h"
#include "ui/menus/simple_menu_model.h"

class BrowserWindowInterface;

namespace munkin {

class ArchiveService;
struct ArchivedItem;

// Returns the name to show for `item`.
std::u16string GetArchivedItemName(const ArchivedItem& item);

// The menu of the archive of a space. It can start with the last things in it,
// for the layouts that don't show them.
class ArchiveMenu : public ui::SimpleMenuModel,
                    public ui::SimpleMenuModel::Delegate {
 public:
  enum class Items { kShown, kHidden };

  ArchiveMenu(BrowserWindowInterface* browser,
              ArchiveService* service,
              std::string space,
              Items items);
  ~ArchiveMenu() override;

 private:
  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;
  bool IsCommandIdChecked(int command_id) const override;

  const raw_ref<BrowserWindowInterface> browser_;
  const base::WeakPtr<ArchiveService> service_;
  const std::string space_;
  // The ids of the ones that it has, in the order of their items.
  std::vector<std::string> ids_;
  ui::SimpleMenuModel limit_menu_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_MENU_H_
