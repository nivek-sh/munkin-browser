// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/search/centered_search.h"

#include <memory>
#include <optional>
#include <utility>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/punku/center/center_bubble.h"
#include "chrome/browser/ui/punku/search/search_client.h"
#include "chrome/browser/ui/punku/search/search_results.h"
#include "chrome/browser/ui/punku/search/window_provider.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/selected_keyword_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/window_feature_controller/window_feature_controller.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/events/event.h"
#include "ui/events/event_handler.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/touch_selection/touch_editing_controller.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace punku {

namespace {

constexpr int kKeywordRadius = 8;
constexpr int kFieldHeight = 48;
constexpr int kFieldIconSize = 20;
constexpr int kFieldSpacing = 12;

// The address bar's text field, without an address bar.
class SearchField : public OmniboxViewViews {
  METADATA_HEADER(SearchField, OmniboxViewViews)

 public:
  SearchField(OmniboxController* controller, const gfx::FontList& font)
      : OmniboxViewViews(/*popup_window_mode=*/false,
                         controller,
                         /*location_bar_view=*/nullptr,
                         font) {
    // The address bar has it, and what looks for it expects that one.
    ClearProperty(views::kElementIdentifierKey);
    SetBorder(nullptr);
  }

  // OmniboxViewViews:
  void UpdateContextMenu(ui::SimpleMenuModel* menu_contents) override {
    // The rest of the address bar's own items ask the address bar to run them.
    const std::optional<size_t> paste = menu_contents->GetIndexOfCommandId(
        std::to_underlying(ui::TouchEditable::MenuCommands::kPaste));
    if (paste) {
      menu_contents->InsertItemWithStringIdAt(*paste + 1, IDC_PASTE_AND_GO,
                                              IDS_PASTE_AND_GO);
    }
  }
  void OnThemeChanged() override {
    OmniboxViewViews::OnThemeChanged();
    SetBackgroundColor(SK_ColorTRANSPARENT);
  }
};

BEGIN_METADATA(SearchField)
END_METADATA

// Closes the search with Escape, for which the address bar's text field needs
// to have it pressed several times.
class EscapeHandler : public ui::EventHandler {
 public:
  explicit EscapeHandler(base::RepeatingClosure callback)
      : callback_(std::move(callback)) {}

  // ui::EventHandler:
  void OnKeyEvent(ui::KeyEvent* event) override {
    if (event->type() == ui::EventType::kKeyPressed &&
        event->key_code() == ui::VKEY_ESCAPE) {
      event->SetHandled();
      event->StopPropagation();
      callback_.Run();
    }
  }

 private:
  const base::RepeatingClosure callback_;
};

class SearchView : public CenterBubbleView {
  METADATA_HEADER(SearchView, CenterBubbleView)

