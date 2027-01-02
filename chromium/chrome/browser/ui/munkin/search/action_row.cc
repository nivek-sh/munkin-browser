// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/action_row.h"

#include <memory>
#include <string>
#include <utility>

#include "chrome/browser/ui/color/chrome_color_id.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/flex_layout.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/view_class_properties.h"

namespace munkin {

namespace {

// As in the suggestions.
constexpr int kRowHeight = 40;
constexpr int kRowRadius = 10;
constexpr int kIconSize = 16;
constexpr int kSpacing = 12;

}  // namespace

ActionRow::ActionRow(const ui::ImageModel& icon,
                     const std::u16string& title,
                     const std::u16string& detail,
                     const std::u16string& key,
                     PressedCallback callback)
    : views::Button(std::move(callback)) {
  auto* const layout = SetLayoutManager(std::make_unique<views::FlexLayout>());
  layout->SetInteriorMargin(gfx::Insets::VH(0, kSpacing));
  layout->SetCrossAxisAlignment(views::LayoutAlignment::kCenter);
  auto* const icon_view =
      AddChildView(std::make_unique<views::ImageView>(icon));
  icon_view->SetImageSize(gfx::Size(kIconSize, kIconSize));

  const auto add_label = [this](const std::u16string& text, int order) {
    auto* const label = AddChildView(std::make_unique<views::Label>(text));
    label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label->SetBackgroundColor(kColorOmniboxResultsBackground);
    label->SetAutoColorReadabilityEnabled(false);
    label->SetProperty(views::kMarginsKey,
                       gfx::Insets::TLBR(0, kSpacing, 0, 0));
    label->SetProperty(
        views::kFlexBehaviorKey,
        views::FlexSpecification(views::MinimumFlexSizeRule::kScaleToZero,
                                 views::MaximumFlexSizeRule::kPreferred)
            .WithOrder(order));
    return label;
  };
  title_ = add_label(title, /*order=*/2);
  detail_ = add_label(detail, /*order=*/3);
  auto* const spacer = AddChildView(std::make_unique<views::View>());
  spacer->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded)
          .WithOrder(4));
  key_ = add_label(key, /*order=*/1);

  std::u16string name = title;
  for (const std::u16string& part : {detail, key}) {
    if (!part.empty()) {
      name += u", " + part;
    }
  }
  GetViewAccessibility().SetName(name);
  SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  SetRequestFocusOnPress(false);
  UpdateLook();
}

ActionRow::~ActionRow() = default;

void ActionRow::SetSelected(bool is_selected) {
  is_selected_ = is_selected;
  GetViewAccessibility().SetIsSelected(is_selected);
  UpdateLook();
}

gfx::Size ActionRow::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(0, kRowHeight);
}

void ActionRow::StateChanged(ButtonState old_state) {
  views::Button::StateChanged(old_state);
  UpdateLook();
}

void ActionRow::OnThemeChanged() {
  views::Button::OnThemeChanged();
  UpdateLook();
}

void ActionRow::UpdateLook() {
  const bool is_hovered =
      GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
  SetBackground(views::CreateRoundedRectBackground(
      is_selected_ ? kColorOmniboxResultsBackgroundSelected
      : is_hovered ? kColorOmniboxResultsBackgroundHovered
                   : kColorOmniboxResultsBackground,
      GetCornerRadius(kRowRadius)));
  title_->SetEnabledColor(is_selected_ ? kColorOmniboxResultsTextSelected
                                       : kColorOmniboxText);
  const ui::ColorId dimmed = is_selected_
                                 ? kColorOmniboxResultsTextDimmedSelected
                                 : kColorOmniboxResultsTextDimmed;
  detail_->SetEnabledColor(dimmed);
  key_->SetEnabledColor(dimmed);
}

BEGIN_METADATA(ActionRow)
END_METADATA

}  // namespace munkin
