// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/search_results.h"

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_popup_state_manager.h"
#include "components/omnibox/browser/actions/omnibox_action.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/omnibox/browser/autocomplete_result.h"
#include "content/public/common/url_constants.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/color_utils.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/flex_layout.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_class_properties.h"

namespace munkin {

namespace {

constexpr int kRowHeight = 40;
constexpr int kRowRadius = 10;
constexpr int kIconSize = 16;
constexpr auto kRowPadding = gfx::Insets::VH(0, 12);
constexpr int kSpacing = 12;

}  // namespace

// One suggestion: its icon, its title and what goes with it, which is usually
// the address. The action on the right, if any, can be pressed on its own.
class SearchResultRow : public views::View {
  METADATA_HEADER(SearchResultRow, views::View)

 public:
  SearchResultRow(OmniboxController* controller, size_t line)
      : controller_(controller), line_(line) {
    auto* const layout =
        SetLayoutManager(std::make_unique<views::FlexLayout>());
    layout->SetInteriorMargin(kRowPadding);
    layout->SetCrossAxisAlignment(views::LayoutAlignment::kCenter);

    icon_ = AddChildView(std::make_unique<views::ImageView>());
    icon_->SetPreferredSize(gfx::Size(kIconSize, kIconSize));

    title_ = AddLabel(views::style::CONTEXT_LABEL, /*order=*/2);
    detail_ = AddLabel(views::style::CONTEXT_LABEL, /*order=*/3);

    auto* const spacer = AddChildView(std::make_unique<views::View>());
    spacer->SetProperty(
        views::kFlexBehaviorKey,
        views::FlexSpecification(views::MinimumFlexSizeRule::kScaleToZero,
                                 views::MaximumFlexSizeRule::kUnbounded)
            .WithOrder(4));

    action_ = AddChildView(std::make_unique<views::Label>());
    action_->SetProperty(views::kMarginsKey,
                         gfx::Insets::TLBR(0, kSpacing, 0, 0));
    action_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(3, 8)));

    SetNotifyEnterExitOnChild(true);
    GetViewAccessibility().SetRole(ax::mojom::Role::kListBoxOption);
  }

  void Update() {
    const AutocompleteMatch match =
        this->match().GetMatchWithContentsAndDescriptionPossiblySwapped();
    title_->SetText(match.contents);
    detail_->SetText(match.description);
    detail_->SetVisible(!match.description.empty());
    action_->SetVisible(!match.actions.empty());
    if (action_->GetVisible()) {
      action_->SetText(match.actions[0]->GetLabelStrings().hint);
    }
    GetViewAccessibility().SetName(
        match.description.empty() ? match.contents
                                  : match.contents + u", " + match.description,
        ax::mojom::NameFrom::kAttribute);
    UpdateLook();
  }

  void UpdateLook() {
    if (!GetWidget() || !HasMatch()) {
      return;
    }
    const OmniboxPopupSelection selection =
        controller_->edit_model()->GetPopupSelection();
    const bool selected = selection.line == line_;
    const ui::ColorId background =
        selected           ? kColorOmniboxResultsBackgroundSelected
        : IsMouseHovered() ? kColorOmniboxResultsBackgroundHovered
                           : kColorOmniboxResultsBackground;
    SetBackground(views::CreateRoundedRectBackground(
        background, GetCornerRadius(kRowRadius)));
    title_->SetEnabledColor(selected ? kColorOmniboxResultsTextSelected
                                     : kColorOmniboxText);
    detail_->SetEnabledColor(selected ? kColorOmniboxResultsTextDimmedSelected
                                      : kColorOmniboxResultsTextDimmed);
    const bool action_selected = selected && selection.IsAction();
    action_->SetEnabledColor(action_selected ? kColorOmniboxResultsTextSelected
                                             : kColorOmniboxResultsTextDimmed);
    action_->SetBackground(views::CreateRoundedRectBackground(
        action_selected ? kColorOmniboxResultsBackgroundSelected
                        : kColorOmniboxResultsChipBackground,
        GetCornerRadius(kRowRadius)));
    GetViewAccessibility().SetIsSelected(selected);

    const ui::ColorProvider* const colors = GetColorProvider();
    const SkColor icon_color = colors->GetColor(
        selected ? kColorOmniboxResultsIconSelected : kColorOmniboxResultsIcon);
    const SkColor background_color = colors->GetColor(background);
    gfx::ImageSkia icon =
        controller_->edit_model()
            ->GetMatchIcon(match(), icon_color,
                           color_utils::IsDark(background_color))
            .AsImageSkia();
    // The ones of the browser's own pages are made for light backgrounds.
    if (match().destination_url.SchemeIs(content::kChromeUIScheme)) {
      icon = favicon::ThemeFavicon(icon, icon_color, background_color,
                                   background_color);
    }
    icon_->SetImage(ui::ImageModel::FromImageSkia(icon));
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(0, kRowHeight);
  }
  bool OnMousePressed(const ui::MouseEvent& event) override { return true; }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (!HasMatch() || !HitTestPoint(event.location()) ||
        !(event.IsOnlyLeftMouseButton() || event.IsOnlyMiddleMouseButton())) {
      return;
    }
    const bool on_action =
        action_->GetVisible() &&
        action_->GetMirroredBounds().Contains(event.location());
    // This may close the search.
    controller_->edit_model()->OpenSelection(
        OmniboxPopupSelection(
            line_, on_action
                       ? OmniboxPopupSelection::LineState::kFocusedButtonAction
                       : OmniboxPopupSelection::LineState::kNormal),
        event.time_stamp(),
        event.IsOnlyLeftMouseButton()
            ? ui::mojom::WindowOpenDisposition::kCurrentTab
            : ui::mojom::WindowOpenDisposition::kNewBackgroundTab);
  }
  void OnMouseEntered(const ui::MouseEvent& event) override { UpdateLook(); }
  void OnMouseExited(const ui::MouseEvent& event) override { UpdateLook(); }
  void OnThemeChanged() override {
    views::View::OnThemeChanged();
    UpdateLook();
  }

 private:
  views::Label* AddLabel(int context, int order) {
    auto* const label =
        AddChildView(std::make_unique<views::Label>(std::u16string(), context));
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
  }

  const AutocompleteResult& result() const {
    return controller_->autocomplete_controller()->result();
  }
  bool HasMatch() const { return line_ < result().size(); }
  const AutocompleteMatch& match() const { return result().match_at(line_); }

  const raw_ptr<OmniboxController> controller_;
  const size_t line_;
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::Label> detail_ = nullptr;
  raw_ptr<views::Label> action_ = nullptr;
};

