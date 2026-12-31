// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVE_TAB_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVE_TAB_MENU_H_

#include <memory>
#include <string>
#include <vector>

#include "components/tabs/public/tab_interface.h"

namespace ui {
class SimpleMenuModel;
}  // namespace ui

namespace munkin {

// Returns the menu to give `tabs` to an agent, or to take back the one that an
// agent has. It's null if there's nothing to do with them.
std::unique_ptr<ui::SimpleMenuModel> CreateGiveTabMenu(
    const std::vector<tabs::TabHandle>& tabs);
// The text of the item that opens it.
std::u16string GetGiveTabMenuLabel(const std::vector<tabs::TabHandle>& tabs);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_GIVE_TAB_MENU_H_
