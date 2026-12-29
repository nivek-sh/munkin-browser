// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/ask_row.h"

#include <memory>
#include <string>
#include <utility>

#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/munkin_corners.h"

namespace munkin {

namespace {

// As in the suggestions.
constexpr int kRowHeight = 40;
constexpr int kRowRadius = 10;
constexpr int kIconSize = 16;
constexpr int kSpacing = 12;

}  // namespace

AskRow::AskRow(BrowserWindowInterface* browser, PressedCallback callback)
    : views::Button(std::move(callback)) {
  auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kHorizontal, gfx::Insets::VH(0, kSpacing),
      kSpacing));
  layout->set_cross_axis_alignment(
      views::BoxLayout::CrossAxisAlignment::kCenter);
  AddChildView(
      std::make_unique<views::ImageView>(ui::ImageModel::FromVectorIcon(
          vector_icons::kChatIcon, kColorOmniboxResultsIcon, kIconSize)));

  const std::u16string text = AiColumn::From(browser)->GetAskLabel();
  const auto add_label = [this](const std::u16string& text, ui::ColorId color) {
    auto* const label = AddChildView(std::make_unique<views::Label>(text));
    label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    label->SetBackgroundColor(kColorOmniboxResultsBackground);
    label->SetAutoColorReadabilityEnabled(false);
    label->SetEnabledColor(color);
    return label;
  };
  layout->SetFlexForView(add_label(text, kColorOmniboxText), 1);
  const std::u16string key = l10n_util::GetStringUTF16(IDS_MUNKIN_AI_ASK_KEY);
  add_label(key, kColorOmniboxResultsTextDimmed);

  GetViewAccessibility().SetName(text + u", " + key);
  // The text field keeps the focus.
  SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  SetRequestFocusOnPress(false);
}

AskRow::~AskRow() = default;

// static
bool AskRow::IsAvailable(BrowserWindowInterface* browser) {
  const AiService* const service =
      AiServiceFactory::GetForProfile(browser->GetProfile());
  return service && service->IsAvailable() && AiColumn::From(browser);
}

gfx::Size AskRow::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(0, kRowHeight);
}

void AskRow::StateChanged(ButtonState old_state) {
  views::Button::StateChanged(old_state);
  UpdateBackground();
}

void AskRow::OnThemeChanged() {
  views::Button::OnThemeChanged();
  UpdateBackground();
}

void AskRow::UpdateBackground() {
  const bool is_hovered =
      GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
  SetBackground(views::CreateRoundedRectBackground(
      is_hovered ? kColorOmniboxResultsBackgroundHovered
                 : kColorOmniboxResultsBackground,
      GetCornerRadius(kRowRadius)));
}

BEGIN_METADATA(AskRow)
END_METADATA

}  // namespace munkin
