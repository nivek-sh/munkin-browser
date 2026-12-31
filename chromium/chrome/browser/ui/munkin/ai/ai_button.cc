// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_button.h"

#include <memory>
#include <optional>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "build/build_config.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/view_utils.h"

#if BUILDFLAG(IS_WIN)
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/ui/munkin/agents/agents_menu.h"
#include "chrome/browser/ui/munkin/agents/agents_presence.h"
#include "chrome/browser/ui/munkin/agents/question_bubble.h"
#endif

namespace munkin {

namespace {

constexpr float kDotRadius = 4;

}  // namespace

AiButton::AiButton(BrowserWindowInterface* browser,
                   AiColumn* column,
                   AiService* service)
    : ToolbarButton(
          base::BindRepeating(&AiButton::OnPressed, base::Unretained(this))),
      browser_(*browser),
      column_(*column),
      service_(*service) {
  SetVectorIcon(vector_icons::kChatIcon);
  GetViewAccessibility().SetRole(ax::mojom::Role::kToggleButton);
  open_subscription_ = column->RegisterOpenChanged(
      base::BindRepeating(&AiButton::OnOpenChanged, base::Unretained(this)));
  service_observation_.Observe(service);
#if BUILDFLAG(IS_WIN)
  if (AgentsService* const agents =
          AgentsServiceFactory::GetForProfile(browser->GetProfile())) {
    questions_subscription_ = agents->RegisterChanged(base::BindRepeating(
        &AiButton::OnQuestionsChanged, base::Unretained(this)));
  }
#endif
  OnQuestionsChanged();
  OnOpenChanged();
}

AiButton::~AiButton() = default;

// static
void AiButton::AddTo(views::View* toolbar, BrowserWindowInterface* browser) {
  if (AiColumn* const column = AiColumn::From(browser)) {
    toolbar->AddChildView(std::make_unique<AiButton>(
        browser, column,
        AiServiceFactory::GetForProfile(browser->GetProfile())));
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
  SetVisible(service_->IsAvailable() || has_questions_);
}

void AiButton::OnQuestionsChanged() {
#if BUILDFLAG(IS_WIN)
  AgentsService* const agents =
      AgentsServiceFactory::GetForProfile(browser_->GetProfile());
  has_questions_ = agents && !agents->GetQuestions().empty();
#endif
  const std::u16string name = l10n_util::GetStringUTF16(
      has_questions_ ? IDS_MUNKIN_AGENTS_ASK_BUTTON : IDS_MUNKIN_AI_TITLE);
  SetTooltipText(name);
  GetViewAccessibility().SetName(name);
  OnAvailabilityChanged();
  SchedulePaint();
}

void AiButton::PaintButtonContents(gfx::Canvas* canvas) {
  ToolbarButton::PaintButtonContents(canvas);
  if (!has_questions_) {
    return;
  }
  const gfx::Rect bounds = GetContentsBounds();
  const gfx::PointF center(bounds.right() - kDotRadius,
                           bounds.y() + kDotRadius);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setColor(
      GetColorProvider()->GetColor(ui::kColorAlertMediumSeverityIcon));
  canvas->DrawCircle(center, kDotRadius, flags);
}

bool AiButton::ShouldShowMenu() {
#if BUILDFLAG(IS_WIN)
  const AgentsPresence* const presence =
      AgentsPresenceFactory::GetForProfile(browser_->GetProfile());
  return presence && !presence->GetAgents().empty();
#else
  return false;
#endif
}

void AiButton::ShowDropDownMenu(ui::mojom::MenuSourceType source_type) {
#if BUILDFLAG(IS_WIN)
  auto menu = std::make_unique<AgentsMenu>(
      AgentsPresenceFactory::GetForProfile(browser_->GetProfile()),
      base::DoNothing());
  ShowMenuForModel(source_type, menu.get());
  // After it, because it closes the one before.
  agents_menu_ = std::move(menu);
#endif
}

void AiButton::OnPressed() {
#if BUILDFLAG(IS_WIN)
  if (has_questions_) {
    ShowQuestionBubble(
        this, AgentsServiceFactory::GetForProfile(browser_->GetProfile()));
    return;
  }
#endif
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
