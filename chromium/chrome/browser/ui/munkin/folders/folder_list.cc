// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folder_list.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/string_search.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/tab_ui_helper.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/grit/generated_resources.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/tab_group.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/base/ui_base_types.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/border.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/image_view.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"
#include "url/gurl.h"

namespace munkin {

namespace {

constexpr int kWidth = 300;
constexpr int kPadding = 6;
constexpr int kRadius = 12;
constexpr int kRowHeight = 32;
constexpr int kRowPadding = 8;
constexpr int kRowRadius = 8;
constexpr int kSpacing = 8;
constexpr int kIconSize = 16;
// The last one is cut in half, to tell that there are more.
constexpr int kMaxRowsHeight = kRowHeight * 17 / 2;
constexpr float kAsleepOpacity = 0.5f;

// How long the mouse can be out of it, to go around a corner.
constexpr base::TimeDelta kCloseDelay = base::Milliseconds(300);

class FolderListBubble : public views::BubbleDialogDelegate {
 public:
  FolderListBubble(views::View* anchor, const std::u16string& title)
      : views::BubbleDialogDelegate(anchor,
                                    views::BubbleBorder::LEFT_TOP,
                                    views::BubbleBorder::DIALOG_SHADOW,
                                    /*autosize=*/true) {
    SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    SetShowTitle(false);
    SetShowCloseButton(false);
    SetAccessibleTitle(title);
    SetBackgroundColor(kColorOmniboxResultsBackground);
    set_corner_radius(munkin::GetCornerRadius(kRadius));
    set_margins(gfx::Insets(kPadding));
    set_fixed_width(kWidth);
  }
};

}  // namespace

// A tab of the folder.
class FolderList::Row : public views::Button {
  METADATA_HEADER(Row, views::Button)

 public:
  Row(tabs::TabInterface* tab, PressedCallback callback)
      : views::Button(std::move(callback)), tab_(tab->GetHandle()) {
    auto* const layout = SetLayoutManager(std::make_unique<views::BoxLayout>(
        views::BoxLayout::Orientation::kHorizontal,
        gfx::Insets::VH(0, kRowPadding), kSpacing));
    layout->set_cross_axis_alignment(
        views::BoxLayout::CrossAxisAlignment::kCenter);
    layout->set_minimum_cross_axis_size(kRowHeight);

    const bool is_asleep =
        tab->GetContents()->WasDiscarded() && !Folders::IsTabViewed(tab);
    TabUIHelper* const helper = TabUIHelper::From(tab);
    title_ = helper->GetTitle();
    // The address helps to find it too.
    words_ = base::StrCat(
        {title_, u" ",
         base::UTF8ToUTF16(tab->GetContents()->GetVisibleURL().host())});

    auto* const icon =
        AddChildView(std::make_unique<views::ImageView>(helper->GetFavicon()));
    icon->SetImageSize(gfx::Size(kIconSize, kIconSize));
    if (is_asleep) {
      icon->SetPaintToLayer();
      icon->layer()->SetFillsBoundsOpaquely(false);
      icon->layer()->SetOpacity(kAsleepOpacity);
    }
    auto* const title = AddChildView(std::make_unique<views::Label>(title_));
    title->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    title->SetBackgroundColor(kColorOmniboxResultsBackground);
    title->SetEnabledColor(is_asleep ? kColorOmniboxResultsTextDimmed
                                     : kColorOmniboxText);
    layout->SetFlexForView(title, 1);

    const std::u16string state_text =
        l10n_util::GetStringUTF16(is_asleep ? IDS_MUNKIN_FOLDERS_TAB_ASLEEP
                                            : IDS_MUNKIN_FOLDERS_TAB_OPEN);
    auto* const state = AddChildView(std::make_unique<views::Label>(
        state_text, views::style::CONTEXT_LABEL, views::style::STYLE_BODY_5));
    state->SetBackgroundColor(kColorOmniboxResultsBackground);
    state->SetEnabledColor(kColorOmniboxResultsTextDimmed);

    GetViewAccessibility().SetName(base::StrCat({title_, u", ", state_text}));
    SetFocusBehavior(FocusBehavior::ALWAYS);
    // What has the focus looks chosen.
    SetInstallFocusRingOnFocus(false);
    UpdateLook();
  }

