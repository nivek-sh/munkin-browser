// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_panel.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "base/auto_reset.h"
#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/i18n/message_formatter.h"
#include "base/i18n/number_formatting.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/rand_util.h"
#include "base/scoped_observation.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/ai/agent_session.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "chrome/browser/ui/munkin/boosts/boost_choices.h"
#include "chrome/browser/ui/munkin/boosts/boost_prompt.h"
#include "chrome/browser/ui/munkin/boosts/boost_store.h"
#include "chrome/browser/ui/munkin/boosts/boosts_dialog.h"
#include "chrome/browser/ui/munkin/boosts/tab_boosts.h"
#include "chrome/browser/ui/munkin/icons/vector_icons.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "chrome/browser/ui/munkin/themes/theme_slider.h"
#include "chrome/grit/generated_resources.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/accelerators/menu_label_accelerator_util.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_id.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/text_constants.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/button/toggle_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/textarea/textarea.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

namespace munkin {

namespace {

constexpr int kWidth = 288;
constexpr int kSpacing = 10;
constexpr int kRowSpacing = 8;
constexpr int kIconSize = 16;
constexpr int kCssHeight = 76;
constexpr int kTextSizeStep = 10;
constexpr int kTextSizeWidth = 44;
constexpr base::TimeDelta kMaxAnswerTime = base::Minutes(3);

// What the menus can do. The last ones show the hidden parts again.
enum MenuCommand { kExport, kDelete, kShowAll, kFirstPart };

class BoostPanelView : public views::BoxLayoutView,
                       public views::SliderListener,
                       public views::TextfieldController,
                       public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(BoostPanelView, views::BoxLayoutView)

 public:
  BoostPanelView(BrowserWindowInterface* browser, TabBoosts* tab)
      : browser_(*browser),
        tab_(tab->GetWeakPtr()),
        site_(tab->GetSite()),
        ai_(AiServiceFactory::GetForProfile(browser->GetProfile())) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    AddTopRow();
    AddColors();
    is_dark_ =
        AddToggle(this, IDS_MUNKIN_BOOSTS_DARK, &BoostPanelView::OnDarkPressed);
    AddText();
    AddHiddenParts();
    AddCss();
    own_ = AddToggle(this, IDS_MUNKIN_BOOSTS_ONLY_THIS_SPACE,
                     &BoostPanelView::OnOwnPressed);
    if (ai_ && ai_->IsAvailable()) {
      AddAi();
    }

    changed_subscription_ = tab->RegisterChanged(base::BindRepeating(
        &BoostPanelView::OnTabChanged, base::Unretained(this)));
    active_tab_subscription_ =
        browser->RegisterActiveTabDidChange(base::BindRepeating(
            [](BoostPanelView* panel, BrowserWindowInterface*) {
              panel->CloseWidget();
            },
            base::Unretained(this)));
    Update();
  }

