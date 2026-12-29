// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_MENU_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_MENU_H_

#include <memory>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "components/tab_groups/tab_group_id.h"
#include "ui/base/models/image_model.h"
#include "ui/views/controls/button/button.h"

class BrowserWindowInterface;

namespace views {
class LabelButton;
class Separator;
class View;
}  // namespace views

namespace munkin {

// Makes an item like the other ones of the menu.
using CreateMenuItemCallback =
    base::RepeatingCallback<std::unique_ptr<views::LabelButton>(
        int id,
        const std::u16string& name,
        views::Button::PressedCallback callback,
        const ui::ImageModel& icon,
        const std::u16string& accelerator_text)>;

// Adds to `menu`, which is the bubble to edit `group`, what a folder can do
// apart from what any tab group does. Returns its items.
std::vector<views::LabelButton*> AddFolderMenuItems(
    BrowserWindowInterface* browser,
    const tab_groups::TabGroupId& group,
    views::View* menu,
    const CreateMenuItemCallback& create_item,
    std::unique_ptr<views::Separator> separator);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_MENU_H_
