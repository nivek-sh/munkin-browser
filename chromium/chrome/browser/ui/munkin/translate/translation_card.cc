// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/translation_card.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/i18n/string_compare.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/translate/chrome_translate_client.h"
#include "chrome/browser/ui/munkin/translate/ai_translator.h"
#include "chrome/browser/ui/munkin/translate/text_translation.h"
#include "chrome/browser/ui/munkin/translate/translator_picker.h"
#include "chrome/grit/generated_resources.h"
#include "components/translate/core/browser/translate_download_manager.h"
#include "components/translate/core/browser/translation_provider.h"
#include "components/translate/core/common/translate_errors.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/clipboard/scoped_clipboard_writer.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/text/bytes_formatting.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

using PrepareResult = translate::TranslationProvider::PrepareResult;

constexpr int kWidth = 400;
constexpr int kSpacing = 10;
constexpr int kMaxTextHeight = 300;
// More than this is a page rather than some text of it.
constexpr size_t kMaxLength = 20000;

struct Language {
  std::string code;
  std::u16string name;
};

std::u16string GetLanguageName(const std::string& code) {
  return l10n_util::GetDisplayNameForLocale(
      code, g_browser_process->GetApplicationLocale(), /*is_for_ui=*/true);
}

std::vector<Language> GetLanguages() {
  std::vector<std::string> codes;
  translate::TranslateDownloadManager::GetSupportedLanguages(
      /*translate_allowed=*/false, &codes);
  std::vector<Language> languages;
  for (std::string& code : codes) {
    std::u16string name = GetLanguageName(code);
    languages.push_back({.code = std::move(code), .name = std::move(name)});
  }
  std::ranges::sort(languages, {}, &Language::name);
  return languages;
}

