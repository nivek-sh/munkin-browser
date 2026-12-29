// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/links/space_question.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/center/center_bubble.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "chrome/grit/generated_resources.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/window_open_disposition.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/button/checkbox.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace munkin {

namespace {

constexpr int kRowHeight = 40;
constexpr int kRowRadius = 8;
constexpr int kRowPadding = 12;
// The last one is cut in half, to tell that there are more.
constexpr int kMaxRowsHeight = kRowHeight * 17 / 2;
constexpr int kIconSize = 20;
constexpr int kCloseIconSize = 16;
constexpr int kSpacing = 12;
constexpr int kNumberKeys = 9;

// A space to choose. It looks like the results of the search.
class SpaceRow : public views::Button {
  METADATA_HEADER(SpaceRow, views::Button)

 public:
  // `number` is the key that chooses it, or 0 if it has none.
  SpaceRow(const std::string& space,
           const std::u16string& name,
           const gfx::VectorIcon& icon,
           int number,
           base::RepeatingClosure focused_callback,
           PressedCallback pressed_callback)
      : views::Button(std::move(pressed_callback)),
        space_(space),
        number_(number),
        focused_callback_(std::move(focused_callback)) {
    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(0, kRowPadding), kSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    layout->set_minimum_cross_axis_size(kRowHeight);
    AddChildView(
        std::make_unique<views::ImageView>(ui::ImageModel::FromVectorIcon(
            icon, kColorOmniboxResultsIcon, kIconSize)));
    name_ = AddChildView(std::make_unique<views::Label>(name));
    name_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    layout->SetFlexForView(name_, 1);
    key_ = AddChildView(std::make_unique<views::Label>());
    name_->SetBackgroundColor(kColorOmniboxResultsBackground);
    key_->SetBackgroundColor(kColorOmniboxResultsBackground);

    GetViewAccessibility().SetName(name);
    SetFocusBehavior(FocusBehavior::ALWAYS);
    // What has the focus looks chosen.
    SetInstallFocusRingOnFocus(false);
    UpdateLook();
  }

  const std::string& space() const { return space_; }

  // views::Button:
  void StateChanged(ButtonState old_state) override { UpdateLook(); }
  void OnFocus() override {
    views::Button::OnFocus();
    ScrollViewToVisible();
    UpdateLook();
    focused_callback_.Run();
  }
  void OnBlur() override {
    views::Button::OnBlur();
    UpdateLook();
  }

 private:
  void UpdateLook() {
    const bool chosen = HasFocus();
    SetBackground(views::CreateRoundedRectBackground(
        chosen ? kColorOmniboxResultsBackgroundSelected
        : GetState() == STATE_HOVERED || GetState() == STATE_PRESSED
            ? kColorOmniboxResultsBackgroundHovered
            : kColorOmniboxResultsBackground,
        GetCornerRadius(kRowRadius)));
    name_->SetEnabledColor(chosen ? kColorOmniboxResultsTextSelected
                                  : kColorOmniboxText);
    key_->SetEnabledColor(chosen ? kColorOmniboxResultsTextDimmedSelected
                                 : kColorOmniboxResultsTextDimmed);
    key_->SetText(chosen ? l10n_util::GetStringUTF16(IDS_MUNKIN_LINKS_ENTER_KEY)
                  : number_ > 0 ? base::NumberToString16(number_)
                                : std::u16string());
  }

  const std::string space_;
  const int number_;
  const base::RepeatingClosure focused_callback_;
  raw_ptr<views::Label> name_ = nullptr;
  raw_ptr<views::Label> key_ = nullptr;
};

BEGIN_METADATA(SpaceRow)
END_METADATA

class SpaceQuestion : public CenterBubbleView {
  METADATA_HEADER(SpaceQuestion, CenterBubbleView)