  tabs::TabHandle tab() const { return tab_; }

  bool Matches(const std::u16string& search) const {
    return search.empty() || base::i18n::StringSearchIgnoringCaseAndAccents(
                                 search, words_, nullptr, nullptr);
  }

  // views::Button:
  void StateChanged(ButtonState old_state) override { UpdateLook(); }
  void OnFocus() override {
    views::Button::OnFocus();
    ScrollViewToVisible();
    UpdateLook();
  }
  void OnBlur() override {
    views::Button::OnBlur();
    UpdateLook();
  }

 private:
  void UpdateLook() {
    const bool is_highlighted =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    SetBackground(HasFocus() || is_highlighted
                      ? views::CreateRoundedRectBackground(
                            HasFocus() ? kColorOmniboxResultsBackgroundSelected
                                       : kColorOmniboxResultsBackgroundHovered,
                            GetCornerRadius(kRowRadius))
                      : nullptr);
  }

  const tabs::TabHandle tab_;
  std::u16string title_;
  std::u16string words_;
};

BEGIN_METADATA(FolderList, Row)
END_METADATA

FolderList::FolderList(BrowserWindowInterface* browser,
                       const tab_groups::TabGroupId& group,
                       std::unique_ptr<ExpandOnHoverLock> tab_strip_lock)
    : browser_(*browser), tab_strip_lock_(std::move(tab_strip_lock)) {
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  SetBetweenChildSpacing(4);
  SetNotifyEnterExitOnChild(true);

  const TabGroup* const data =
      browser->GetTabStripModel()->group_model()->GetTabGroup(group);
  const std::u16string name = data->visual_data()->title();
  search_ = AddChildView(std::make_unique<views::Textfield>());
  search_->SetController(this);
  const std::u16string search_label =
      name.empty()
          ? l10n_util::GetStringUTF16(IDS_MUNKIN_FOLDERS_SEARCH_UNNAMED)
          : l10n_util::GetStringFUTF16(IDS_MUNKIN_FOLDERS_SEARCH, name);
  search_->SetPlaceholderText(search_label);
  search_->GetViewAccessibility().SetName(search_label);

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
  for (const tabs::TabHandle handle : Folders::GetTabsOf(browser, group)) {
    rows_.push_back(rows->AddChildView(std::make_unique<Row>(
        handle.Get(), base::BindRepeating(&FolderList::OpenTab,
                                          base::Unretained(this), handle))));
  }
  scroll->SetContents(std::move(rows));

  nothing_found_ = AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_MUNKIN_FOLDERS_NOTHING_FOUND)));
  nothing_found_->SetBackgroundColor(kColorOmniboxResultsBackground);
  nothing_found_->SetEnabledColor(kColorOmniboxResultsTextDimmed);
  nothing_found_->SetBorder(
      views::CreateEmptyBorder(gfx::Insets::VH(kSpacing, kRowPadding)));
  nothing_found_->SetVisible(false);

  AddAccelerator(ui::Accelerator(ui::VKEY_UP, ui::EF_NONE));
  AddAccelerator(ui::Accelerator(ui::VKEY_DOWN, ui::EF_NONE));
}

FolderList::~FolderList() = default;

