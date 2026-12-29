// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_MENU_H_

#include <string>
#include <vector>

#include "base/memory/raw_ref.h"
#include "ui/menus/simple_menu_model.h"

namespace munkin {

class SpacesService;

// The submenu of a tab's menu to choose the space where a site always opens.
// The one that it has is checked, and choosing it again removes it.
class SiteMenu : public ui::SimpleMenuModel,
                 public ui::SimpleMenuModel::Delegate {
 public:
  SiteMenu(SpacesService* service, const std::string& site);
  ~SiteMenu() override;

 private:
  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;
  bool IsCommandIdChecked(int command_id) const override;

  bool HasSite(const std::string& space) const;

  const raw_ref<SpacesService> service_;
  const std::string site_;
  // The ids of the spaces, in the order of their items.
  std::vector<std::string> space_ids_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_MENU_H_
