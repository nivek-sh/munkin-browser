// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/centered_search.h"

#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/app/chrome_command_ids.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/ai/ai_column.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/center/center_bubble.h"
#include "chrome/browser/ui/munkin/search/action_row.h"
#include "chrome/browser/ui/munkin/search/picture.h"
#include "chrome/browser/ui/munkin/search/picture_engines.h"
#include "chrome/browser/ui/munkin/search/picture_methods.h"
#include "chrome/browser/ui/munkin/search/search_client.h"
#include "chrome/browser/ui/munkin/search/search_results.h"
#include "chrome/browser/ui/munkin/search/window_provider.h"
#include "chrome/browser/ui/munkin/start/window_start.h"
#include "chrome/browser/ui/omnibox/omnibox_controller.h"
#include "chrome/browser/ui/omnibox/omnibox_edit_model.h"
#include "chrome/browser/ui/views/chrome_typography.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/location_bar/selected_keyword_view.h"
#include "chrome/browser/ui/views/omnibox/omnibox_view_views.h"
#include "chrome/browser/ui/window_feature_controller/window_feature_controller.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/autocomplete_controller.h"
#include "components/omnibox/browser/omnibox_client.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/template_url_service.h"
#include "components/tabs/public/tab_interface.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/event_handler.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_operations.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/touch_selection/touch_editing_controller.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

constexpr int kKeywordRadius = 8;
constexpr int kFieldHeight = 48;
constexpr int kFieldIconSize = 20;
constexpr int kFieldSpacing = 12;
constexpr int kChipSize = 34;
constexpr int kChipRadius = 8;
constexpr int kRemoveSize = 16;
constexpr int kRemoveIconSize = 10;
// How much the button sticks out of the picture.
constexpr int kRemoveOverhang = 5;

// The address bar's text field, without an address bar.
class SearchField : public OmniboxViewViews {
  METADATA_HEADER(SearchField, OmniboxViewViews)

 public:
  // `paste` runs instead of pasting, and it can do it with PasteText().
  SearchField(OmniboxController* controller,
              const gfx::FontList& font,
              base::RepeatingClosure paste)
      : OmniboxViewViews(/*popup_window_mode=*/false,
                         controller,
                         /*location_bar_view=*/nullptr,
                         font),
        paste_(std::move(paste)) {
    // The address bar has it, and what looks for it expects that one.
    ClearProperty(views::kElementIdentifierKey);
    SetBorder(nullptr);
  }

  void PasteText() {
    OmniboxViewViews::ExecuteCommand(kPasteCommand, ui::EF_NONE);
  }

  // OmniboxViewViews:
  void ExecuteCommand(int command_id, int event_flags) override {
    if (command_id == kPasteCommand) {
      paste_.Run();
    } else {
      OmniboxViewViews::ExecuteCommand(command_id, event_flags);
    }
  }
  bool IsCommandIdEnabled(int command_id) const override {
    // It only knows about text, and there may be a picture.
    return command_id == kPasteCommand ||
           OmniboxViewViews::IsCommandIdEnabled(command_id);
  }
  void UpdateContextMenu(ui::SimpleMenuModel* menu_contents) override {
    // The rest of the address bar's own items ask the address bar to run them.
    const std::optional<size_t> paste =
        menu_contents->GetIndexOfCommandId(kPasteCommand);
    if (paste) {
      menu_contents->InsertItemWithStringIdAt(*paste + 1, IDC_PASTE_AND_GO,
                                              IDS_PASTE_AND_GO);
    }
  }
  void OnThemeChanged() override {
    OmniboxViewViews::OnThemeChanged();
    SetBackgroundColor(SK_ColorTRANSPARENT);
  }

 private:
  static constexpr int kPasteCommand =
      std::to_underlying(ui::TouchEditable::MenuCommands::kPaste);

  const base::RepeatingClosure paste_;
};

BEGIN_METADATA(SearchField)
END_METADATA

// Takes the keys for which the text fields do something else, as Escape, that
// the one of the address bar needs to have pressed several times.
class KeyHandler : public ui::EventHandler {
 public:
  // `on_key` returns whether it has done something with the key.
  explicit KeyHandler(base::RepeatingCallback<bool(const ui::KeyEvent&)> on_key)
      : on_key_(std::move(on_key)) {}

  // ui::EventHandler:
  void OnKeyEvent(ui::KeyEvent* event) override {
    if (event->type() == ui::EventType::kKeyPressed && on_key_.Run(*event)) {
      event->SetHandled();
      event->StopPropagation();
    }
  }

 private:
  const base::RepeatingCallback<bool(const ui::KeyEvent&)> on_key_;
};

// The picture that has been pasted, with a button that removes it.
class PictureChip : public views::View {
  METADATA_HEADER(PictureChip, views::View)