// static
base::WeakPtr<FolderList> FolderList::Show(
    BrowserWindowInterface* browser,
    views::View* anchor,
    const tab_groups::TabGroupId& group) {
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(browser);
  TabStripRegionView* const tab_strip =
      browser_view ? browser_view->tab_strip_view() : nullptr;
  if (!tab_strip) {
    return nullptr;
  }
  auto list = std::make_unique<FolderList>(
      browser, group,
      tab_strip->GetExpandOnHoverLock(
          ExpandOnHoverLockType::kKeepCurrentState));
  const base::WeakPtr<FolderList> weak_list = list->weak_factory_.GetWeakPtr();
  auto bubble = std::make_unique<FolderListBubble>(
      anchor, std::u16string(list->search_->GetPlaceholderText()));
  bubble->SetInitiallyFocusedView(list->search_);
  bubble->SetContentsView(std::move(list));
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(bubble), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->ShowInactive();
  return weak_list;
}

void FolderList::Close() {
  close_timer_.Stop();
  if (GetWidget() && !GetWidget()->IsClosed()) {
    GetWidget()->CloseWithReason(views::Widget::ClosedReason::kUnspecified);
  }
}

void FolderList::CloseSoon() {
  close_timer_.Start(
      FROM_HERE, kCloseDelay,
      base::BindOnce(&FolderList::CloseIfUnused, base::Unretained(this)));
}

void FolderList::KeepOpen() {
  close_timer_.Stop();
}

void FolderList::OnMouseEntered(const ui::MouseEvent& event) {
  KeepOpen();
}

void FolderList::OnMouseExited(const ui::MouseEvent& event) {
  CloseSoon();
}

void FolderList::ContentsChanged(views::Textfield* sender,
                                 const std::u16string& new_contents) {
  const std::u16string search(
      base::TrimWhitespace(new_contents, base::TRIM_ALL));
  bool has_any = false;
  for (Row* row : rows_) {
    row->SetVisible(row->Matches(search));
    has_any |= row->GetVisible();
  }
  nothing_found_->SetVisible(!has_any);
  PreferredSizeChanged();
}

bool FolderList::HandleKeyEvent(views::Textfield* sender,
                                const ui::KeyEvent& key_event) {
  if (key_event.type() == ui::EventType::kKeyPressed &&
      key_event.key_code() == ui::VKEY_RETURN) {
    for (Row* row : rows_) {
      if (row->GetVisible()) {
        OpenTab(row->tab());
        break;
      }
    }
    return true;
  }
  return false;
}

void FolderList::CloseIfUnused() {
  // While it's active, clicking outside closes it.
  if (GetWidget() && !GetWidget()->IsActive()) {
    Close();
  }
}

void FolderList::OpenTab(tabs::TabHandle handle) {
  TabStripModel* const model = browser_->GetTabStripModel();
  const int index =
      handle.Get() ? model->GetIndexOfTab(handle.Get()) : TabStripModel::kNoTab;
  if (index != TabStripModel::kNoTab) {
    model->ActivateTabAt(index,
                         TabStripUserGestureDetails(
                             TabStripUserGestureDetails::GestureType::kOther));
    browser_->GetWindow()->Activate();
    // Tabs only wake up by themselves in the active window, and this one may
    // not be it yet.
    content::WebContents* const contents = handle.Get()->GetContents();
    if (contents->WasDiscarded() && !contents->IsLoading()) {
      contents->GetController().SetNeedsReload();
      contents->GetController().LoadIfNecessary();
    }
  }
  Close();
}

void FolderList::MoveFocus(bool forward) {
  std::vector<views::View*> stops = {search_};
  for (Row* row : rows_) {
    if (row->GetVisible()) {
      stops.push_back(row);
    }
  }
  const auto focused = std::ranges::find_if(
      stops, [](const views::View* view) { return view->HasFocus(); });
  const size_t index = focused == stops.end() ? 0 : focused - stops.begin();
  stops[(index + (forward ? 1 : stops.size() - 1)) % stops.size()]
      ->RequestFocus();
}

bool FolderList::AcceleratorPressed(const ui::Accelerator& accelerator) {
  MoveFocus(accelerator.key_code() == ui::VKEY_DOWN);
  return true;
}

BEGIN_METADATA(FolderList)
END_METADATA

}  // namespace munkin
