// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/spaces_menu.h"

#include <utility>

#include "base/i18n/rtl.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/munkin/archive/tab_archive.h"
#include "chrome/browser/ui/munkin/spaces/space_commands.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/munkin/themes/theme_commands.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/views/vector_icons.h"

namespace munkin {

namespace {

enum Command {
  kNew,
  kEdit,
  kTheme,
  kMoveBack,
  kMoveForward,
  kDelete,
  kArchive,
  kFirstSpace
};

}  // namespace

SpacesMenu::SpacesMenu(BrowserWindowInterface* browser,
                       WindowSpaces* spaces,
                       std::string space,
                       Order order)
    : ui::SimpleMenuModel(this),
      browser_(*browser),
      spaces_(spaces->GetWeakPtr()),
      space_(std::move(space)) {
  if (order == Order::kMenu) {
    AddSpaces(*spaces);
    AddSeparator(ui::NORMAL_SEPARATOR);
  }
  AddItemWithStringId(kNew, IDS_MUNKIN_SPACES_NEW);
  AddSeparator(ui::NORMAL_SEPARATOR);
  AddItemWithStringId(kEdit, IDS_MUNKIN_SPACES_EDIT);
  AddItemWithStringId(kTheme, IDS_MUNKIN_THEMES_EDIT);
  int back = IDS_MUNKIN_SPACES_MOVE_UP;
  int forward = IDS_MUNKIN_SPACES_MOVE_DOWN;
  if (order == Order::kRow) {
    back = IDS_MUNKIN_SPACES_MOVE_LEFT;
    forward = IDS_MUNKIN_SPACES_MOVE_RIGHT;
    if (base::i18n::IsRTL()) {
      std::swap(back, forward);
    }
  }
  AddItemWithStringId(kMoveBack, back);
  AddItemWithStringId(kMoveForward, forward);
  AddItemWithStringId(kDelete, IDS_MUNKIN_SPACES_DELETE);
  archive_menu_ = TabArchive::CreateMenu(browser, space_);
  if (archive_menu_) {
    AddSeparator(ui::NORMAL_SEPARATOR);
    AddSubMenuWithStringId(kArchive, IDS_MUNKIN_ARCHIVE_TITLE,
                           archive_menu_.get());
  }
}

SpacesMenu::~SpacesMenu() = default;

void SpacesMenu::ExecuteCommand(int command_id, int event_flags) {
  if (!spaces_) {
    return;
  }
  switch (command_id) {
    case kNew:
      spaces_->ShowNewSpaceEditor();
      break;
    case kEdit:
      spaces_->ShowSpaceEditor(space_);
      break;
    case kTheme:
      // The window shows what it looks like.
      spaces_->SwitchTo(space_);
      chrome::ExecuteCommand(&browser_.get(), kEditThemeCommand);
      break;
    case kMoveBack:
      spaces_->service().Move(space_, -1);
      break;
    case kMoveForward:
      spaces_->service().Move(space_, 1);
      break;
    case kDelete:
      spaces_->service().Remove(space_);
      break;
    default:
      spaces_->SwitchTo(space_ids_[command_id - kFirstSpace]);
      break;
  }
}

bool SpacesMenu::IsCommandIdEnabled(int command_id) const {
  if (!spaces_) {
    return false;
  }
  const SpacesService& service = spaces_->service();
  const size_t index = service.GetIndex(space_).value_or(0);
  switch (command_id) {
    case kMoveBack:
      return index > 0;
    case kMoveForward:
      return index + 1 < service.spaces().size();
    case kDelete:
      return service.spaces().size() > 1;
    default:
      return true;
  }
}

bool SpacesMenu::GetAcceleratorForCommandId(
    int command_id,
    ui::Accelerator* accelerator) const {
  const BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(&browser_.get());
  if (!browser_view) {
    return false;
  }
  if (command_id == kNew) {
    return browser_view->GetAccelerator(kNewSpaceCommand, accelerator);
  }
  const int index = command_id - kFirstSpace;
  return index >= 0 && index < kNumberedSpaces &&
         browser_view->GetAccelerator(kSwitchToSpaceCommand + index,
                                      accelerator);
}

void SpacesMenu::AddSpaces(const WindowSpaces& spaces) {
  const SpacesService& service = spaces.service();
  for (size_t i = 0; i < service.spaces().size(); ++i) {
    const Space& space = service.spaces()[i];
    space_ids_.push_back(space.id);
    AddItemWithIcon(kFirstSpace + i, service.GetDisplayName(i),
                    ui::ImageModel::FromVectorIcon(
                        *GetSpaceIcon(space.icon).icon, ui::kColorMenuIcon,
                        ui::SimpleMenuModel::kDefaultIconSize));
    SetMayHaveMnemonicsAt(GetItemCount() - 1, false);
    if (space.id == spaces.active_space()) {
      SetMinorIcon(GetItemCount() - 1,
                   ui::ImageModel::FromVectorIcon(
                       views::kCheckIcon, ui::kColorMenuIcon,
                       ui::SimpleMenuModel::kDefaultIconSize));
    }
  }
}

}  // namespace munkin
