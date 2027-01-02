// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/ai_column.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/task_manager/web_contents_tags.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/ai/ai_page.h"
#include "chrome/browser/ui/munkin/ai/ai_prefs.h"
#include "chrome/browser/ui/munkin/ai/browser_actions.h"
#include "chrome/browser/ui/munkin/ai/conversation.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/prefs/prefs_tab_helper.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/themed_background.h"
#include "chrome/browser/ui/webui/webui_embedding_context.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/context_menu_params.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/controls/native/native_view_host.h"
#include "ui/views/controls/resize_area.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/view_utils.h"

namespace munkin {

namespace {

constexpr int kMinWidth = 260;
constexpr int kMaxWidth = 720;
constexpr int kResizeAreaWidth = 5;
constexpr int kKeyboardResizeStep = 10;
constexpr int kRadius = 12;

int GetPadding() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
}

class PageView : public views::WebView {
  METADATA_HEADER(PageView, views::WebView)

 public:
  explicit PageView(content::BrowserContext* context)
      : views::WebView(context) {
    // So that the shortcuts of the window work while it has the focus.
    SetAcceleratorHandling(views::WebContentsAcceleratorHandling::kEnabled);
  }

  // views::WebView:
  bool HandleContextMenu(content::RenderFrameHost& render_frame_host,
                         const content::ContextMenuParams& params) override {
    // Only the menus to copy and to paste. The rest is for a page in a tab.
    return !params.is_editable && params.selection_text.empty();
  }
};

BEGIN_METADATA(PageView)
END_METADATA

}  // namespace

DEFINE_USER_DATA(AiColumn);

AiColumn::AiColumn(BrowserView* browser_view,
                   BrowserWindowInterface* browser,
                   AiService* service)
    : browser_(*browser),
      service_(*service),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  GetViewAccessibility().SetRole(ax::mojom::Role::kComplementary);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_AI_TITLE));
  SetBackground(std::make_unique<ThemedBackground>(browser_view));

  web_view_ = AddChildView(std::make_unique<PageView>(browser->GetProfile()));

  resize_area_ = AddChildView(std::make_unique<views::ResizeArea>(this));
  resize_area_->SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  resize_area_->GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
  resize_area_->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_AI_RESIZE));

  pref_registrar_.Init(browser->GetProfile()->GetPrefs());
  pref_registrar_.Add(
      kAiColumnWidthPref,
      base::BindRepeating(&AiColumn::OnWidthChanged, base::Unretained(this)));
  OnWidthChanged();
  service_observation_.Observe(service);
}

AiColumn::~AiColumn() = default;

// static
void AiColumn::AddTo(BrowserView* browser_view,
                     BrowserWindowInterface* browser) {
  AiService* const service =
      AiServiceFactory::GetForProfile(browser->GetProfile());
  if (service &&
      browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
    // The layout of the window shows it.
    browser_view
        ->AddChildView(
            std::make_unique<AiColumn>(browser_view, browser, service))
        ->SetVisible(false);
  }
}

// static
AiColumn* AiColumn::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

// static
AiColumn* AiColumn::FindIn(const views::View* browser_view) {
  for (views::View* child : browser_view->children()) {
    if (auto* const column = views::AsViewClass<AiColumn>(child)) {
      return column;
    }
  }
  return nullptr;
}

void AiColumn::SetOpen(bool open) {
  open = open && service_->IsAvailable();
  if (open && is_open_) {
    web_view_->RequestFocus();
  }
  if (open == is_open_) {
    return;
  }
  is_open_ = open;
  if (open && !web_view_->web_contents()) {
    content::WebContents* const contents = web_view_->GetWebContents();
    contents->SetPageBaseBackgroundColor(SK_ColorTRANSPARENT);
    contents->SetIgnoreZoomGestures(true);
    PrefsTabHelper::CreateForWebContents(contents);
    task_manager::WebContentsTags::CreateForToolContents(contents,
                                                         IDS_MUNKIN_AI_TITLE);
    webui::SetBrowserWindowInterface(contents, &browser_.get());
    web_view_->LoadInitialURL(GURL(kAiPageUrl));
  }
  if (!open && web_view_->HasFocus()) {
    if (tabs::TabInterface* const tab = browser_->GetActiveTabInterface()) {
      tab->GetContents()->Focus();
    }
  }
  if (parent()) {
    parent()->DeprecatedLayoutImmediately();
  }
  if (open) {
    web_view_->RequestFocus();
  }
  open_changed_callbacks_.Notify();
}

base::CallbackListSubscription AiColumn::RegisterOpenChanged(
    base::RepeatingClosure callback) {
  return open_changed_callbacks_.Add(std::move(callback));
}

std::u16string AiColumn::GetAskLabel() const {
  return l10n_util::GetStringFUTF16(
      GetPageToShare() ? IDS_MUNKIN_AI_ASK_ABOUT_PAGE : IDS_MUNKIN_AI_ASK,
      base::ASCIIToUTF16(
          GetProgramName(GetConversation().GetChoice().program)));
}

void AiColumn::Ask(const std::string& question) {
  SetOpen(true);
  Conversation::Attachments attachments;
  if (const tabs::TabInterface* const page = GetPageToShare()) {
    attachments.pages.push_back(page->GetHandle());
  }
  Conversation& conversation = GetConversation();
  // It can only answer one at a time.
  conversation.Stop();
  conversation.Ask(&browser_.get(), question, attachments);
}

