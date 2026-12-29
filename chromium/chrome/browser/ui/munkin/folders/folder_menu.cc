// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folder_menu.h"

#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/folders/window_folders.h"
#include "chrome/browser/ui/munkin/icons/vector_icons.h"
#include "chrome/browser/ui/munkin/spaces/icon_picker.h"
#include "chrome/browser/ui/munkin/spaces/move_to_space_menu.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/generated_resources.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/tab_group.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_id.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/controls/button/label_button.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/separator.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

// Apart from the ones of Chromium's items.
enum ItemId {
  kNewSubfolder = 1000,
  kChangeIcon,
  kToggleStrip,
  kSleepTabs,
  kMoveToSpace,
  kTurnIntoSpace,
};

constexpr int kIconSize = 16;
// The ones that fit in the menu.
constexpr int kIconColumns = 7;

void CloseMenu(views::View* menu) {
  if (menu->GetWidget()) {
    menu->GetWidget()->CloseWithReason(
        views::Widget::ClosedReason::kUnspecified);
  }
}

// Closes `menu` and then runs `action`, which may open another one.
void CloseAndRun(views::View* menu,
                 base::WeakPtr<BrowserWindowInterface> browser,
                 const tab_groups::TabGroupId& group,
                 void (*action)(BrowserWindowInterface*,
                                const tab_groups::TabGroupId&)) {
  CloseMenu(menu);
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](base::WeakPtr<BrowserWindowInterface> browser,
             const tab_groups::TabGroupId& group,
             void (*action)(BrowserWindowInterface*,
                            const tab_groups::TabGroupId&)) {
            if (browser &&
                browser->GetTabStripModel()->group_model()->ContainsTabGroup(
                    group)) {
              action(browser.get(), group);
            }
          },
          browser, group, action));
}

void AddSubfolder(BrowserWindowInterface* browser,
                  const tab_groups::TabGroupId& group) {
  if (WindowFolders* const folders = WindowFolders::From(browser)) {
    folders->AddSubfolder(group);
  }
}

void SleepTabs(BrowserWindowInterface* browser,
               const tab_groups::TabGroupId& group) {
  if (WindowFolders* const folders = WindowFolders::From(browser)) {
    folders->SleepTabsOf(group);
  }
}

void ToggleStrip(BrowserWindowInterface* browser,
                 const tab_groups::TabGroupId& group) {
  Strips::Toggle(browser, group);
}

WindowSpaces* GetSpaces(BrowserWindowInterface* browser) {
  SpacesService* const service =
      SpacesServiceFactory::GetForProfile(browser->GetProfile());
  return service ? service->GetOrCreate(browser) : nullptr;
}

void TurnIntoSpace(BrowserWindowInterface* browser,
                   const tab_groups::TabGroupId& group) {
  WindowSpaces* const spaces = GetSpaces(browser);
  if (!spaces) {
    return;
  }
  TabStripModel* const model = browser->GetTabStripModel();
  std::string icon = Folders::GetIcon(group);
  if (icon.empty()) {
    std::vector<std::string> used_icons;
    for (const Space& space : spaces->service().spaces()) {
      used_icons.push_back(space.icon);
    }
    icon = GetUnusedSpaceIcon(used_icons);
  }
  const std::string space = spaces->service().Add(
      {.name = model->group_model()->GetTabGroup(group)->visual_data()->title(),
       .icon = icon});
  spaces->MoveTabsTo(space, Folders::GetTabsOf(browser, group));
  spaces->SwitchTo(space);

  // The folders inside stay as they are.
  std::vector<int> indices;
  for (int i = 0; i < model->count(); ++i) {
    if (model->GetTabGroupForTab(i) == group) {
      indices.push_back(i);
    }
  }
  if (!indices.empty()) {
    model->RemoveFromGroup(indices);
  }
}

// The spaces that a folder can go to. It closes `menu` when one is chosen.
class SpacesSubmenu : public MoveToSpaceMenu {
 public:
  SpacesSubmenu(BrowserWindowInterface* browser,
                WindowSpaces* spaces,
                const tab_groups::TabGroupId& group,
                views::View* menu)
      : MoveToSpaceMenu(browser, spaces, Folders::GetTabsOf(browser, group)),
        menu_(menu) {}

 private:
  // MoveToSpaceMenu:
  void ExecuteCommand(int command_id, int event_flags) override {
    CloseMenu(menu_);
    MoveToSpaceMenu::ExecuteCommand(command_id, event_flags);
  }

  const raw_ptr<views::View> menu_;
};

// Opens the submenu with the spaces beside its item.
class SpacesSubmenuOpener {
 public:
  SpacesSubmenuOpener(BrowserWindowInterface* browser,
                      const tab_groups::TabGroupId& group,
                      views::View* menu)
      : browser_(*browser), group_(group), menu_(*menu) {}

