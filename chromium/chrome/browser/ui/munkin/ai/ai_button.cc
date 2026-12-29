// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_button.h"

#include <memory>
#include <optional>

#include "base/functional/bind.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/view_utils.h"

namespace munkin {

AiButton::AiButton(AiColumn* column, AiService* service)
    : ToolbarButton(
          base::BindRepeating(&AiButton::OnPressed, base::Unretained(this))),
      column_(*column),
      service_(*service) {
  SetVectorIcon(vector_icons::kChatIcon);
  const std::u16string name = l10n_util::GetStringUTF16(IDS_MUNKIN_AI_TITLE);
  SetTooltipText(name);
  GetViewAccessibility().SetName(name);
  GetViewAccessibility().SetRole(ax::mojom::Role::kToggleButton);
  open_subscription_ = column->RegisterOpenChanged(
      base::BindRepeating(&AiButton::OnOpenChanged, base::Unretained(this)));
  service_observation_.Observe(service);
  OnAvailabilityChanged();
  OnOpenChanged();
}

AiButton::~AiButton() = default;

// static
void AiButton::AddTo(views::View* toolbar, BrowserWindowInterface* browser) {
  if (AiColumn* const column = AiColumn::From(browser)) {
    toolbar->AddChildView(std::make_unique<AiButton>(
        column, AiServiceFactory::GetForProfile(browser->GetProfile())));
  }
}

// static
void AiButton::PlaceIn(views::View* toolbar, const views::View* last) {
  AiButton* button = nullptr;
  // Where it would be without counting itself.
  size_t after_last = 0;
  size_t index = 0;
  for (views::View* const child : toolbar->children()) {
    if (auto* const found = views::AsViewClass<AiButton>(child)) {
      button = found;
      continue;
    }
    ++index;
    if (child == last) {
      after_last = index;
    }
  }
  if (!button) {
    return;
  }
  const size_t target = button->column_->IsRightAligned() ? after_last : 0;
  if (toolbar->GetIndexOf(button) != target) {
    toolbar->ReorderChildView(button, target);
  }
}

void AiButton::OnAvailabilityChanged() {
  SetVisible(service_->IsAvailable());
}

void AiButton::OnPressed() {
  column_->SetOpen(!column_->is_open());
}

void AiButton::OnOpenChanged() {
  views::InkDrop::Get(this)->AnimateToState(
      column_->is_open() ? views::InkDropState::ACTIVATED
                         : views::InkDropState::DEACTIVATED,
      nullptr);
  GetViewAccessibility().SetCheckedState(column_->is_open()
                                             ? ax::mojom::CheckedState::kTrue
                                             : ax::mojom::CheckedState::kFalse);
}

BEGIN_METADATA(AiButton)
END_METADATA

}  // namespace munkin