 public:
  SpaceQuestion(BrowserWindowInterface* browser,
                WindowSpaces* spaces,
                StartupTabs links)
      : CenterBubbleView(browser),
        spaces_(spaces->GetWeakPtr()),
        chosen_(spaces->active_space()) {
    AddHeader();
    auto* const scroll = AddChildView(std::make_unique<views::ScrollView>());
    scroll->SetBackgroundColor(kColorOmniboxResultsBackground);
    scroll->SetDrawOverflowIndicator(false);
    scroll->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
        views::ScrollBar::Orientation::kVertical));
    scroll->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll->ClipHeightTo(0, kMaxRowsHeight);
    auto rows = std::make_unique<views::BoxLayoutView>();
    rows->SetOrientation(views::BoxLayout::Orientation::kVertical);
    rows_ = scroll->SetContents(std::move(rows));
    remember_ = AddChildView(std::make_unique<views::Checkbox>(
        std::u16string(),
        // So that the Enter key answers right after.
        base::BindRepeating(
            [](SpaceQuestion* question) {
              question->FindRow(question->chosen_)->RequestFocus();
            },
            base::Unretained(this))));
    remember_->SetBorder(views::CreateEmptyBorder(
        gfx::Insets::TLBR(kSpacing, kRowPadding, 4, kRowPadding)));

    UpdateRows();
    AddLinks(std::move(links));
    spaces_subscription_ = spaces->RegisterChanged(base::BindRepeating(
        &SpaceQuestion::OnSpacesChanged, base::Unretained(this)));