  void Open(const ui::Event& event) {
    WindowSpaces* const spaces = GetSpaces(&browser_.get());
    if (!spaces) {
      return;
    }
    runner_.reset();
    submenu_ = std::make_unique<SpacesSubmenu>(&browser_.get(), spaces, group_,
                                               &menu_.get());
    runner_ = std::make_unique<views::MenuRunner>(
        submenu_.get(), views::MenuRunner::HAS_MNEMONICS);
    runner_->RunMenuAt(
        menu_->GetWidget(), nullptr,
        menu_->GetViewByID(kMoveToSpace)->GetAnchorBoundsInScreen(),
        views::MenuAnchorPosition::kBubbleRight,
        event.IsKeyEvent() ? ui::mojom::MenuSourceType::kKeyboard
                           : ui::mojom::MenuSourceType::kMouse);
  }

 private:
  const raw_ref<BrowserWindowInterface> browser_;
  const tab_groups::TabGroupId group_;
  const raw_ref<views::View> menu_;
  std::unique_ptr<SpacesSubmenu> submenu_;
  std::unique_ptr<views::MenuRunner> runner_;
};

}  // namespace

std::vector<views::LabelButton*> AddFolderMenuItems(
    BrowserWindowInterface* browser,
    const tab_groups::TabGroupId& group,
    views::View* menu,
    const CreateMenuItemCallback& create_item,
    std::unique_ptr<views::Separator> separator) {
  WindowFolders* const folders = WindowFolders::From(browser);
  if (!folders) {
    return {};
  }
  std::vector<views::LabelButton*> items;
  const auto add_item = [&](int id, int name, const gfx::VectorIcon& icon,
                            views::Button::PressedCallback callback) {
    items.push_back(menu->AddChildView(create_item.Run(
        id, l10n_util::GetStringUTF16(name), std::move(callback),
        ui::ImageModel::FromVectorIcon(icon, ui::kColorMenuIcon, kIconSize),
        std::u16string())));
    return items.back();
  };
  const auto run = [&](void (*action)(BrowserWindowInterface*,
                                      const tab_groups::TabGroupId&)) {
    return base::BindRepeating(&CloseAndRun, base::Unretained(menu),
                               browser->GetWeakPtr(), group, action);
  };

  if (folders->CanAddSubfolder(group)) {
    add_item(kNewSubfolder, IDS_MUNKIN_FOLDERS_NEW_SUBFOLDER,
             vector_icons::kFolderFlippableIcon, run(&AddSubfolder));
  }

  auto picker = std::make_unique<IconPicker>(
      Folders::GetIcon(group),
      base::BindRepeating(
          [](base::WeakPtr<BrowserWindowInterface> browser,
             const tab_groups::TabGroupId& group, std::string_view icon) {
            WindowFolders* const folders =
                browser ? WindowFolders::From(browser.get()) : nullptr;
            if (folders) {
              folders->SetIcon(group, std::string(icon));
            }
          },
          browser->GetWeakPtr(), group),
      kIconColumns,
      SpaceIcon{"", raw_ref(vector_icons::kFolderFlippableIcon),
                IDS_MUNKIN_FOLDERS_ICON_FOLDER});
  picker->SetVisible(false);
  picker->SetProperty(views::kMarginsKey, gfx::Insets::VH(4, 8));
  add_item(kChangeIcon, IDS_MUNKIN_FOLDERS_CHANGE_ICON, vector_icons::kEditIcon,
           base::BindRepeating(
               [](views::View* picker) {
                 picker->SetVisible(!picker->GetVisible());
               },
               base::Unretained(picker.get())));
  menu->AddChildView(std::move(picker));

  menu->AddChildView(std::move(separator));
  if (Strips::AreEnabled(browser)) {
    add_item(
        kToggleStrip,
        Folders::IsStrip(group) ? IDS_MUNKIN_STRIP_STOP : IDS_MUNKIN_STRIP_SHOW,
        kStripIcon, run(&ToggleStrip));
  }
  if (Folders::IsShownIn(browser)) {
    add_item(kSleepTabs, IDS_MUNKIN_FOLDERS_SLEEP_TABS, kBedtimeIcon,
             run(&SleepTabs));
  }
  if (GetSpaces(browser)) {
    add_item(
        kMoveToSpace, IDS_MUNKIN_FOLDERS_MOVE_TO_SPACE,
        vector_icons::kArrowRightAltIcon,
        base::BindRepeating(&SpacesSubmenuOpener::Open,
                            base::Owned(std::make_unique<SpacesSubmenuOpener>(
                                browser, group, menu))));
    add_item(kTurnIntoSpace, IDS_MUNKIN_FOLDERS_TURN_INTO_SPACE,
             vector_icons::kHomeIcon, run(&TurnIntoSpace));
  }
  return items;
}

}  // namespace munkin
