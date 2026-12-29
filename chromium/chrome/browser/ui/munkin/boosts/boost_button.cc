// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_button.h"

#include <memory>

#include "base/functional/bind.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "chrome/browser/ui/munkin/boosts/boost_panel.h"
#include "chrome/browser/ui/munkin/boosts/tab_boosts.h"
#include "chrome/grit/generated_resources.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/widget/widget.h"

namespace munkin {

BoostButton::BoostButton(BrowserWindowInterface* browser)
    : views::ImageButton(
          base::BindRepeating(&BoostButton::OnPressed, base::Unretained(this))),
      browser_(*browser) {
  views::ConfigureVectorImageButton(this);
  SetVisible(false);
}

BoostButton::~BoostButton() = default;

// static
BoostButton* BoostButton::AddTo(views::View* parent,
                                BrowserWindowInterface* browser) {
  if (!browser ||
      browser->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
    return nullptr;
  }
  return parent->AddChildView(std::make_unique<BoostButton>(browser));
}

void BoostButton::Update(content::WebContents* contents, bool is_hidden) {
  TabBoosts* const boosts =
      contents ? TabBoosts::FromWebContents(contents) : nullptr;
  if (boosts != boosts_.get()) {
    changed_subscription_ = {};
    boosts_ = boosts ? boosts->GetWeakPtr() : nullptr;
    if (boosts) {
      changed_subscription_ = boosts->RegisterChanged(base::BindRepeating(
          &BoostButton::UpdateIcon, base::Unretained(this)));
    }
  }
  SetVisible(!is_hidden && boosts && !boosts->GetSite().empty());
  UpdateIcon();
}

void BoostButton::OnThemeChanged() {
  views::ImageButton::OnThemeChanged();
  UpdateIcon();
}

void BoostButton::OnPressed() {
  if (panel_) {
    panel_->Close();
    return;
  }
  if (views::Widget* const panel = ShowBoostPanel(&browser_.get(), this)) {
    panel_ = panel->GetWeakPtr();
  }
}

void BoostButton::UpdateIcon() {
  is_active_ = false;
  if (boosts_) {
    const Boost boost = boosts_->GetBoost();
    is_active_ = boost.is_on && !boost.IsEmpty();
  }
  const std::u16string name = l10n_util::GetStringUTF16(
      is_active_ ? IDS_MUNKIN_BOOSTS_BUTTON_ACTIVE : IDS_MUNKIN_BOOSTS_BUTTON);
  SetTooltipText(name);
  GetViewAccessibility().SetName(name);
  if (GetColorProvider()) {
    const ui::ColorId color = is_active_ ? ui::ColorId(ui::kColorSysPrimary)
                                         : kColorOmniboxActionIcon;
    views::SetImageFromVectorIconWithColor(
        this, kBrushFilledIcon,
        GetLayoutConstant(LayoutConstant::kLocationBarTrailingIconSize),
        views::IconColors(color, color, color));
  }
}

BEGIN_METADATA(BoostButton)
END_METADATA

}  // namespace munkin