 public:
  PictureChip(const gfx::ImageSkia& picture, base::RepeatingClosure remove) {
    SetPreferredSize(gfx::Size(kChipSize + kRemoveOverhang,
                               kChipSize + 2 * kRemoveOverhang));
    auto* const image = AddChildView(
        std::make_unique<views::ImageView>(ui::ImageModel::FromImageSkia(
            gfx::ImageSkiaOperations::CreateCroppedCenteredRoundRectImage(
                gfx::Size(kChipSize, kChipSize), GetCornerRadius(kChipRadius),
                picture))));
    image->SetBounds(0, kRemoveOverhang, kChipSize, kChipSize);
    image->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_MUNKIN_AI_PICTURE));

    auto* const button =
        AddChildView(std::make_unique<views::ImageButton>(std::move(remove)));
    button->SetImageModel(views::Button::STATE_NORMAL,
                          ui::ImageModel::FromVectorIcon(
                              vector_icons::kCloseIcon,
                              kColorOmniboxResultsBackground, kRemoveIconSize));
    button->SetImageHorizontalAlignment(views::ImageButton::ALIGN_CENTER);
    button->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);
    button->SetBackground(
        views::CreateRoundedRectBackground(kColorOmniboxText, kRemoveSize / 2));
    const std::u16string name =
        l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_PICTURE_REMOVE);
    button->SetTooltipText(name);
    button->GetViewAccessibility().SetName(name);
    button->SetBounds(kChipSize + kRemoveOverhang - kRemoveSize, 0, kRemoveSize,
                      kRemoveSize);
  }
};

BEGIN_METADATA(PictureChip)
END_METADATA