 public:
  SearchView(BrowserWindowInterface* browser, SearchTarget target)
      : CenterBubbleView(browser),
        target_(target),
        tab_(browser->GetActiveTabInterface()) {
    controller_ =
        std::make_unique<OmniboxController>(std::make_unique<SearchClient>(
            browser, target,
            base::BindRepeating(&SearchView::OnTextChanged,
                                base::Unretained(this)),
            base::BindRepeating(&SearchView::Close, base::Unretained(this))));

    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetInsideBorderInsets(gfx::Insets::VH(0, 12));
    row->SetBetweenChildSpacing(kFieldSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    row->SetMinimumCrossAxisSize(kFieldHeight);
    row->AddChildView(
        std::make_unique<views::ImageView>(ui::ImageModel::FromVectorIcon(
            vector_icons::kSearchIcon, kColorOmniboxResultsIcon,
            kFieldIconSize)));

    keyword_ = row->AddChildView(std::make_unique<views::Label>());
    keyword_->SetBorder(views::CreateEmptyBorder(gfx::Insets::VH(4, 10)));
    keyword_->SetBackground(views::CreateRoundedRectBackground(
        kColorOmniboxResultsChipBackground, kKeywordRadius));
    keyword_->SetEnabledColor(kColorOmniboxKeywordSelected);
    keyword_->SetVisible(false);

    controller_->autocomplete_controller()->AddProvider(
        base::MakeRefCounted<WindowProvider>(
            browser,
            base::BindRepeating(&SearchView::Close, base::Unretained(this))));

    field_ = row->AddChildView(std::make_unique<SearchField>(
        controller_.get(),
        views::TypographyProvider::Get()
            .GetFont(CONTEXT_OMNIBOX_PRIMARY, views::style::STYLE_PRIMARY)
            .DeriveWithSizeDelta(2)));
    row->SetFlexForView(field_, 1);

    results_ = AddChildView(std::make_unique<SearchResults>(
        controller_.get(),
        base::BindRepeating(&SearchView::PreferredSizeChanged,
                            base::Unretained(this))));
    field_->AddPreTargetHandler(&escape_handler_);

    // The address is the one of the page that was showing.
    active_tab_subscription_ =
        browser->RegisterActiveTabDidChange(base::BindRepeating(
            &SearchView::OnActiveTabChanged, base::Unretained(this)));
  }

  ~SearchView() override {
    ResetBubble();
    // They use the controller.
    field_->RemovePreTargetHandler(&escape_handler_);
    field_ = nullptr;
    results_ = nullptr;
    keyword_ = nullptr;
    RemoveAllChildViews();
  }

  SearchTarget target() const { return target_; }
  OmniboxViewViews* field() { return field_; }

  // CenterBubbleView:
  void AddedToWidget() override {
    // It needs the colors of the window.
    field_->Init();
    // Puts the address in it.
    field_->Update();
  }
  views::View* GetInitiallyFocused() override { return field_; }

 private:
  void OnActiveTabChanged(BrowserWindowInterface* browser) {
    // A new tab asks for the search before it's announced as the active one.
    if (browser->GetActiveTabInterface() != tab_) {
      Close();
    }
  }

  void OnTextChanged() {
    const OmniboxEditModel* const model = controller_->edit_model();
    const bool has_keyword = model->is_keyword_selected();
    if (has_keyword) {
      keyword_->SetText(
          SelectedKeywordView::GetKeywordLabelNames(
              model->keyword(), controller_->client()->GetTemplateURLService())
              .full_name);
    }
    keyword_->SetVisible(has_keyword);
  }

  const SearchTarget target_;
  // Only to compare it, because it may be gone.
  const raw_ptr<tabs::TabInterface, DisableDanglingPtrDetection> tab_;
  std::unique_ptr<OmniboxController> controller_;
  EscapeHandler escape_handler_{
      base::BindRepeating(&SearchView::Close, base::Unretained(this))};
  raw_ptr<views::Label> keyword_ = nullptr;
  raw_ptr<OmniboxViewViews> field_ = nullptr;
  raw_ptr<SearchResults> results_ = nullptr;
  base::CallbackListSubscription active_tab_subscription_;
};

BEGIN_METADATA(SearchView)
END_METADATA

SearchView* GetOpenSearch(BrowserWindowInterface* browser) {
  return views::AsViewClass<SearchView>(CenterBubbleView::From(browser));
}

}  // namespace

bool ShowCenteredSearch(BrowserWindowInterface* browser,
                        SearchTarget target,
                        bool is_user_initiated) {
  Profile* const profile = browser->GetProfile();
  if (!profile->GetPrefs()->GetBoolean(kCenteredSearchPref)) {
    return false;
  }
  if (target == SearchTarget::kNewTab &&
      !WindowFeatureController::From(browser)->SupportsWindowFeature(
          WindowFeatureController::WindowFeature::kFeatureTabStrip)) {
    // A popup has no tabs, so the new one goes to the last window with them.
    auto* const browsers = ProfileBrowserCollection::GetForProfile(profile);
    BrowserWindowInterface* tabbed = browsers->FindTabbedBrowser();
    if (!tabbed) {
      // Creates the window with an empty tab, that is the one to use.
      chrome::NewTab(browser, NewTabTypes::kNewTabCommand);
      target = SearchTarget::kCurrentTab;
      tabbed = browsers->FindTabbedBrowser();
      if (!tabbed) {
        return true;
      }
    }
    browser = tabbed;
    if (auto* const open = GetOpenSearch(browser)) {
      open->Discard();
    }
    if (browser->GetWindow()->IsMinimized()) {
      browser->GetWindow()->Restore();
    }
    browser->GetWindow()->Activate();
  }
  auto* const browser_view = BrowserView::GetBrowserViewForBrowser(browser);
  if (!browser_view ||
      browser->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
    return false;
  }

  if (!is_user_initiated &&
      (!browser_view->IsActive() || CenterBubbleView::From(browser))) {
    return true;
  }
  if (auto* const open = GetOpenSearch(browser)) {
    const bool is_same = open->target() == target;
    open->Discard();
    if (is_same) {
      return true;
    }
  } else if (auto* const question = CenterBubbleView::From(browser)) {
    // Someone has to answer it, and closing it would lose the links.
    question->GetWidget()->Activate();
    return true;
  }

  auto owned_view = std::make_unique<SearchView>(browser, target);
  SearchView* const view = owned_view.get();
  CenterBubbleView::Show(std::move(owned_view),
                         l10n_util::GetStringUTF16(IDS_PUNKU_SEARCH_ACCNAME),
                         /*closes_on_deactivate=*/true);
  // Selects the address and asks for the first suggestions.
  view->field()->SetFocus(/*is_user_initiated=*/true);
  return true;
}

}  // namespace punku