std::optional<AgentProgram> AiColumn::GetPictureProgram() const {
  const AgentProgram current = GetConversation().GetChoice().program;
  if (CanSeePictures(current)) {
    return current;
  }
  const std::vector<AgentProgram> programs = service_->GetPrograms();
  const auto other = std::ranges::find_if(programs, &CanSeePictures);
  return other == programs.end() ? std::nullopt : std::make_optional(*other);
}

void AiColumn::AskAboutPicture(const std::string& question,
                               std::vector<uint8_t> picture,
                               std::vector<uint8_t> thumbnail) {
  const std::optional<AgentProgram> program = GetPictureProgram();
  if (!program) {
    return;
  }
  SetOpen(true);
  Conversation& conversation = GetConversation();
  // It can only answer one at a time.
  conversation.Stop();
  if (conversation.GetChoice().program != *program) {
    conversation.SetChoice(AgentChoice{.program = *program});
  }
  Conversation::Attachments attachments;
  attachments.picture = std::move(picture);
  attachments.thumbnail = std::move(thumbnail);
  conversation.Ask(&browser_.get(), question, attachments);
}

bool AiColumn::CanOpen() const {
  return service_->IsAvailable();
}

void AiColumn::OfferTab(tabs::TabHandle tab) {
  offered_tab_ = tab;
  SetOpen(true);
  tab_offered_callbacks_.Notify();
}

tabs::TabHandle AiColumn::TakeOfferedTab() {
  return std::exchange(offered_tab_, tabs::TabHandle::Null());
}

base::CallbackListSubscription AiColumn::RegisterTabOffered(
    base::RepeatingClosure callback) {
  return tab_offered_callbacks_.Add(std::move(callback));
}

bool AiColumn::IsRightAligned() const {
  const auto* const tab_strip =
      tabs::VerticalTabStripStateController::From(&browser_.get());
  return !tab_strip || !tab_strip->ShouldDisplayVerticalTabs() ||
         !tab_strip->IsTabStripRightAligned();
}

int AiColumn::GetWidthThatFits(int available_width) const {
  const int width = std::min(width_, available_width);
  return !is_open_ || width < kMinWidth ? 0 : width;
}

void AiColumn::Layout(PassKey) {
  const int padding = GetPadding();
  gfx::Rect page = GetLocalBounds();
  page.Inset(gfx::Insets::TLBR(0, padding, padding, padding));
  web_view_->SetBoundsRect(page);
  const int radius = GetCornerRadius(kRadius);
  web_view_->SetBackground(views::CreateRoundedRectBackground(
      kColorOmniboxResultsBackground, radius));
  // The same outline that the page has.
  web_view_->SetBorder(views::CreateRoundedRectBorder(
      1, radius, kColorToolbarContentAreaSeparator));
  web_view_->holder()->SetNativeViewCornerRadii(
      gfx::RoundedCornersF(std::max(radius - 1, 0)));
  resize_area_->SetBounds(IsRightAligned() ? 0 : width() - kResizeAreaWidth, 0,
                          kResizeAreaWidth, height());
}

bool AiColumn::OnKeyPressed(const ui::KeyEvent& event) {
  if (!resize_area_->HasFocus() || (event.key_code() != ui::VKEY_LEFT &&
                                    event.key_code() != ui::VKEY_RIGHT)) {
    return false;
  }
  const bool forward =
      (event.key_code() == ui::VKEY_RIGHT) != base::i18n::IsRTL();
  OnResize(forward ? kKeyboardResizeStep : -kKeyboardResizeStep,
           /*done_resizing=*/true);
  return true;
}

void AiColumn::OnResize(int resize_amount, bool done_resizing) {
  if (!width_before_resizing_) {
    width_before_resizing_ = width_;
  }
  const int new_width =
      std::clamp(*width_before_resizing_ +
                     (IsRightAligned() ? -resize_amount : resize_amount),
                 kMinWidth, kMaxWidth);
  if (width_ != new_width) {
    width_ = new_width;
    PreferredSizeChanged();
  }
  if (done_resizing) {
    width_before_resizing_.reset();
    pref_registrar_.prefs()->SetInteger(kAiColumnWidthPref, width_);
  }
}

void AiColumn::OnAvailabilityChanged() {
  if (!service_->IsAvailable()) {
    SetOpen(false);
  }
}

void AiColumn::OnWidthChanged() {
  if (!width_before_resizing_) {
    width_ = std::clamp(pref_registrar_.prefs()->GetInteger(kAiColumnWidthPref),
                        kMinWidth, kMaxWidth);
    PreferredSizeChanged();
  }
}

Conversation& AiColumn::GetConversation() const {
  SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(browser_->GetProfile());
  const WindowSpaces* const window =
      spaces ? spaces->GetOrCreate(&browser_.get()) : nullptr;
  return service_->GetConversation(window ? window->active_space()
                                          : std::string());
}

tabs::TabInterface* AiColumn::GetPageToShare() const {
  tabs::TabInterface* const tab = browser_->GetActiveTabInterface();
  return tab && CanShareTab(tab) ? tab : nullptr;
}

BEGIN_METADATA(AiColumn)
END_METADATA

}  // namespace munkin
