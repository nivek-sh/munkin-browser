// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/steps_view.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/ui/munkin/agents/step_text.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/style/typography.h"

namespace munkin {

namespace {

constexpr int kSpacing = 8;
constexpr int kRadius = 8;
constexpr int kIconSize = 16;

std::unique_ptr<views::Label> CreateLabel(int style) {
  auto label = std::make_unique<views::Label>(
      std::u16string(), views::style::CONTEXT_DIALOG_BODY_TEXT, style);
  label->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
  label->SetAutoColorReadabilityEnabled(false);
  return label;
}

std::unique_ptr<views::Label> CreateLongLabel(int style) {
  std::unique_ptr<views::Label> label = CreateLabel(style);
  label->SetMultiLine(true);
  label->SetAllowCharacterBreak(true);
  return label;
}

}  // namespace

class StepsView::Row : public views::Button {
  METADATA_HEADER(Row, views::Button)

 public:
  explicit Row(PressedCallback pressed) : views::Button(std::move(pressed)) {
    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(6, kSpacing), kSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kStart);
    time_ = AddChildView(CreateLabel(views::style::STYLE_SECONDARY));
    auto* const column = AddChildView(std::make_unique<views::BoxLayoutView>());
    column->SetOrientation(views::BoxLayout::Orientation::kVertical);
    column->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    column->SetCanProcessEventsWithinSubtree(false);
    layout->SetFlexForView(column, 1);
    sentence_ =
        column->AddChildView(CreateLongLabel(views::style::STYLE_PRIMARY));
    error_ = column->AddChildView(CreateLongLabel(views::style::STYLE_PRIMARY));
    error_->SetEnabledColor(ui::kColorAlertHighSeverity);
    error_->SetVisible(false);
    detail_ =
        column->AddChildView(CreateLongLabel(views::style::STYLE_SECONDARY));
    detail_->SetVisible(false);
    time_->SetCanProcessEventsWithinSubtree(false);
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::FocusRing::Install(this);
    SetNotifyEnterExitOnChild(true);
  }

  void Update(const AgentStep& step) {
    time_->SetText(base::TimeFormatTimeOfDayWithHourClockType(
        step.entry.time, base::GetHourClockType(), base::kDropAmPm));
    const std::u16string sentence = DescribeStep(step.entry);
    const std::u16string error = GetStepError(step.entry);
    sentence_->SetText(sentence);
    error_->SetText(error);
    error_->SetVisible(!error.empty());
    detail_->SetText(GetStepDetail(step.entry));
    detail_->SetVisible(is_open_ && !detail_->GetText().empty());
    GetViewAccessibility().SetName(error.empty() ? sentence
                                                 : sentence + u". " + error);
  }