  ~BoostPanelView() override {
    changed_subscription_ = {};
    code_->set_controller(nullptr);
    css_->set_controller(nullptr);
    if (question_) {
      question_->set_controller(nullptr);
    }
    if (tab_) {
      if (is_picking_) {
        tab_->StopPicking();
      }
      if (tab_->is_previewing()) {
        tab_->SetPreview(std::nullopt);
      }
    }
  }

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        kWidth, GetLayoutManager()->GetPreferredHeightForWidth(this, kWidth));
  }

 private:
  // views::SliderListener:
  void SliderValueChanged(views::Slider* sender,
                          float value,
                          float old_value,
                          views::SliderChangeReason reason) override {
    if (reason == views::SliderChangeReason::kByUser) {
      Change([value](Boost& boost) {
        boost.intensity =
            Boost::kMinIntensity +
            std::lround(value * (Boost::kMaxIntensity - Boost::kMinIntensity));
      });
    }
  }

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override {
    if (sender == css_) {
      const base::AutoReset<bool> writing(&is_writing_, true);
      Change(
          [&](Boost& boost) { boost.css = base::UTF16ToUTF8(new_contents); });
    } else if (sender == code_) {
      std::string text =
          base::UTF16ToUTF8(base::TrimWhitespace(new_contents, base::TRIM_ALL));
      if (!text.starts_with('#')) {
        text.insert(0, "#");
      }
      const std::optional<SkColor> color = ParseColor(text);
      sender->SetInvalid(!color && text.size() > 1);
      if (color) {
        const base::AutoReset<bool> writing(&is_writing_, true);
        Change([&](Boost& boost) { boost.color = color; });
      }
    } else {
      ask_->SetEnabled(!new_contents.empty());
    }
  }
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override {
    if (sender != question_ || key_event.type() != ui::EventType::kKeyPressed ||
        key_event.key_code() != ui::VKEY_RETURN) {
      return false;
    }
    Ask();
    return true;
  }

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override {
    if (!tab_) {
      return;
    }
    switch (command_id) {
      case kExport:
        ExportBoost(&browser_.get(), site_, tab_->GetBoost());
        break;
      case kDelete:
        // The general one is still there for the other spaces.
        if (HasOwn()) {
          SetHasOwnBoost(tab_->prefs(), site_, tab_->GetSpace(), false);
        } else {
          tab_->SetBoost(Boost());
        }
        break;
      case kShowAll:
        ShowBoostsDialog(&browser_.get());
        break;
      default:
        Change([&](Boost& boost) {
          const size_t index = command_id - kFirstPart;
          if (index < boost.hidden.size()) {
            boost.hidden.erase(boost.hidden.begin() + index);
          }
        });
    }
  }

  std::unique_ptr<views::BoxLayoutView> CreateRow() {
    auto row = std::make_unique<views::BoxLayoutView>();
    row->SetBetweenChildSpacing(kRowSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    return row;
  }

  // Adds a row to `parent` that starts with `text`.
  views::BoxLayoutView* AddRow(views::View* parent, int text) {
    auto* const row = parent->AddChildView(CreateRow());
    auto* const label = row->AddChildView(
        std::make_unique<views::Label>(l10n_util::GetStringUTF16(text)));
    label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    row->SetFlexForView(label, 1);
    return row;
  }

  views::ToggleButton* AddToggle(views::View* parent,
                                 int name,
                                 void (BoostPanelView::*pressed)()) {
    return AddToggleTo(AddRow(parent, name), name, pressed);
  }
  views::ToggleButton* AddToggleTo(views::View* row,
                                   int name,
                                   void (BoostPanelView::*pressed)()) {
    auto* const toggle =
        row->AddChildView(std::make_unique<views::ToggleButton>(
            base::BindRepeating(pressed, base::Unretained(this))));
    toggle->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(name));
    return toggle;
  }

  views::ImageButton* AddIconButton(views::View* row,
                                    int name,
                                    const gfx::VectorIcon& icon,
                                    void (BoostPanelView::*pressed)()) {
    auto* const button =
        row->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
            base::BindRepeating(pressed, base::Unretained(this)), icon,
            kIconSize));
    button->SetTooltipText(l10n_util::GetStringUTF16(name));
    button->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(name));
    return button;
  }

  views::MdTextButton* AddTextButton(views::View* parent,
                                     int text,
                                     void (BoostPanelView::*pressed)()) {
    return parent->AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(pressed, base::Unretained(this)),
        text ? l10n_util::GetStringUTF16(text) : std::u16string()));
  }

  void AddTopRow() {
    auto* const row = AddRow(this, IDS_MUNKIN_BOOSTS_USE);
    more_ = AddIconButton(row, IDS_MUNKIN_BOOSTS_MORE, kMoreHorizIcon,
                          &BoostPanelView::ShowMoreMenu);
    is_on_ =
        AddToggleTo(row, IDS_MUNKIN_BOOSTS_USE, &BoostPanelView::OnOnPressed);
  }

  void AddColors() {
    colors_ = AddChildView(std::make_unique<BoostColors>(base::BindRepeating(
        [](BoostPanelView* panel, std::optional<SkColor> color) {
          panel->Change([&](Boost& boost) { boost.color = color; });
        },
        base::Unretained(this))));
    auto* const row = AddChildView(CreateRow());
    intensity_ = row->AddChildView(std::make_unique<ThemeSlider>(this));
    intensity_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_INTENSITY));
    row->SetFlexForView(intensity_, 1);
    code_ = row->AddChildView(std::make_unique<views::Textfield>());
    code_->SetController(this);
    code_->SetDefaultWidthInChars(9);
    code_->SetPlaceholderText(u"#8b5cf6");
    code_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_COLOR));
  }

  void AddText() {
    fonts_ = AddChildView(std::make_unique<BoostFonts>(base::BindRepeating(
        [](BoostPanelView* panel, Boost::Font font) {
          panel->Change([&](Boost& boost) { boost.font = font; });
        },
        base::Unretained(this))));

    auto* const size = AddRow(this, IDS_MUNKIN_BOOSTS_TEXT_SIZE);
    smaller_ = AddIconButton(size, IDS_MUNKIN_BOOSTS_TEXT_SMALLER, kRemoveIcon,
                             &BoostPanelView::MakeSmaller);
    text_size_ = size->AddChildView(std::make_unique<views::Label>());
    text_size_->SetPreferredSize(gfx::Size(kTextSizeWidth, 20));
    bigger_ = AddIconButton(size, IDS_MUNKIN_BOOSTS_TEXT_BIGGER, kAddIcon,
                            &BoostPanelView::MakeBigger);
  }

  void AddHiddenParts() {
    pick_ = AddTextButton(this, IDS_MUNKIN_BOOSTS_HIDE_PART,
                          &BoostPanelView::OnPickPressed);
    hidden_row_ = AddChildView(CreateRow());
    // It goes to the menu with their names.
    hidden_ =
        AddTextButton(hidden_row_, 0, &BoostPanelView::ShowHiddenPartsMenu);
    hidden_->SetStyle(ui::ButtonStyle::kText);
    hidden_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    hidden_->SetTooltipText(
        l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_HIDDEN_TOOLTIP));
    hidden_row_->SetFlexForView(hidden_, 1);
    AddTextButton(hidden_row_, IDS_MUNKIN_BOOSTS_UNDO,
                  &BoostPanelView::ShowLastPart)
        ->SetStyle(ui::ButtonStyle::kText);
    similar_ = AddTextButton(this, 0, &BoostPanelView::HideSimilar);
    similar_->SetStyle(ui::ButtonStyle::kText);
  }

  void AddCss() {
    css_ = AddChildView(std::make_unique<views::Textarea>());
    css_->SetController(this);
    css_->SetFontList(gfx::FontList({"Consolas", "Menlo", "monospace"},
                                    gfx::Font::NORMAL, 12,
                                    gfx::Font::Weight::NORMAL));
    css_->SetPlaceholderText(u"h1 { font-style: italic }");
    css_->GetViewAccessibility().SetName(u"CSS");
    css_->SetPreferredSize(gfx::Size(kWidth, kCssHeight));
  }

  void AddAi() {
    question_ = AddChildView(std::make_unique<views::Textfield>());
    question_->SetController(this);
    question_->SetPlaceholderText(
        l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_ASK_PLACEHOLDER));
    question_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_ASK_PLACEHOLDER));
    answer_ = AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    answer_->SetMultiLine(true);
    answer_->SetMaxLines(6);
    answer_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    ask_ = AddTextButton(this, 0, &BoostPanelView::OnAskPressed);
    ask_->SetEnabled(false);
    proposal_ = AddChildView(CreateRow());
    AddTextButton(proposal_, IDS_MUNKIN_BOOSTS_KEEP, &BoostPanelView::Keep)
        ->SetStyle(ui::ButtonStyle::kProminent);
    AddTextButton(proposal_, IDS_MUNKIN_BOOSTS_DISCARD,
                  &BoostPanelView::Discard);
  }

  // Changes the boost with `change`, and turns it on to see it.
  template <typename Function>
  void Change(Function change) {
    if (!tab_) {
      return;
    }
    Boost boost = tab_->GetBoost();
    change(boost);
    boost.is_on = true;
    tab_->SetBoost(boost);
  }

  bool HasOwn() const {
    return HasOwnBoost(tab_->prefs(), site_, tab_->GetSpace());
  }

  void OnOnPressed() {
    Boost boost = tab_->GetBoost();
    boost.is_on = is_on_->GetIsOn();
    tab_->SetBoost(boost);
  }

  void OnDarkPressed() {
    const bool is_dark = is_dark_->GetIsOn();
    Change([is_dark](Boost& boost) { boost.is_dark = is_dark; });
  }

  void OnOwnPressed() {
    SetHasOwnBoost(tab_->prefs(), site_, tab_->GetSpace(), own_->GetIsOn());
    // Both can be the same.
    Update();
  }

  void ChangeTextSize(int difference) {
    Change([difference](Boost& boost) {
      boost.text_size = std::clamp(boost.text_size + difference,
                                   Boost::kMinTextSize, Boost::kMaxTextSize);
    });
  }
  void MakeSmaller() { ChangeTextSize(-kTextSizeStep); }
  void MakeBigger() { ChangeTextSize(kTextSizeStep); }

  void OnPickPressed() {
    if (is_picking_) {
      // It answers that there's none.
      tab_->StopPicking();
      return;
    }
    is_picking_ = true;
    Pick();
    Update();
  }

  void Pick() {
    tab_->PickPart(
        base::BindOnce(&BoostPanelView::OnPicked, weak_factory_.GetWeakPtr()));
  }

  void OnPicked(std::optional<TabBoosts::Part> part) {
    if (part && tab_) {
      last_part_ = std::move(part);
      Change([this](Boost& boost) {
        if (boost.hidden.size() < Boost::kMaxHiddenParts) {
          boost.hidden.push_back(last_part_->part);
        }
      });
      // Usually there are more.
      Pick();
      return;
    }
    is_picking_ = false;
    Update();
  }

  void ShowLastPart() {
    Change([](Boost& boost) {
      if (!boost.hidden.empty()) {
        boost.hidden.pop_back();
      }
    });
  }

  void HideSimilar() {
    if (!last_part_) {
      return;
    }
    const std::string selector = last_part_->similar;
    last_part_.reset();
    Change([&](Boost& boost) {
      if (!boost.hidden.empty()) {
        boost.hidden.back().selector = selector;
      }
    });
  }

  void ShowMoreMenu() {
    menu_ = std::make_unique<ui::SimpleMenuModel>(this);
    if (!tab_->GetBoost().IsEmpty()) {
      menu_->AddItemWithStringId(kExport, IDS_MUNKIN_BOOSTS_EXPORT);
      menu_->AddItemWithStringId(kDelete, IDS_MUNKIN_BOOSTS_DELETE);
    }
    // The settings aren't for incognito windows.
    if (!browser_->GetProfile()->IsOffTheRecord()) {
      menu_->AddItemWithStringId(kShowAll, IDS_MUNKIN_BOOSTS_SHOW_ALL);
    }
    if (menu_->GetItemCount() > 0) {
      ShowMenu(more_);
    }
  }

  void ShowHiddenPartsMenu() {
    menu_ = std::make_unique<ui::SimpleMenuModel>(this);
    const Boost boost = tab_->GetBoost();
    menu_->AddTitle(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_SHOW_AGAIN));
    for (size_t i = 0; i < boost.hidden.size(); ++i) {
      menu_->AddItem(kFirstPart + i,
                     ui::EscapeMenuLabelAmpersands(GetName(boost.hidden[i])));
    }
    ShowMenu(hidden_);
  }

  void ShowMenu(views::View* anchor) {
    menu_runner_ = std::make_unique<views::MenuRunner>(menu_.get(), 0);
    menu_runner_->RunMenuAt(GetWidget(), nullptr, anchor->GetBoundsInScreen(),
                            views::MenuAnchorPosition::kTopLeft,
                            ui::mojom::MenuSourceType::kNone);
  }

  static std::u16string GetName(const Boost::HiddenPart& part) {
    return base::UTF8ToUTF16(part.name.empty() ? part.selector : part.name);
  }

  void OnAskPressed() {
    if (request_ || is_reading_page_) {
      StopAsking();
      Update();
    } else {
      Ask();
    }
  }

  void Ask() {
    if (request_ || is_reading_page_ || question_->GetText().empty()) {
      return;
    }
    Discard();
    answer_text_.clear();
    is_reading_page_ = true;
    tab_->GetOutline(base::BindOnce(&BoostPanelView::OnPageRead,
                                    ask_weak_factory_.GetWeakPtr()));
    Update();
  }

  void OnPageRead(const std::string& outline) {
    is_reading_page_ = false;
    if (!tab_) {
      return;
    }
    request_ = std::make_unique<AgentSession>(ai_, ai_->GetDefaultChoice(),
                                              GetBoostInstructions());
    request_->Ask(
        BuildBoostPrompt(base::UTF16ToUTF8(question_->GetText()),
                         tab_->web_contents()->GetLastCommittedURL().spec(),
                         outline, tab_->GetBoost(),
                         base::HexEncode(base::RandBytesAsVector(8))),
        kMaxAnswerTime,
        base::BindOnce(&BoostPanelView::OnAnswered,
                       ask_weak_factory_.GetWeakPtr()));
    Update();
  }

  void OnAnswered(AgentSession::Answer answer) {
    request_.reset();
    if (!tab_) {
      return;
    }
    if (answer.error) {
      answer_text_ =
          l10n_util::GetStringFUTF16(answer.error, GetProgramName16());
      if (!answer.error_detail.empty()) {
        answer_text_ += u"\n" + base::UTF8ToUTF16(answer.error_detail);
      }
      Update();
      return;
    }
    BoostAnswer parsed = ParseBoostAnswer(answer.text, tab_->GetBoost());
    answer_text_ = base::UTF8ToUTF16(parsed.text);
    if (parsed.boost) {
      question_->SetText(std::u16string());
      ask_->SetEnabled(false);
      tab_->SetPreview(std::move(parsed.boost));
    }
    Update();
  }

  void StopAsking() {
    ask_weak_factory_.InvalidateWeakPtrs();
    request_.reset();
    is_reading_page_ = false;
  }

  void Keep() {
    const Boost boost = tab_->GetBoost();
    answer_text_.clear();
    tab_->SetPreview(std::nullopt);
    tab_->SetBoost(boost);
  }

  void Discard() {
    if (tab_->is_previewing()) {
      answer_text_.clear();
      tab_->SetPreview(std::nullopt);
    }
  }

  std::u16string GetProgramName16() const {
    return base::UTF8ToUTF16(
        GetProgramName(ai_->GetAvailable(ai_->GetDefaultChoice()).program));
  }

  void OnTabChanged() {
    if (tab_->GetSite() == site_) {
      Update();
    } else {
      CloseWidget();
    }
  }

  void CloseWidget() {
    if (GetWidget()) {
      GetWidget()->Close();
    }
  }

  // Puts the boost in the controls.
  void Update() {
    if (!tab_) {
      return;
    }
    const Boost boost = tab_->GetBoost();
    const std::string space = tab_->GetSpace();
    is_on_->AnimateIsOn(boost.is_on && !boost.IsEmpty());
    is_on_->SetEnabled(!boost.IsEmpty());

    colors_->SetColor(boost.color);
    intensity_->SetEnabled(boost.color.has_value());
    intensity_->SetValue(
        static_cast<float>(boost.intensity - Boost::kMinIntensity) /
        (Boost::kMaxIntensity - Boost::kMinIntensity));
    // Not over what someone is writing.
    if (!is_writing_) {
      const std::u16string code =
          boost.color ? base::ASCIIToUTF16(FormatColor(*boost.color))
                      : std::u16string();
      if (code_->GetText() != code) {
        code_->SetText(code);
      }
      code_->SetInvalid(false);
      const std::u16string css = base::UTF8ToUTF16(boost.css);
      if (css_->GetText() != css) {
        css_->SetText(css);
      }
    }
    is_dark_->AnimateIsOn(boost.is_dark);
    fonts_->SetFont(boost.font);
    text_size_->SetText(base::FormatPercent(boost.text_size));
    smaller_->SetEnabled(boost.text_size > Boost::kMinTextSize);
    bigger_->SetEnabled(boost.text_size < Boost::kMaxTextSize);

    pick_->SetText(
        l10n_util::GetStringUTF16(is_picking_ ? IDS_MUNKIN_BOOSTS_HIDING_PARTS
                                              : IDS_MUNKIN_BOOSTS_HIDE_PART));
    pick_->SetStyle(is_picking_ ? ui::ButtonStyle::kProminent
                                : ui::ButtonStyle::kDefault);
    hidden_row_->SetVisible(!boost.hidden.empty());
    if (!boost.hidden.empty()) {
      hidden_->SetText(l10n_util::GetPluralStringFUTF16(
          IDS_MUNKIN_BOOSTS_HIDDEN_COUNT, boost.hidden.size()));
    }
    const bool has_similar = last_part_ && !last_part_->similar.empty() &&
                             !boost.hidden.empty() &&
                             boost.hidden.back() == last_part_->part;
    similar_->SetVisible(has_similar);
    if (has_similar) {
      similar_->SetText(l10n_util::GetStringFUTF16(
          IDS_MUNKIN_BOOSTS_HIDE_SIMILAR,
          base::FormatNumber(last_part_->similar_count)));
    }

    own_->parent()->SetVisible(!space.empty());
    own_->AnimateIsOn(HasOwn());
    // It changes what the proposal would be saved in.
    own_->SetEnabled(!tab_->is_previewing());

    if (question_) {
      const bool is_busy = request_ || is_reading_page_;
      question_->SetEnabled(!is_busy);
      question_->SetVisible(!tab_->is_previewing());
      answer_->SetText(is_busy
                           ? l10n_util::GetStringUTF16(IDS_MUNKIN_AI_THINKING)
                           : answer_text_);
      answer_->SetVisible(!answer_->GetText().empty());
      ask_->SetText(is_busy ? l10n_util::GetStringUTF16(IDS_MUNKIN_AI_STOP)
                            : l10n_util::GetStringFUTF16(IDS_MUNKIN_BOOSTS_ASK,
                                                         GetProgramName16()));
      ask_->SetEnabled(is_busy || !question_->GetText().empty());
      ask_->SetVisible(!tab_->is_previewing());
      proposal_->SetVisible(tab_->is_previewing());
    }
    PreferredSizeChanged();
  }

  const raw_ref<BrowserWindowInterface> browser_;
  // Null if the tab has been closed, or its page has been thrown away.
  const base::WeakPtr<TabBoosts> tab_;
  const std::string site_;
  // Null in incognito windows.
  const raw_ptr<AiService> ai_;
  base::CallbackListSubscription changed_subscription_;
  base::CallbackListSubscription active_tab_subscription_;

  bool is_writing_ = false;
  bool is_picking_ = false;
  std::optional<TabBoosts::Part> last_part_;
  // What the AI says, or why it doesn't.
  std::u16string answer_text_;
  bool is_reading_page_ = false;
  std::unique_ptr<AgentSession> request_;

  std::unique_ptr<ui::SimpleMenuModel> menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;

  raw_ptr<views::ImageButton> more_ = nullptr;
  raw_ptr<views::ToggleButton> is_on_ = nullptr;
  raw_ptr<BoostColors> colors_ = nullptr;
  raw_ptr<views::Slider> intensity_ = nullptr;
  raw_ptr<views::Textfield> code_ = nullptr;
  raw_ptr<views::ToggleButton> is_dark_ = nullptr;
  raw_ptr<BoostFonts> fonts_ = nullptr;
  raw_ptr<views::ImageButton> smaller_ = nullptr;
  raw_ptr<views::Label> text_size_ = nullptr;
  raw_ptr<views::ImageButton> bigger_ = nullptr;
  raw_ptr<views::MdTextButton> pick_ = nullptr;
  raw_ptr<views::BoxLayoutView> hidden_row_ = nullptr;
  raw_ptr<views::MdTextButton> hidden_ = nullptr;
  raw_ptr<views::MdTextButton> similar_ = nullptr;
  raw_ptr<views::Textarea> css_ = nullptr;
  raw_ptr<views::ToggleButton> own_ = nullptr;
  // These are null if there's no AI.
  raw_ptr<views::Textfield> question_ = nullptr;
  raw_ptr<views::Label> answer_ = nullptr;
  raw_ptr<views::MdTextButton> ask_ = nullptr;
  raw_ptr<views::View> proposal_ = nullptr;

  // For the question that the AI hasn't answered yet.
  base::WeakPtrFactory<BoostPanelView> ask_weak_factory_{this};
  base::WeakPtrFactory<BoostPanelView> weak_factory_{this};
};