BEGIN_METADATA(SearchResultRow)
END_METADATA

SearchResults::SearchResults(OmniboxController* controller,
                             base::RepeatingClosure on_resized)
    : OmniboxPopupView(controller), on_resized_(std::move(on_resized)) {
  SetLayoutManager(std::make_unique<views::BoxLayout>(
      views::BoxLayout::Orientation::kVertical));
  GetViewAccessibility().SetRole(ax::mojom::Role::kListBox);
  controller->edit_model()->set_popup_view(this);
  model_observation_.Observe(controller->edit_model());
}

SearchResults::~SearchResults() {
  controller()->edit_model()->set_popup_view(nullptr);
}

bool SearchResults::IsOpen() const {
  return visible_rows_ > 0;
}

void SearchResults::InvalidateLine(size_t line) {
  UpdateRow(line);
}

void SearchResults::UpdatePopupAppearance() {
  const size_t count = controller()->autocomplete_controller()->result().size();
  while (rows_.size() < count) {
    rows_.push_back(AddChildView(
        std::make_unique<SearchResultRow>(controller(), rows_.size())));
  }
  for (size_t i = 0; i < rows_.size(); ++i) {
    rows_[i]->SetVisible(i < count);
    if (i < count) {
      rows_[i]->Update();
    }
  }
  if (std::exchange(visible_rows_, count) == count) {
    return;
  }
  // What the arrow keys and Enter do depends on this.
  controller()->popup_state_manager()->SetPopupState(
      count ? OmniboxPopupState::kClassic : OmniboxPopupState::kNone);
  on_resized_.Run();
}

void SearchResults::ProvideButtonFocusHint(size_t line) {
  UpdateRow(line);
}

void SearchResults::GetPopupAccessibleNodeData(
    ui::AXNodeData* node_data) const {
  GetViewAccessibility().GetAccessibleNodeData(node_data);
}

bool SearchResults::IsSelectionPopupControlled() const {
  return false;
}

void SearchResults::OnSelectionChanged(OmniboxPopupSelection old_selection,
                                       OmniboxPopupSelection new_selection) {
  UpdateRow(old_selection.line);
  UpdateRow(new_selection.line);
}

void SearchResults::OnMatchIconUpdated(size_t index) {
  UpdateRow(index);
}

void SearchResults::OnContentsChanged() {
  UpdatePopupAppearance();
}

void SearchResults::UpdateRow(size_t line) {
  if (line < rows_.size()) {
    rows_[line]->UpdateLook();
  }
}

BEGIN_METADATA(SearchResults)
END_METADATA

}  // namespace munkin
