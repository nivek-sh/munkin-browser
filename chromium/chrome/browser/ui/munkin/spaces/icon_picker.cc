// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/icon_picker.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "chrome/grit/generated_resources.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/layout/table_layout.h"

namespace munkin {

namespace {

constexpr int kCellSize = 32;
constexpr int kCellRadius = 8;
constexpr int kIconSize = 20;

}  // namespace

// One of the icons to choose from. It works like a radio button.
class IconPicker::IconButton : public views::ImageButton {
  METADATA_HEADER(IconButton, views::ImageButton)

 public:
  IconButton(const SpaceIcon& icon, PressedCallback callback)
      : views::ImageButton(std::move(callback)), icon_(icon) {
    const std::u16string name = l10n_util::GetStringUTF16(icon.name);
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    SetPreferredSize(gfx::Size(kCellSize, kCellSize));
    SetImageHorizontalAlignment(ALIGN_CENTER);
    SetImageVerticalAlignment(ALIGN_MIDDLE);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  GetCornerRadius(kCellRadius));
    views::FocusRing::Install(this);
    // The arrow keys move between the views of a group.
    SetGroup(0);
    SetSelected(false);
  }

  bool selected() const { return selected_; }
  std::string_view icon_id() const { return icon_.id; }

  void SetSelected(bool selected) {
    selected_ = selected;
    SetImageModel(STATE_NORMAL,
                  ui::ImageModel::FromVectorIcon(
                      *icon_.icon,
                      selected ? ui::kColorSysOnTonalContainer : ui::kColorIcon,
                      kIconSize));
    SetBackground(selected ? views::CreateRoundedRectBackground(
                                 ui::kColorSysTonalContainer,
                                 GetCornerRadius(kCellRadius))
                           : nullptr);
    UpdateAccessibleCheckedState();
  }

  // views::ImageButton:
  void UpdateAccessibleCheckedState() override {
    GetViewAccessibility().SetCheckedState(
        selected_ ? ax::mojom::CheckedState::kTrue
                  : ax::mojom::CheckedState::kFalse);
  }
  bool IsGroupFocusTraversable() const override { return false; }
  views::View* GetSelectedViewForGroup(int group) override {
    return parent()->GetSelectedViewForGroup(group);
  }

 private:
  const SpaceIcon icon_;
  bool selected_ = false;
};

BEGIN_METADATA(IconPicker, IconButton)
END_METADATA

IconPicker::IconPicker(std::string_view selected,
                       SelectedCallback callback,
                       int columns,
                       std::optional<SpaceIcon> first)
    : callback_(std::move(callback)) {
  auto* const layout = SetLayoutManager(std::make_unique<views::TableLayout>());
  for (int i = 0; i < columns; ++i) {
    layout->AddColumn(views::LayoutAlignment::kCenter,
                      views::LayoutAlignment::kCenter, 1.0f,
                      views::TableLayout::ColumnSize::kFixed, kCellSize, 0);
  }
  std::vector<SpaceIcon> icons;
  if (first) {
    icons.push_back(*first);
  }
  icons.append_range(GetSpaceIcons());
  layout->AddRows((icons.size() + columns - 1) / columns,
                  views::TableLayout::kFixedSize, kCellSize);

  for (const SpaceIcon& icon : icons) {
    buttons_.push_back(AddChildView(std::make_unique<IconButton>(
        icon, base::BindRepeating(&IconPicker::OnPressed,
                                  base::Unretained(this), icon.id))));
  }
  Select(selected);

  GetViewAccessibility().SetRole(ax::mojom::Role::kRadioGroup);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_ICON_LABEL));
}

IconPicker::~IconPicker() = default;

views::View* IconPicker::GetSelectedViewForGroup(int group) {
  for (IconButton* button : buttons_) {
    if (button->selected()) {
      return button;
    }
  }
  return nullptr;
}

void IconPicker::Select(std::string_view id) {
  for (IconButton* button : buttons_) {
    if (button->selected() != (button->icon_id() == id)) {
      button->SetSelected(!button->selected());
    }
  }
}

void IconPicker::OnPressed(std::string_view id) {
  Select(id);
  callback_.Run(id);
}

BEGIN_METADATA(IconPicker)
END_METADATA

}  // namespace munkin