BEGIN_METADATA(BoostPanelView)
END_METADATA

// Stays where someone leaves it, even if its size changes.
class BoostPanel : public views::BubbleDialogDelegate,
                   public views::WidgetObserver {
 public:
  BoostPanel(BrowserWindowInterface* browser,
             TabBoosts* tab,
             views::View* anchor)
      : views::BubbleDialogDelegate(anchor,
                                    views::BubbleBorder::TOP_RIGHT,
                                    views::BubbleBorder::DIALOG_SHADOW,
                                    /*autosize=*/true) {
    SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    SetTitle(l10n_util::GetStringFUTF16(IDS_MUNKIN_BOOSTS_TITLE,
                                        GetSiteForDisplay(tab->GetSite())));
    SetShowCloseButton(true);
    // The page is what it's about.
    set_close_on_deactivate(false);
    set_draggable(true);
    SetContentsView(std::make_unique<BoostPanelView>(browser, tab));
  }

  void Observe() { observation_.Observe(GetWidget()); }

 private:
  // views::BubbleDialogDelegate:
  gfx::Rect GetBubbleBounds() override {
    gfx::Rect bounds = views::BubbleDialogDelegate::GetBubbleBounds();
    if (offset_ && anchor_widget()) {
      bounds.set_origin(anchor_widget()->GetWindowBoundsInScreen().origin() +
                        *offset_);
    }
    placed_at_ = bounds.origin();
    return bounds;
  }

  // views::WidgetObserver:
  void OnWidgetBoundsChanged(views::Widget* widget,
                             const gfx::Rect& new_bounds) override {
    if (new_bounds.origin() != placed_at_ && anchor_widget()) {
      placed_at_ = new_bounds.origin();
      offset_ = new_bounds.origin() -
                anchor_widget()->GetWindowBoundsInScreen().origin();
    }
  }
  void OnWidgetDestroying(views::Widget* widget) override {
    observation_.Reset();
  }

  gfx::Point placed_at_;
  // From the window, once it has been moved.
  std::optional<gfx::Vector2d> offset_;
  base::ScopedObservation<views::Widget, views::WidgetObserver> observation_{
      this};
};

}  // namespace

views::Widget* ShowBoostPanel(BrowserWindowInterface* browser,
                              views::View* anchor) {
  tabs::TabInterface* const tab = browser->GetActiveTabInterface();
  TabBoosts* const boosts =
      tab ? TabBoosts::FromWebContents(tab->GetContents()) : nullptr;
  if (!boosts || boosts->GetSite().empty()) {
    return nullptr;
  }
  auto panel = std::make_unique<BoostPanel>(browser, boosts, anchor);
  BoostPanel* const panel_ptr = panel.get();
  views::Widget* const widget =
      views::BubbleDialogDelegate::CreateBubbleDeprecated(
          std::move(panel),
          views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  panel_ptr->Observe();
  widget->Show();
  return widget;
}

}  // namespace munkin