  void SetOpen(bool is_open) {
    is_open_ = is_open;
    detail_->SetVisible(is_open && !detail_->GetText().empty());
    GetViewAccessibility().SetDescription(
        is_open ? std::u16string(detail_->GetText()) : std::u16string());
    UpdateBackground();
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override { UpdateBackground(); }

 private:
  void UpdateBackground() {
    const bool is_marked =
        is_open_ || GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    SetBackground(is_marked ? views::CreateRoundedRectBackground(
                                  ui::kColorSysStateHoverOnSubtle, kRadius)
                            : nullptr);
  }

  raw_ptr<views::Label> time_;
  raw_ptr<views::Label> sentence_;
  raw_ptr<views::Label> error_;
  raw_ptr<views::Label> detail_;
  bool is_open_ = false;
};

BEGIN_METADATA(StepsView, Row)
END_METADATA

StepsView::StepsView(base::RepeatingCallback<void(int)> chosen,
                     base::RepeatingClosure dock,
                     base::RepeatingClosure close)
    : chosen_(std::move(chosen)) {
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* const header = AddChildView(std::make_unique<views::BoxLayoutView>());
  header->SetInsideBorderInsets(gfx::Insets::TLBR(8, 14, 6, 8));
  header->SetBetweenChildSpacing(4);
  header->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  auto* const title =
      header->AddChildView(CreateLabel(views::style::STYLE_EMPHASIZED));
  title->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_STEPS));
  header->SetFlexForView(title, 1);
  dock_button_ = header->AddChildView(
      views::CreateVectorToggleImageButton(std::move(dock)));
  views::SetImageFromVectorIconWithColor(
      dock_button_, kDockToLeftIcon, kIconSize,
      views::IconColors(ui::kColorIcon, ui::kColorIconDisabled));
  views::SetToggledImageFromVectorIconWithColor(
      dock_button_, kDockToLeftIcon, kIconSize,
      views::IconColors(ui::kColorSysPrimary, ui::kColorIconDisabled));
  const std::u16string dock_name =
      l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_DOCK);
  dock_button_->SetTooltipText(dock_name);
  dock_button_->SetToggledTooltipText(dock_name);
  dock_button_->GetViewAccessibility().SetName(dock_name);
  auto close_button = views::CreateVectorImageButtonWithNativeTheme(
      std::move(close), vector_icons::kCloseIcon, kIconSize);
  close_button->SetTooltipText(
      l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_CLOSE_STEPS));
  close_button_ = header->AddChildView(std::move(close_button));

  auto* const scroll = AddChildView(std::make_unique<views::ScrollView>());
  scroll->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  // The same as the one of what holds it. Text needs something under it.
  scroll->SetBackgroundColor(ui::kColorSysSurface2);
  scroll->SetDrawOverflowIndicator(false);
  // As tall as the rest leaves it.
  scroll->ClipHeightTo(0, 10000);
  list_ = scroll->SetContents(std::make_unique<views::BoxLayoutView>());
  list_->SetOrientation(views::BoxLayout::Orientation::kVertical);
  list_->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
  list_->SetInsideBorderInsets(gfx::Insets::VH(0, 6));
  SetFlexForView(scroll, 1);

  help_ = AddChildView(CreateLongLabel(views::style::STYLE_SECONDARY));
  help_->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_STEPS_HELP));
  help_->SetBorder(views::CreateEmptyBorder(gfx::Insets::TLBR(8, 14, 10, 14)));
}

StepsView::~StepsView() = default;

void StepsView::Update(const AgentSteps& steps) {
  const int first = steps.all().empty() ? 0 : steps.all().front().id;
  while (!rows_.empty() && rows_.begin()->first < first) {
    // The oldest ones are gone.
    const raw_ptr<Row> row = std::exchange(rows_.begin()->second, nullptr);
    rows_.erase(rows_.begin());
    list_->RemoveChildViewT(row.get());
  }
  for (const AgentStep& step : steps.all()) {
    raw_ptr<Row>& row = rows_[step.id];
    if (!row) {
      row = list_->AddChildViewAt(
          std::make_unique<Row>(base::BindRepeating(
              &StepsView::OnPressed, base::Unretained(this), step.id)),
          0);
    }
    row->Update(step);
  }
}

void StepsView::Clear() {
  rows_.clear();
  open_step_ = 0;
  list_->RemoveAllChildViews();
}

void StepsView::SetDocked(bool is_docked, bool is_in_control) {
  dock_button_->SetToggled(is_docked);
  dock_button_->SetVisible(!is_in_control);
  // The page itself can't be marked.
  help_->SetVisible(!is_in_control);
}

void StepsView::OnPressed(int step) {
  if (const auto open = rows_.find(open_step_); open != rows_.end()) {
    open->second->SetOpen(false);
  }
  open_step_ = open_step_ == step ? 0 : step;
  if (open_step_) {
    rows_[step]->SetOpen(true);
    // Later, because the row can be gone after it.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&StepsView::Choose, weak_factory_.GetWeakPtr(), step));
  }
}

void StepsView::Choose(int step) {
  chosen_.Run(step);
}

BEGIN_METADATA(StepsView)
END_METADATA

}  // namespace munkin