class SearchView : public CenterBubbleView,
                   public views::TextfieldController,
                   public PictureMethods::Delegate {
  METADATA_HEADER(SearchView, CenterBubbleView)

 public:
  SearchView(BrowserWindowInterface* browser, SearchTarget target)
      : CenterBubbleView(browser),
        target_(target),
        tab_(browser->GetActiveTabInterface()) {
    auto client = std::make_unique<SearchClient>(
        browser, target,
        base::BindRepeating(&SearchView::OnTextChanged, base::Unretained(this)),
        base::BindRepeating(&SearchView::Close, base::Unretained(this)));
    client_ = client.get();
    controller_ = std::make_unique<OmniboxController>(std::move(client));

    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row_ = row;
    row->SetInsideBorderInsets(gfx::Insets::VH(0, 12));
    row->SetBetweenChildSpacing(kFieldSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    row->SetMinimumCrossAxisSize(kFieldHeight);
    icon_ = row->AddChildView(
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
        controller_.get(), GetFieldFont(),
        base::BindRepeating(&SearchView::Paste, base::Unretained(this))));
    row->SetFlexForView(field_, 1);

    results_ = AddChildView(std::make_unique<SearchResults>(
        controller_.get(),
        base::BindRepeating(&SearchView::PreferredSizeChanged,
                            base::Unretained(this))));
    const AiService* const ai =
        AiServiceFactory::GetForProfile(browser->GetProfile());
    AiColumn* const column = AiColumn::From(browser);
    if (ai && ai->IsAvailable() && column) {
      ask_row_ = AddChildView(std::make_unique<ActionRow>(
          ui::ImageModel::FromVectorIcon(vector_icons::kChatIcon,
                                         kColorOmniboxResultsIcon),
          column->GetAskLabel(), /*detail=*/std::u16string(),
          l10n_util::GetStringUTF16(IDS_MUNKIN_AI_ASK_KEY),
          base::BindRepeating(base::IgnoreResult(&SearchView::Ask),
                              base::Unretained(this))));
      ask_row_->SetVisible(false);
    }
    field_->AddPreTargetHandler(&key_handler_);

    // The address is the one of the page that was showing.
    active_tab_subscription_ =
        browser->RegisterActiveTabDidChange(base::BindRepeating(
            &SearchView::OnActiveTabChanged, base::Unretained(this)));
  }

  ~SearchView() override {
    ResetBubble();
    // They use the controller.
    field_->RemovePreTargetHandler(&key_handler_);
    DetachQuestion();
    field_ = nullptr;
    results_ = nullptr;
    ask_row_ = nullptr;
    keyword_ = nullptr;
    chip_ = nullptr;
    methods_ = nullptr;
    icon_ = nullptr;
    row_ = nullptr;
    client_ = nullptr;
    RemoveAllChildViews();
    if (WindowStart* const start = WindowStart::From(&browser())) {
      start->OnSearchDismissed();
    }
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

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override {
    methods_->SetHasText(!GetPictureQuestion().empty());
    PreferredSizeChanged();
  }

  // PictureMethods::Delegate:
  void SearchPicture(const PictureEngine& engine) override {
    // This closes the search.
    client_->SearchPicture(engine, *picture_, GetPictureQuestion());
  }
  void AskAboutPicture() override {
    std::u16string question = GetPictureQuestion();
    if (question.empty()) {
      question = l10n_util::GetStringUTF16(IDS_MUNKIN_AI_PICTURE_QUESTION);
    }
    AiColumn* const column = AiColumn::From(&browser());
    // As in Ask(). It deletes itself later.
    Discard();
    column->AskAboutPicture(base::UTF16ToUTF8(question),
                            std::move(picture_->jpeg),
                            std::move(picture_->thumbnail_jpeg));
  }
  void SearchText() override {
    client_->SearchText(*controller_->client()
                             ->GetTemplateURLService()
                             ->GetDefaultSearchProvider(),
                        GetPictureQuestion());
  }

 private:
  static gfx::FontList GetFieldFont() {
    return views::TypographyProvider::Get()
        .GetFont(CONTEXT_OMNIBOX_PRIMARY, views::style::STYLE_PRIMARY)
        .DeriveWithSizeDelta(2);
  }

  bool OnKey(const ui::KeyEvent& event) {
    const int modifiers =
        event.flags() & (ui::EF_SHIFT_DOWN | ui::EF_CONTROL_DOWN |
                         ui::EF_ALT_DOWN | ui::EF_COMMAND_DOWN);
    const ui::KeyboardCode key = event.key_code();
    if (key == ui::VKEY_ESCAPE) {
      Close();
      return true;
    }
    if ((key == ui::VKEY_V && modifiers == ui::EF_PLATFORM_ACCELERATOR) ||
        (key == ui::VKEY_INSERT && modifiers == ui::EF_SHIFT_DOWN)) {
      Paste();
      return true;
    }
    if (key == ui::VKEY_RETURN && modifiers == ui::EF_CONTROL_DOWN) {
      return picture_ ? methods_->ChooseAi() : Ask();
    }
    if (!picture_ || modifiers) {
      return false;
    }
    switch (key) {
      case ui::VKEY_UP:
        methods_->MoveSelection(-1);
        return true;
      case ui::VKEY_DOWN:
        methods_->MoveSelection(1);
        return true;
      case ui::VKEY_RETURN:
        methods_->ChooseSelected();
        return true;
      case ui::VKEY_BACK:
        if (question_->GetText().empty()) {
          RemovePicture();
          return true;
        }
        return false;
      default:
        return false;
    }
  }

  void Paste() {
    ReadPictureToPaste(
        base::BindOnce(&SearchView::OnPasted, weak_factory_.GetWeakPtr()));
  }

  void OnPasted(PasteKind kind, std::optional<Picture> picture) {
    if (kind == PasteKind::kPicture) {
      SetPicture(*std::move(picture));
    } else if (picture_) {
      question_->ExecuteCommand(
          std::to_underlying(ui::TouchEditable::MenuCommands::kPaste),
          ui::EF_NONE);
    } else {
      // There's nothing to paste if it's a picture that can't be read.
      field_->PasteText();
    }
  }

  // Asks about `picture` with what has been typed, instead of showing
  // suggestions.
  void SetPicture(Picture picture) {
    const bool had_picture = picture_.has_value();
    picture_ = std::move(picture);
    if (had_picture) {
      row_->RemoveChildViewT(std::exchange(chip_, nullptr));
    } else {
      const OmniboxEditModel* const model = controller_->edit_model();
      // Otherwise it's the address of the page.
      const std::u16string text =
          model->user_input_in_progress() && !model->is_keyword_selected()
              ? model->user_text()
              : std::u16string();
      controller_->StopAutocomplete(/*clear_result=*/true);

      question_ = row_->AddChildView(std::make_unique<views::Textfield>());
      question_->SetFontList(GetFieldFont());
      question_->SetBorder(nullptr);
      question_->SetBackgroundColor(SK_ColorTRANSPARENT);
      question_->SetTextColorId(kColorOmniboxText);
      question_->SetPlaceholderTextColorId(kColorOmniboxResultsTextDimmed);
      const std::u16string hint =
          l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_PICTURE_HINT);
      question_->SetPlaceholderText(hint);
      question_->GetViewAccessibility().SetName(hint);
      question_->SetText(text);
      question_->set_controller(this);
      question_->AddPreTargetHandler(&key_handler_);
      row_->SetFlexForView(question_, 1);

      methods_ = AddChildView(
          std::make_unique<PictureMethods>(&browser(), /*delegate=*/this));
      methods_->SetHasText(!GetPictureQuestion().empty());
      question_->RequestFocus();
      for (views::View* const view : std::initializer_list<views::View*>{
               icon_, keyword_, field_, results_, ask_row_}) {
        if (view) {
          view->SetVisible(false);
        }
      }
    }
    chip_ = row_->AddChildViewAt(
        std::make_unique<PictureChip>(
            picture_->thumbnail,
            base::BindRepeating(&SearchView::RemovePictureSoon,
                                base::Unretained(this))),
        0);
    PreferredSizeChanged();
  }

  // The button can't be deleted by what it runs.
  void RemovePictureSoon() {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&SearchView::RemovePicture, weak_factory_.GetWeakPtr()));
  }

  void RemovePicture() {
    if (!picture_) {
      return;
    }
    const std::u16string text = GetPictureQuestion();
    picture_.reset();
    icon_->SetVisible(true);
    field_->SetVisible(true);
    results_->SetVisible(true);
    DetachQuestion();
    row_->RemoveChildViewT(std::exchange(question_, nullptr));
    row_->RemoveChildViewT(std::exchange(chip_, nullptr));
    RemoveChildViewT(std::exchange(methods_, nullptr));
    if (text.empty()) {
      field_->RevertAll();
      // As when it opens.
      field_->SetFocus(/*is_user_initiated=*/true);
    } else {
      field_->RequestFocus();
      field_->SetUserText(text, /*update_popup=*/true);
    }
    OnTextChanged();
    PreferredSizeChanged();
  }

  void DetachQuestion() {
    if (question_) {
      question_->set_controller(nullptr);
      question_->RemovePreTargetHandler(&key_handler_);
    }
  }

  std::u16string GetPictureQuestion() const {
    return std::u16string(
        base::TrimWhitespace(question_->GetText(), base::TRIM_ALL));
  }

  void OnActiveTabChanged(BrowserWindowInterface* browser) {
    // A new tab asks for the search before it's announced as the active one.
    if (browser->GetActiveTabInterface() != tab_) {
      Close();
    }
  }

  void OnTextChanged() {
    if (picture_) {
      return;
    }
    const OmniboxEditModel* const model = controller_->edit_model();
    const bool has_keyword = model->is_keyword_selected();
    if (has_keyword) {
      keyword_->SetText(
          SelectedKeywordView::GetKeywordLabelNames(
              model->keyword(), controller_->client()->GetTemplateURLService())
              .full_name);
    }
    keyword_->SetVisible(has_keyword);
    if (ask_row_ && ask_row_->GetVisible() != !GetQuestion().empty()) {
      ask_row_->SetVisible(!ask_row_->GetVisible());
      PreferredSizeChanged();
    }
  }

  // What has been typed, or nothing if it can't be asked.
  std::u16string GetQuestion() const {
    const OmniboxEditModel* const model = controller_->edit_model();
    return ask_row_ && model->user_input_in_progress() &&
                   !model->is_keyword_selected()
               ? std::u16string(
                     base::TrimWhitespace(field_->GetText(), base::TRIM_ALL))
               : std::u16string();
  }

  bool Ask() {
    const std::string question = base::UTF16ToUTF8(GetQuestion());
    if (question.empty()) {
      return false;
    }
    AiColumn* const column = AiColumn::From(&browser());
    // The focus goes back to the page first, and then to the column.
    Discard();
    column->Ask(question);
    return true;
  }

  const SearchTarget target_;
  // Only to compare it, because it may be gone.
  const raw_ptr<tabs::TabInterface, DisableDanglingPtrDetection> tab_;
  std::unique_ptr<OmniboxController> controller_;
  // The one of `controller_`.
  raw_ptr<SearchClient> client_ = nullptr;
  KeyHandler key_handler_{
      base::BindRepeating(&SearchView::OnKey, base::Unretained(this))};
  raw_ptr<views::BoxLayoutView> row_ = nullptr;
  raw_ptr<views::ImageView> icon_ = nullptr;
  raw_ptr<views::Label> keyword_ = nullptr;
  raw_ptr<SearchField> field_ = nullptr;
  raw_ptr<SearchResults> results_ = nullptr;
  // Null if there's no AI to ask.
  raw_ptr<ActionRow> ask_row_ = nullptr;
  // The picture that has been pasted, if any, and what shows then in place of
  // the address bar's text field and the suggestions.
  std::optional<Picture> picture_;
  raw_ptr<PictureChip> chip_ = nullptr;
  raw_ptr<views::Textfield> question_ = nullptr;
  raw_ptr<PictureMethods> methods_ = nullptr;
  base::CallbackListSubscription active_tab_subscription_;
  base::WeakPtrFactory<SearchView> weak_factory_{this};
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

  if (!is_user_initiated) {
    if (WindowStart* const start = WindowStart::From(browser)) {
      start->OnSearchNeeded();
    }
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
                         l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_ACCNAME),
                         /*closes_on_deactivate=*/true);
  // Selects the address and asks for the first suggestions.
  view->field()->SetFocus(/*is_user_initiated=*/true);
  if (WindowStart* const start = WindowStart::From(browser)) {
    start->OnSearchShown();
  }
  return true;
}

}  // namespace munkin
