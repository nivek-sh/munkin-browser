// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/page_translation.h"

#include <utility>

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/translate/chrome_translate_client.h"
#include "chrome/browser/ui/munkin/translate/ai_translator.h"
#include "chrome/browser/ui/munkin/translate/translator_picker.h"
#include "chrome/browser/ui/translate/translate_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/grit/generated_resources.h"
#include "components/translate/content/browser/page_translator.h"
#include "components/translate/core/browser/translate_manager.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/bubble/bubble_frame_view.h"
#include "ui/views/controls/button/md_text_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

using translate::PageTranslator;

constexpr int kSpacing = 8;
constexpr int kMaxMessageWidth = 360;
constexpr int kDistanceToEdge = 16;
constexpr int kStatusRadius = 20;

// Returns if `page` still translates, or will as more of it is read.
bool IsActive(const PageTranslator& page) {
  return page.state() == PageTranslator::State::kTranslating ||
         page.state() == PageTranslator::State::kWaiting;
}

void RevertTranslation(content::WebContents* contents) {
  // The bubble doesn't know, and would keep saying that it translates.
  if (BrowserView* const browser_view =
          BrowserView::GetBrowserViewForNativeWindow(
              contents->GetTopLevelNativeWindow())) {
    if (auto* const controller =
            TranslateController::From(browser_view->browser())) {
      controller->CloseBubble();
    }
  }
  ChromeTranslateClient::FromWebContents(contents)
      ->GetTranslateManager()
      ->RevertTranslation();
}

// How the translation with the AI goes, at the bottom of the page. It doesn't
// take the focus from it.
class StatusView : public views::BoxLayoutView {
  METADATA_HEADER(StatusView, views::BoxLayoutView)

 public:
  StatusView(PageTranslator* page, base::RepeatingClosure close)
      : page_(page->GetWeakPtr()) {
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    message_ = AddChildView(std::make_unique<views::Label>());
    message_->SetMultiLine(true);
    message_->SetMaximumWidth(kMaxMessageWidth);
    message_->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    stop_ = AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(&PageTranslator::Stop, page_),
        l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_STOP)));
    AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(&StatusView::ShowOriginal, base::Unretained(this)),
        l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_ORIGINAL)));
    close_ = AddChildView(
        views::BubbleFrameView::CreateCloseButton(std::move(close)));
    Update();
  }

  void Update() {
    const AiTranslator* const translator =
        static_cast<const AiTranslator*>(page_->provider());
    switch (page_->state()) {
      case PageTranslator::State::kTranslating:
        message_->SetText(
            l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_STATUS_WORKING));
        break;
      case PageTranslator::State::kWaiting:
        message_->SetText(
            l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_STATUS_WAITING));
        break;
      case PageTranslator::State::kStopped:
        message_->SetText(
            l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_STATUS_STOPPED));
        break;
      case PageTranslator::State::kFailed:
        message_->SetText(translator->last_error());
        break;
    }
    // While it translates, this is how to stop it.
    stop_->SetVisible(IsActive(*page_));
    close_->SetVisible(!IsActive(*page_));
    PreferredSizeChanged();
  }

 private:
  // It closes this, so it waits until the button is done.
  void ShowOriginal() {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](base::WeakPtr<PageTranslator> page) {
                         if (page) {
                           RevertTranslation(page->web_contents());
                         }
                       },
                       page_));
  }

  const base::WeakPtr<PageTranslator> page_;
  raw_ptr<views::Label> message_ = nullptr;
  raw_ptr<views::View> stop_ = nullptr;
  raw_ptr<views::View> close_ = nullptr;
};

BEGIN_METADATA(StatusView)
END_METADATA

class StatusBubble : public views::BubbleDialogDelegate {
 public:
  explicit StatusBubble(views::View* page_area)
      : views::BubbleDialogDelegate(page_area,
                                    views::BubbleBorder::BOTTOM_CENTER,
                                    views::BubbleBorder::DIALOG_SHADOW,
                                    /*autosize=*/true) {
    SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    SetShowCloseButton(false);
    SetCanActivate(false);
    set_close_on_deactivate(false);
    set_corner_radius(kStatusRadius);
    set_margins(gfx::Insets::TLBR(6, 16, 6, 6));
    SetAccessibleTitle(
        l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_STATUS_WORKING));
  }

  // views::BubbleDialogDelegate:
  gfx::Rect GetAnchorRect() const override {
    const gfx::Rect page = views::BubbleDialogDelegate::GetAnchorRect();
    return gfx::Rect(page.x(), page.bottom() - kDistanceToEdge, page.width(),
                     0);
  }
};