class TranslationCard : public views::BoxLayoutView,
                        public content::WebContentsObserver {
  METADATA_HEADER(TranslationCard, views::BoxLayoutView)

 public:
  TranslationCard(content::WebContents* contents,
                  const std::u16string& text,
                  bool is_editable)
      : content::WebContentsObserver(contents),
        original_(text.substr(0, kMaxLength)),
        ai_(AiTranslatorFactory::GetForProfile(
            Profile::FromBrowserContext(contents->GetBrowserContext()))) {
    if (ai_ && !ai_->IsAvailable()) {
      ai_ = nullptr;
    }
    // The ones of the page are the best guess for its text.
    ChromeTranslateClient::FromWebContents(contents)->GetTranslateLanguages(
        contents, &source_, &target_, /*for_display=*/false);
    if (const std::string detected = DetectLanguage(original_);
        !detected.empty()) {
      source_ = detected;
    }

    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    AddTopRow();
    AddText();
    AddButtons(is_editable);
    AddOptions();
    TranslateOnDevice();
  }
  ~TranslationCard() override = default;

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        kWidth, GetLayoutManager()->GetPreferredHeightForWidth(this, kWidth));
  }

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override { Close(); }
  void OnVisibilityChanged(content::Visibility visibility) override {
    if (visibility == content::Visibility::HIDDEN) {
      Close();
    }
  }
  void WebContentsDestroyed() override {
    translation_.reset();
    Close();
  }

 private:
  std::unique_ptr<views::BoxLayoutView> CreateRow() {
    auto row = std::make_unique<views::BoxLayoutView>();
    row->SetBetweenChildSpacing(kSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    return row;
  }

  views::MdTextButton* AddButton(views::View* parent,
                                 const std::u16string& text,
                                 void (TranslationCard::*pressed)()) {
    return parent->AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(pressed, base::Unretained(this)), text));
  }

  void AddTopRow() {
    auto* const row = AddChildView(CreateRow());
    languages_ = row->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    languages_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    row->SetFlexForView(languages_, 1);
    who_ = row->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
  }

  void AddText() {
    auto* const scroll = AddChildView(std::make_unique<views::ScrollView>());
    scroll->ClipHeightTo(0, kMaxTextHeight);
    scroll->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll->SetBackgroundColor(std::nullopt);
    auto text = std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_DIALOG_BODY_TEXT);
    text->SetMultiLine(true);
    text->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    text->SetSelectable(true);
    text->SetMaximumWidth(kWidth);
    text_ = scroll->SetContents(std::move(text));
  }

  void AddButtons(bool is_editable) {
    auto* const row = AddChildView(CreateRow());
    download_ = AddButton(
        row, l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_DOWNLOAD_BUTTON),
        &TranslationCard::Download);
    download_->SetStyle(ui::ButtonStyle::kProminent);
    copy_ =
        AddButton(row, l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_COPY),
                  &TranslationCard::Copy);
    if (is_editable) {
      replace_ = AddButton(
          row, l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_REPLACE),
          &TranslationCard::Replace);
    }
    if (ai_) {
      use_ai_ =
          AddButton(row, std::u16string(), &TranslationCard::TranslateWithAi);
    }
  }

  void AddOptions() {
    auto* const row = AddChildView(CreateRow());
    destination_ = row->AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    destination_->SetMultiLine(true);
    destination_->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    row->SetFlexForView(destination_, 1);
    AddButton(row, l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_CHANGE),
              &TranslationCard::ToggleOptions)
        ->SetStyle(ui::ButtonStyle::kText);
    options_ = AddChildView(std::make_unique<views::BoxLayoutView>());
    options_->SetOrientation(views::BoxLayout::Orientation::kVertical);
    options_->SetBetweenChildSpacing(kSpacing);
    options_->SetCrossAxisAlignment(
        views::BoxLayout::CrossAxisAlignment::kStretch);
    options_->SetVisible(false);
  }

  // Asking for the models opens the program, so it waits until it's needed.
  void ToggleOptions() {
    if (options_->children().empty()) {
      all_languages_ = GetLanguages();
      std::vector<ui::SimpleComboboxModel::Item> names;
      for (const Language& language : all_languages_) {
        names.emplace_back(language.name);
      }
      target_list_ = AddListRow(
          options_, l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_INTO),
          std::make_unique<views::Combobox>(
              std::make_unique<ui::SimpleComboboxModel>(std::move(names))));
      const auto current =
          std::ranges::find(all_languages_, target_, &Language::code);
      if (current != all_languages_.end()) {
        target_list_->SetSelectedIndex(current - all_languages_.begin());
      }
      target_list_->SetCallback(base::BindRepeating(
          &TranslationCard::OnTargetChosen, base::Unretained(this)));
      if (ai_) {
        options_->AddChildView(std::make_unique<TranslatorPicker>(
            *ai_, base::BindRepeating(&TranslationCard::OnTranslatorChosen,
                                      base::Unretained(this))));
      }
    }
    options_->SetVisible(!options_->GetVisible());
    PreferredSizeChanged();
  }

  void OnTargetChosen() {
    target_ = all_languages_[*target_list_->GetSelectedIndex()].code;
    if (with_ai_) {
      TranslateWithAi();
    } else {
      TranslateOnDevice();
    }
  }

  void OnTranslatorChosen() {
    // The text goes to another company only by asking for it again.
    if (with_ai_) {
      Stop();
      with_ai_ = false;
    }
    Update();
  }

  void Stop() {
    translation_.reset();
    weak_factory_.InvalidateWeakPtrs();
    start_setup_.Reset();
    on_prepared_.Reset();
    is_working_ = false;
  }

  void TranslateOnDevice() {
    Stop();
    with_ai_ = false;
    translated_.clear();
    translate::TranslationProvider* const provider = GetDeviceProvider();
    if (source_ == target_) {
      ShowMessage(l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_SAME,
                                             GetLanguageName(target_)));
      return;
    }
    if (!provider) {
      ShowMessage(
          l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_ERROR_DEVICE));
      return;
    }
    is_working_ = true;
    ShowMessage(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_WORKING));
    provider->PrepareTranslation(
        source_, target_,
        *Profile::FromBrowserContext(web_contents()->GetBrowserContext())
             ->GetPrefs(),
        base::BindOnce(&TranslationCard::OnSetupNeeded,
                       weak_factory_.GetWeakPtr()),
        base::BindPostTaskToCurrentDefault(base::BindOnce(
            &TranslationCard::OnPrepared, weak_factory_.GetWeakPtr())));
  }

  translate::TranslationProvider* GetDeviceProvider() {
    translate::TranslationProvider* const provider =
        translate::GetTranslationProvider(
            *Profile::FromBrowserContext(web_contents()->GetBrowserContext())
                 ->GetPrefs());
    return provider && !provider->SendsTextOffDevice() ? provider : nullptr;
  }

  void OnSetupNeeded(
      const translate::TranslationProvider::Setup& setup,
      translate::TranslationProvider::StartSetupCallback start_setup,
      translate::TranslationProvider::PrepareCallback on_prepared) {
    is_working_ = false;
    start_setup_ = std::move(start_setup);
    on_prepared_ = std::move(on_prepared);
    ShowMessage(l10n_util::GetStringFUTF16(
        IDS_MUNKIN_TRANSLATE_DOWNLOAD, ui::FormatBytes(setup.download_size)));
  }

  void Download() {
    if (!start_setup_) {
      return;
    }
    is_working_ = true;
    ShowMessage(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_WORKING));
    std::move(start_setup_)
        .Run(base::BindRepeating(&TranslationCard::OnDownloading,
                                 weak_factory_.GetWeakPtr()),
             base::BindOnce(
                 [](translate::TranslationProvider::PrepareCallback done,
                    bool success) {
                   std::move(done).Run(success ? PrepareResult::kReady
                                               : PrepareResult::kFailed);
                 },
                 std::move(on_prepared_)));
    Update();
  }

  void OnDownloading(base::ByteSize done, base::ByteSize total) {
    ShowMessage(l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_DOWNLOADING,
                                           ui::FormatBytes(done),
                                           ui::FormatBytes(total)));
  }

  void OnPrepared(PrepareResult result) {
    translate::TranslationProvider* const provider = GetDeviceProvider();
    if (result != PrepareResult::kReady || !provider) {
      is_working_ = false;
      ShowMessage(l10n_util::GetStringUTF16(
          result == PrepareResult::kFailed ? IDS_MUNKIN_TRANSLATE_ERROR_DOWNLOAD
                                           : IDS_MUNKIN_TRANSLATE_ERROR_DEVICE));
      return;
    }
    Start(*provider);
  }

  void TranslateWithAi() {
    if (!ai_->IsAvailable()) {
      return;
    }
    Stop();
    with_ai_ = true;
    is_working_ = true;
    translated_.clear();
    ShowMessage(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_WORKING));
    Start(*ai_);
  }

  void Start(translate::TranslationProvider& provider) {
    translation_ = std::make_unique<TextTranslation>(
        provider, source_, target_, original_,
        base::BindRepeating(&TranslationCard::OnProgress,
                            base::Unretained(this)),
        base::BindOnce(&TranslationCard::OnDone, base::Unretained(this)));
  }

  void OnProgress(const std::u16string& translated) {
    translated_ = translated;
    ShowMessage(translated);
  }

  void OnDone(translate::TranslateErrors error) {
    is_working_ = false;
    translation_.reset();
    if (error == translate::TranslateErrors::NONE) {
      Update();
      return;
    }
    translated_.clear();
    ShowMessage(with_ai_ && !ai_->last_error().empty()
                    ? ai_->last_error()
                    : l10n_util::GetStringUTF16(
                          IDS_MUNKIN_TRANSLATE_ERROR_DEVICE));
  }

  void Copy() {
    ui::ScopedClipboardWriter(ui::ClipboardBuffer::kCopyPaste)
        .WriteText(translated_);
    copy_->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_COPIED));
  }

  void Replace() {
    web_contents()->Replace(translated_);
    Close();
  }

  void Close() {
    if (GetWidget()) {
      GetWidget()->Close();
    }
  }

  void ShowMessage(const std::u16string& message) {
    text_->SetText(message);
    Update();
  }

  void Update() {
    languages_->SetText(
        source_.empty() || source_ == "und" || source_ == "auto"
            ? GetLanguageName(target_)
            : l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_LANGUAGES,
                                         GetLanguageName(source_),
                                         GetLanguageName(target_)));
    who_->SetText(with_ai_ ? ai_->GetName()
                           : l10n_util::GetStringUTF16(
                                 IDS_MUNKIN_TRANSLATE_ON_DEVICE));
    const bool has_result = !translated_.empty() && !is_working_;
    download_->SetVisible(!start_setup_.is_null());
    copy_->SetVisible(has_result);
    copy_->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_COPY));
    if (replace_) {
      replace_->SetVisible(has_result);
    }
    if (use_ai_) {
      // It says where the text goes before it goes.
      use_ai_->SetVisible(!with_ai_ || (!is_working_ && !has_result));
      use_ai_->SetText(l10n_util::GetStringFUTF16(
          has_result ? IDS_MUNKIN_TRANSLATE_IMPROVE : IDS_MUNKIN_TRANSLATE_WITH,
          ai_->GetName()));
    }
    // It keeps its place when it's empty.
    destination_->SetText(use_ai_ && use_ai_->GetVisible()
                              ? GetDestination(ai_->GetChoice().program)
                              : std::u16string());
    PreferredSizeChanged();
  }

  const std::u16string original_;
  raw_ptr<AiTranslator> ai_;
  std::string source_;
  std::string target_;
  std::u16string translated_;
  bool with_ai_ = false;
  bool is_working_ = false;
  std::vector<Language> all_languages_;
  translate::TranslationProvider::StartSetupCallback start_setup_;
  translate::TranslationProvider::PrepareCallback on_prepared_;
  std::unique_ptr<TextTranslation> translation_;

  raw_ptr<views::Label> languages_ = nullptr;
  raw_ptr<views::Label> who_ = nullptr;
  raw_ptr<views::Label> text_ = nullptr;
  raw_ptr<views::MdTextButton> download_ = nullptr;
  raw_ptr<views::MdTextButton> copy_ = nullptr;
  raw_ptr<views::MdTextButton> replace_ = nullptr;
  raw_ptr<views::MdTextButton> use_ai_ = nullptr;
  raw_ptr<views::Label> destination_ = nullptr;
  raw_ptr<views::BoxLayoutView> options_ = nullptr;
  raw_ptr<views::Combobox> target_list_ = nullptr;
  base::WeakPtrFactory<TranslationCard> weak_factory_{this};
};

BEGIN_METADATA(TranslationCard)
END_METADATA

}  // namespace

void ShowTranslationCard(content::WebContents* contents,
                         const std::u16string& text,
                         const gfx::Rect& selection,
                         bool is_editable) {
  if (!ChromeTranslateClient::FromWebContents(contents) ||
      base::TrimWhitespace(text, base::TRIM_ALL).empty()) {
    return;
  }
  auto bubble = std::make_unique<views::BubbleDialogDelegate>(
      views::BubbleAnchor(), views::BubbleBorder::TOP_LEFT,
      views::BubbleBorder::DIALOG_SHADOW, /*autosize=*/true);
  bubble->SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
  bubble->SetShowCloseButton(false);
  bubble->SetAccessibleTitle(
      l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_SELECTION));
  bubble->set_parent_window(contents->GetTopLevelNativeWindow());
  bubble->SetAnchorRect(
      selection + contents->GetContainerBounds().OffsetFromOrigin());
  bubble->SetContentsView(
      std::make_unique<TranslationCard>(contents, text, is_editable));
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(bubble), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

}  // namespace munkin