    for (int i = 0; i < kNumberKeys; ++i) {
      for (const ui::KeyboardCode first : {ui::VKEY_1, ui::VKEY_NUMPAD1}) {
        AddAccelerator(ui::Accelerator(static_cast<ui::KeyboardCode>(first + i),
                                       ui::EF_NONE));
      }
    }
    AddAccelerator(ui::Accelerator(ui::VKEY_UP, ui::EF_NONE));
    AddAccelerator(ui::Accelerator(ui::VKEY_DOWN, ui::EF_NONE));
  }

  ~SpaceQuestion() override { ResetBubble(); }

  void AddLinks(StartupTabs links) {
    std::ranges::move(links, std::back_inserter(links_));
    if (links_.size() == 1) {
      const std::u16string address = GetAddress(links_.front().url);
      address_->SetText(address);
      address_->SetTooltipText(address);
    } else {
      address_->SetText(l10n_util::GetPluralStringFUTF16(
          IDS_MUNKIN_LINKS_COUNT, static_cast<int>(links_.size())));
      std::u16string all;
      for (const StartupTab& link : links_) {
        all += (all.empty() ? u"" : u"\n") + GetAddress(link.url);
      }
      address_->SetTooltipText(all);
    }

    site_ = GetSite(links_.front().url);
    if (!std::ranges::all_of(links_, [this](const StartupTab& link) {
          return GetSite(link.url) == site_;
        })) {
      site_.clear();
    }
    remember_->SetVisible(!site_.empty());
    if (!site_.empty()) {
      remember_->SetText(l10n_util::GetStringFUTF16(IDS_MUNKIN_LINKS_REMEMBER,
                                                    GetSiteForDisplay(site_)));
    }
    PreferredSizeChanged();
  }

  // CenterBubbleView:
  views::View* GetInitiallyFocused() override { return FindRow(chosen_); }
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override {
    const ui::KeyboardCode key = accelerator.key_code();
    const auto& rows = rows_->children();
    if (key == ui::VKEY_UP || key == ui::VKEY_DOWN) {
      const auto focused = std::ranges::find_if(
          rows, [](const views::View* row) { return row->HasFocus(); });
      // From the check box, that's under them, it goes to the last one.
      const size_t index = focused - rows.begin();
      const size_t next = index == rows.size()
                              ? rows.size() - 1
                              : index + (key == ui::VKEY_DOWN ? 1 : -1);
      if (next < rows.size()) {
        rows[next]->RequestFocus();
      }
      return true;
    }
    const size_t index =
        key - (key >= ui::VKEY_NUMPAD1 ? ui::VKEY_NUMPAD1 : ui::VKEY_1);
    if (index < rows.size()) {
      Answer(static_cast<SpaceRow*>(rows[index].get())->space());
    }
    return true;
  }

 private:
  static std::u16string GetAddress(const GURL& url) {
    return url_formatter::FormatUrl(
        url,
        url_formatter::kFormatUrlOmitDefaults |
            url_formatter::kFormatUrlOmitHTTPS |
            url_formatter::kFormatUrlOmitTrivialSubdomains,
        base::UnescapeRule::NORMAL, nullptr, nullptr, nullptr);
  }

  void AddHeader() {
    auto* const header = AddChildView(std::make_unique<views::BoxLayoutView>());
    header->SetInsideBorderInsets(
        gfx::Insets::TLBR(kSpacing - 2, kRowPadding, kSpacing, 4));
    header->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStart);
    auto* const texts =
        header->AddChildView(std::make_unique<views::BoxLayoutView>());
    texts->SetOrientation(views::BoxLayout::Orientation::kVertical);
    texts->SetBetweenChildSpacing(4);
    header->SetFlexForView(texts, 1);
    const auto add_label = [texts](int style, ui::ColorId color) {
      auto* const label = texts->AddChildView(std::make_unique<views::Label>(
          std::u16string(), views::style::CONTEXT_LABEL, style));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      label->SetBackgroundColor(kColorOmniboxResultsBackground);
      label->SetEnabledColor(color);
      return label;
    };
    add_label(views::style::STYLE_BODY_2_MEDIUM, kColorOmniboxText)
        ->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_LINKS_TITLE));
    // The host is at the start, so it's always seen.
    address_ =
        add_label(views::style::STYLE_BODY_3, kColorOmniboxResultsTextDimmed);

    auto* const close =
        header->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
            base::BindRepeating(&SpaceQuestion::Close, base::Unretained(this)),
            vector_icons::kCloseIcon, kCloseIconSize,
            kColorOmniboxResultsIcon));
    const std::u16string tooltip =
        l10n_util::GetStringUTF16(IDS_MUNKIN_LINKS_CLOSE);
    close->SetTooltipText(tooltip);
    close->GetViewAccessibility().SetName(tooltip);
  }

  views::View* FindRow(const std::string& space) const {
    for (views::View* row : rows_->children()) {
      if (static_cast<SpaceRow*>(row)->space() == space) {
        return row;
      }
    }
    return rows_->children().front();
  }

  // The id, the icon and the name of a space.
  using Shown = std::tuple<std::string, std::string, std::u16string>;

  std::vector<Shown> GetShown() const {
    const SpacesService& service = spaces_->service();
    std::vector<Shown> shown;
    for (size_t i = 0; i < service.spaces().size(); ++i) {
      const Space& space = service.spaces()[i];
      shown.emplace_back(space.id, space.icon, service.GetDisplayName(i));
    }
    return shown;
  }

  void UpdateRows() {
    // Removing the rows moves the focus.
    const std::string chosen = chosen_;
    const SpacesService& service = spaces_->service();
    rows_->RemoveAllChildViews();
    shown_ = GetShown();
    for (size_t i = 0; i < service.spaces().size(); ++i) {
      const Space& space = service.spaces()[i];
      rows_->AddChildView(std::make_unique<SpaceRow>(
          space.id, service.GetDisplayName(i), *GetSpaceIcon(space.icon).icon,
          i < kNumberKeys ? static_cast<int>(i) + 1 : 0,
          base::BindRepeating(
              [](SpaceQuestion* question, const std::string& space) {
                question->chosen_ = space;
              },
              base::Unretained(this), space.id),
          base::BindRepeating(&SpaceQuestion::Answer, base::Unretained(this),
                              space.id)));
    }
    if (GetWidget()) {
      FindRow(chosen)->RequestFocus();
    }
    PreferredSizeChanged();
  }

  // It also runs for changes in the tabs, that don't matter here.
  void OnSpacesChanged() {
    if (!is_answered_ && spaces_ && shown_ != GetShown()) {
      UpdateRows();
    }
  }

  void Answer(const std::string& space) {
    // It takes a moment to close.
    if (is_answered_ || !spaces_) {
      return;
    }
    is_answered_ = true;
    const base::WeakPtr<WindowSpaces> spaces = spaces_;
    BrowserWindowInterface* const browser = &this->browser();
    const StartupTabs links = std::move(links_);
    if (remember_->GetVisible() && remember_->GetChecked()) {
      spaces->service().SetSpaceForSite(site_, space);
    }
    Discard();
    Open(browser, spaces.get(), space, links);
  }

  static void Open(BrowserWindowInterface* browser,
                   WindowSpaces* spaces,
                   const std::string& space,
                   const StartupTabs& links) {
    SpacesService& service = spaces->service();
    const std::optional<size_t> index = service.GetIndex(space);
    if (!index) {
      return;
    }
    // A window that has just opened only for this has an empty tab.
    TabStripModel* const model = browser->GetTabStripModel();
    tabs::TabInterface* const active = model->GetActiveTab();
    const bool is_only_tab_empty =
        model->count() == 1 && !active->IsPinned() &&
        active->GetContents()->GetVisibleURL() == chrome::kChromeUINewTabURL &&
        !active->GetContents()->GetController().CanGoBack();

    {
      const auto new_tabs = spaces->PutNewTabsIn(space);
      bool is_first = true;
      for (const StartupTab& link : links) {
        NavigateParams params(browser, link.url,
                              ui::PAGE_TRANSITION_AUTO_TOPLEVEL);
        if (link.is_untrusted_launch) {
          params.initiator_origin = url::Origin();
        }
        params.disposition =
            is_first ? ui::mojom::WindowOpenDisposition::kNewForegroundTab
                     : ui::mojom::WindowOpenDisposition::kNewBackgroundTab;
        params.tabstrip_add_types =
            AddTabTypes::ADD_FORCE_INDEX |
            (is_first ? AddTabTypes::ADD_ACTIVE : AddTabTypes::ADD_NONE);
        params.tabstrip_index = model->count();
        params.storage_partition_config =
            GetNewTabPartition(browser->GetProfile(), service.spaces()[*index]);
        Navigate(&params);
        is_first = false;
      }
    }
    if (is_only_tab_empty) {
      active->Close();
    }
  }

  const base::WeakPtr<WindowSpaces> spaces_;
  StartupTabs links_;
  // The one of all the links, or an empty string if they have different ones.
  std::string site_;
  bool is_answered_ = false;
  // The space whose row has had the focus last.
  std::string chosen_;
  // What the rows show, to know whether they have to change.
  std::vector<Shown> shown_;
  raw_ptr<views::Label> address_ = nullptr;
  raw_ptr<views::View> rows_ = nullptr;
  raw_ptr<views::Checkbox> remember_ = nullptr;
  base::CallbackListSubscription spaces_subscription_;
};

BEGIN_METADATA(SpaceQuestion)
END_METADATA

}  // namespace

void ShowSpaceQuestion(StartupTabs links, BrowserWindowInterface* browser) {
  SpacesService* const service =
      SpacesServiceFactory::GetForProfile(browser->GetProfile());
  WindowSpaces* const spaces =
      service ? service->GetOrCreate(browser) : nullptr;
  if (!spaces) {
    return;
  }
  ui::BaseWindow* const window = browser->GetWindow();
  if (window->IsMinimized()) {
    window->Restore();
  }
  window->Show();
  window->Activate();

  if (auto* const open =
          views::AsViewClass<SpaceQuestion>(CenterBubbleView::From(browser))) {
    open->AddLinks(std::move(links));
    open->GetWidget()->Activate();
    return;
  }
  CenterBubbleView::Show(
      std::make_unique<SpaceQuestion>(browser, spaces, std::move(links)),
      l10n_util::GetStringUTF16(IDS_MUNKIN_LINKS_TITLE),
      /*closes_on_deactivate=*/false);
}

}  // namespace munkin
