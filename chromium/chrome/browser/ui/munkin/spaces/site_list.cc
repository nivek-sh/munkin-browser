// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/site_list.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/style/typography.h"

namespace munkin {

namespace {

constexpr int kSpacing = 8;
constexpr int kRowHeight = 28;
// The last one is cut in half, to tell that there are more.
constexpr int kMaxRowsHeight = kRowHeight * 9 / 2;
constexpr int kIconSize = 16;

}  // namespace

SiteList::SiteList(const std::vector<std::string>& sites) : sites_(sites) {
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);

  auto* const title = AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_SITES_LABEL)));
  title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  title->SetBorder(
      views::CreateEmptyBorder(gfx::Insets::TLBR(kSpacing, 0, kSpacing, 0)));

  auto* const scroll = AddChildView(std::make_unique<views::ScrollView>());
  scroll->SetBackgroundColor(std::nullopt);
  scroll->SetDrawOverflowIndicator(false);
  scroll->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
      views::ScrollBar::Orientation::kVertical));
  scroll->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  scroll->ClipHeightTo(0, kMaxRowsHeight);
  auto rows = std::make_unique<views::BoxLayoutView>();
  rows->SetOrientation(views::BoxLayout::Orientation::kVertical);
  rows_ = scroll->SetContents(std::move(rows));

  auto* const adder = AddChildView(std::make_unique<views::BoxLayoutView>());
  adder->SetBetweenChildSpacing(kSpacing);
  adder->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
  field_ = adder->AddChildView(std::make_unique<views::Textfield>());
  field_->SetController(this);
  field_->SetPlaceholderText(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_SITES_PLACEHOLDER));
  field_->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_SITES_ADD_ACCNAME));
  adder->SetFlexForView(field_, 1);
  adder->AddChildView(std::make_unique<views::MdTextButton>(
      base::BindRepeating(&SiteList::AddTyped, base::Unretained(this)),
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_SITES_ADD)));
  UpdateRows();
}

SiteList::~SiteList() {
  field_->SetController(nullptr);
}

const std::vector<std::string>& SiteList::Finish() {
  AddTyped();
  return sites_;
}

void SiteList::ContentsChanged(views::Textfield* sender,
                               const std::u16string& new_contents) {
  sender->SetInvalid(false);
}

bool SiteList::HandleKeyEvent(views::Textfield* sender,
                              const ui::KeyEvent& key_event) {
  // With nothing written it's for the bubble, that saves the changes.
  if (key_event.type() != ui::EventType::kKeyPressed ||
      key_event.key_code() != ui::VKEY_RETURN || sender->GetText().empty()) {
    return false;
  }
  AddTyped();
  return true;
}

void SiteList::AddTyped() {
  if (field_->GetText().empty()) {
    return;
  }
  const std::optional<std::string> site = ParseSite(field_->GetText());
  if (!site) {
    field_->SetInvalid(true);
    return;
  }
  if (!std::ranges::contains(sites_, *site)) {
    sites_.push_back(*site);
  }
  field_->SetText(std::u16string());
  UpdateRows();
}

void SiteList::Remove(const std::string& site) {
  std::erase(sites_, site);
  field_->RequestFocus();
  UpdateRows();
}

void SiteList::UpdateRows() {
  // One of the buttons may be the one that asks for this.
  for (std::unique_ptr<views::View> row; !rows_->children().empty();) {
    row = rows_->RemoveChildViewT(rows_->children().front().get());
    base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                               std::move(row));
  }
  for (const std::string& site : sites_) {
    const std::u16string name = GetSiteForDisplay(site);
    auto* const row =
        rows_->AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetMinimumCrossAxisSize(kRowHeight);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    auto* const label = row->AddChildView(
        std::make_unique<views::Label>(name, views::style::CONTEXT_LABEL));
    label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    // The end of the host is what tells whose site it is.
    label->SetElideBehavior(gfx::ELIDE_MIDDLE);
    // What's under it isn't opaque.
    label->SetSubpixelRenderingEnabled(false);
    row->SetFlexForView(label, 1);
    auto* const remove =
        row->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
            base::BindRepeating(&SiteList::Remove, base::Unretained(this),
                                site),
            vector_icons::kCloseIcon, kIconSize));
    const std::u16string tooltip =
        l10n_util::GetStringFUTF16(IDS_MUNKIN_SPACES_SITES_REMOVE, name);
    remove->SetTooltipText(tooltip);
    remove->GetViewAccessibility().SetName(tooltip);
  }
  rows_->InvalidateLayout();
  PreferredSizeChanged();
}

BEGIN_METADATA(SiteList)
END_METADATA

}  // namespace munkin