// Shows the status while the page is the one of the AI and its tab is visible.
class TabStatus : public content::WebContentsObserver,
                  public content::WebContentsUserData<TabStatus> {
 public:
  ~TabStatus() override { Hide(); }

  // content::WebContentsObserver:
  void OnVisibilityChanged(content::Visibility visibility) override {
    Update();
  }

 private:
  friend class content::WebContentsUserData<TabStatus>;
  explicit TabStatus(content::WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<TabStatus>(*contents) {
    PageTranslator::CreateForWebContents(contents);
    changed_subscription_ =
        PageTranslator::FromWebContents(contents)->RegisterChanged(
            base::BindRepeating(&TabStatus::Update, base::Unretained(this)));
  }

  void Update() {
    PageTranslator* const page =
        PageTranslator::FromWebContents(web_contents());
    if (!page->provider() || IsActive(*page)) {
      dismissed_ = false;
    }
    if (!page->provider() || dismissed_ ||
        web_contents()->GetVisibility() == content::Visibility::HIDDEN) {
      Hide();
      return;
    }
    if (status_) {
      status_->Update();
      return;
    }
    BrowserView* const browser_view =
        BrowserView::GetBrowserViewForNativeWindow(
            web_contents()->GetTopLevelNativeWindow());
    if (!browser_view) {
      return;
    }
    bubble_ = std::make_unique<StatusBubble>(browser_view->contents_container());
    status_ = bubble_->SetContentsView(std::make_unique<StatusView>(
        page, base::BindRepeating(&TabStatus::Dismiss,
                                  weak_factory_.GetWeakPtr())));
    widget_ = views::BubbleDialogDelegate::CreateBubble(bubble_.get());
    widget_->ShowInactive();
  }

  // It closes the view of the button, so it waits until that is done.
  void Dismiss() {
    dismissed_ = true;
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(&TabStatus::Update, weak_factory_.GetWeakPtr()));
  }

  void Hide() {
    status_ = nullptr;
    widget_.reset();
    bubble_.reset();
  }

  std::unique_ptr<StatusBubble> bubble_;
  std::unique_ptr<views::Widget> widget_;
  raw_ptr<StatusView> status_ = nullptr;
  // If someone closed the status of a translation that had ended.
  bool dismissed_ = false;
  base::CallbackListSubscription changed_subscription_;
  base::WeakPtrFactory<TabStatus> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabStatus);

class AiRow : public views::BoxLayoutView {
  METADATA_HEADER(AiRow, views::BoxLayoutView)

 public:
  AiRow(content::WebContents* contents,
        AiTranslator& translator,
        base::RepeatingClosure translate)
      : contents_(contents->GetWeakPtr()),
        translator_(translator),
        translate_(std::move(translate)) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    SetInsideBorderInsets(gfx::Insets::TLBR(kSpacing, 0, 0, 0));
    auto* const buttons =
        AddChildView(std::make_unique<views::BoxLayoutView>());
    buttons->SetBetweenChildSpacing(kSpacing);
    use_ = buttons->AddChildView(std::make_unique<views::MdTextButton>(
        base::BindRepeating(&AiRow::Translate, base::Unretained(this)),
        std::u16string()));
    auto* const change =
        buttons->AddChildView(std::make_unique<views::MdTextButton>(
            base::BindRepeating(&AiRow::ToggleOptions, base::Unretained(this)),
            l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_CHANGE)));
    change->SetStyle(ui::ButtonStyle::kText);
    destination_ = AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_SECONDARY));
    destination_->SetMultiLine(true);
    destination_->SetHorizontalAlignment(gfx::ALIGN_TO_HEAD);
    Update();
  }

 private:
  void Translate() {
    if (!contents_ || !translator_->IsAvailable()) {
      return;
    }
    TabStatus::CreateForWebContents(contents_.get());
    // The bubble may ask for the translation more than once.
    PageTranslator* const page =
        PageTranslator::FromWebContents(contents_.get());
    page->SetNextProvider(&*translator_);
    translate_.Run();
    page->SetNextProvider(nullptr);
  }

  void ToggleOptions() {
    if (picker_) {
      picker_->SetVisible(!picker_->GetVisible());
    } else {
      picker_ = AddChildView(std::make_unique<TranslatorPicker>(
          *translator_,
          base::BindRepeating(&AiRow::Update, base::Unretained(this))));
    }
    PreferredSizeChanged();
  }

  void Update() {
    use_->SetText(l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_WITH,
                                             translator_->GetName()));
    destination_->SetText(GetDestination(translator_->GetChoice().program));
  }

  const base::WeakPtr<content::WebContents> contents_;
  const raw_ref<AiTranslator> translator_;
  const base::RepeatingClosure translate_;
  raw_ptr<views::MdTextButton> use_ = nullptr;
  raw_ptr<views::Label> destination_ = nullptr;
  raw_ptr<views::View> picker_ = nullptr;
};

BEGIN_METADATA(AiRow)
END_METADATA

}  // namespace

std::unique_ptr<views::View> CreateAiRow(content::WebContents* contents,
                                         base::RepeatingClosure translate) {
  AiTranslator* const translator =
      contents ? AiTranslatorFactory::GetForProfile(Profile::FromBrowserContext(
                     contents->GetBrowserContext()))
               : nullptr;
  if (!translator || !translator->IsAvailable()) {
    return nullptr;
  }
  return std::make_unique<AiRow>(contents, *translator, std::move(translate));
}

}  // namespace munkin
