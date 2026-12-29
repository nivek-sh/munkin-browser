// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/section_header/section_header.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/icons/vector_icons.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/label.h"

namespace munkin {

namespace {

constexpr int kHeight = 34;
constexpr int kButtonSize = 26;
constexpr int kGap = 4;

}  // namespace

SectionHeader::SectionHeader(const std::u16string& options,
                             ShowMenuCallback show_menu) {
  label_ = AddChildView(std::make_unique<views::Label>());
  label_->SetFontList(label_->font_list().Derive(1, gfx::Font::NORMAL,
                                                 gfx::Font::Weight::SEMIBOLD));
  label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  label_->SetElideBehavior(gfx::ELIDE_TAIL);
  label_->SetEnabledColor(kColorNewTabButtonCRForegroundFrameActive);
  label_->SetAutoColorReadabilityEnabled(false);
  label_->SetSubpixelRenderingEnabled(false);
  label_->GetViewAccessibility().SetRole(ax::mojom::Role::kHeading);

  menu_button_ = AddChildView(std::make_unique<TabStripFlatEdgeButton>());
  menu_button_->SetCornerRadius(
      GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
  menu_button_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
  menu_button_->SetForegroundColorId(kColorNewTabButtonCRForegroundFrameActive);
  menu_button_->SetPaintTransparent(true);
  menu_button_->UpdateIcon(ui::ImageModel::FromVectorIcon(kMoreHorizIcon));
  menu_button_->SetCallback(base::BindRepeating(
      [](const ShowMenuCallback& show_menu, views::View* button,
         const ui::Event& event) {
        show_menu.Run(button->GetAnchorBoundsInScreen(), event);
      },
      std::move(show_menu), base::Unretained(menu_button_)));
  // The right button opens the menu too.
  menu_button_->SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                                         ui::EF_RIGHT_MOUSE_BUTTON);
  menu_button_->SetTooltipText(options);
  menu_button_->GetViewAccessibility().SetName(options);
  menu_button_->GetViewAccessibility().SetHasPopup(ax::mojom::HasPopup::kMenu);
}

SectionHeader::~SectionHeader() = default;

void SectionHeader::SetTitle(const std::u16string& title) {
  label_->SetText(title);
}

void SectionHeader::SetDoubleClickCallback(base::RepeatingClosure callback) {
  double_click_callback_ = std::move(callback);
}

gfx::Size SectionHeader::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(available_size.width().value_or(0), kHeight);
}

void SectionHeader::Layout(PassKey) {
  // The title starts where the icons of the tabs do.
  const int x = GetLayoutConstant(LayoutConstant::kTabHorizontalPadding);
  const int button_x = std::max(0, width() - kButtonSize);
  label_->SetBounds(x, 0, std::max(0, button_x - kGap - x), height());
  menu_button_->SetBounds(button_x, (height() - kButtonSize) / 2, kButtonSize,
                          kButtonSize);
}

bool SectionHeader::OnMousePressed(const ui::MouseEvent& event) {
  if (double_click_callback_ && event.IsOnlyLeftMouseButton() &&
      event.GetClickCount() == 2) {
    double_click_callback_.Run();
  }
  return true;
}

BEGIN_METADATA(SectionHeader)
END_METADATA

}  // namespace munkin
