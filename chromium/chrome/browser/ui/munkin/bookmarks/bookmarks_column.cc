// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmarks_column.h"

#include <algorithm>
#include <limits>
#include <tuple>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/strings/escape.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service.h"
#include "chrome/browser/bookmarks/bookmark_merged_surface_service_factory.h"
#include "chrome/browser/bookmarks/bookmark_node_types.h"
#include "chrome/browser/bookmarks/bookmark_parent_folder.h"
#include "chrome/browser/favicon/favicon_utils.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/bookmarks/bookmark_bar_controller.h"
#include "chrome/browser/ui/bookmarks/bookmark_drag_drop.h"
#include "chrome/browser/ui/bookmarks/bookmark_ui_operations_helper.h"
#include "chrome/browser/ui/bookmarks/bookmark_utils.h"
#include "chrome/browser/ui/bookmarks/controllers/bookmark_bar_node_id_conversions.h"
#include "chrome/browser/ui/bookmarks/controllers/desktop_bookmark_bar_injector.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/bookmarks/bookmark_prefs.h"
#include "chrome/browser/ui/munkin/bookmarks/bookmarks_auto_hide.h"
#include "chrome/browser/ui/munkin/section_header/section_header.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_bar_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/themed_background.h"
#include "chrome/browser/ui/views/helium/frame_corner_radius.h"
#include "chrome/browser/ui/views/helium/zen_mode_controller.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "chrome/grit/generated_resources.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/bookmarks/common/bookmark_pref_names.h"
#include "components/browser_apis/ui_controllers/bookmark_bar/bookmark_bar_ui_controller.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/dragdrop/drag_drop_types.h"
#include "ui/base/dragdrop/drop_target_event.h"
#include "ui/base/dragdrop/mojom/drag_drop_types.mojom.h"
#include "ui/base/dragdrop/os_exchange_data.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/menu_source_utils.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/layer_tree_owner.h"
#include "ui/decoration/decoration.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/background.h"
#include "ui/views/button_drag_utils.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/resize_area.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/style/platform_style.h"
#include "ui/views/view_decoration.h"
#include "ui/views/view_utils.h"

namespace munkin {

namespace {

constexpr int kMinWidth = 140;
constexpr int kMaxWidth = 480;
constexpr int kResizeAreaWidth = 5;
constexpr int kKeyboardResizeStep = 10;
constexpr int kRowGap = 1;
constexpr int kIconSize = 16;
constexpr int kIconPadding = 7;
constexpr int kIndent = 14;
constexpr int kDropLineHeight = 2;
// As the top bar, when it floats.
constexpr int kElevation = 8;
constexpr base::TimeDelta kFadeDuration = base::Milliseconds(120);
// What the tabs have around when they float.
constexpr int kDetachedPadding = 8;

int GetRowHeight() {
  return GetLayoutConstant(LayoutConstant::kBookmarkBarButtonHeight);
}

int GetPadding() {
  return GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
}

int GetRowPadding() {
  return GetLayoutConstant(LayoutConstant::kTabHorizontalPadding);
}

std::string GetFolderId(const bookmarks::BookmarkNode& folder) {
  return folder.uuid().AsLowercaseString();
}

// Its rows have the same height, so there's no need for a layout manager.
class RowList : public views::View {
  METADATA_HEADER(RowList, views::View)

 public:
  static int GetTop(size_t index) {
    return static_cast<int>(index) * (GetRowHeight() + kRowGap);
  }

  void SetRowCount(size_t count) {
    row_count_ = count;
    PreferredSizeChanged();
    InvalidateLayout();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(available_size.width().value_or(0), GetTop(row_count_));
  }
  void Layout(PassKey) override {
    size_t index = 0;
    for (views::View* child : children()) {
      if (views::IsViewClass<TabStripFlatEdgeButton>(child)) {
        child->SetBounds(0, GetTop(index++), width(), GetRowHeight());
      }
    }
  }

 private:
  size_t row_count_ = 0;
};

BEGIN_METADATA(RowList)
END_METADATA

}  // namespace

// A bookmark or a folder. It keeps the id, because the bookmark may be gone
// before the column finds out.
class BookmarkRow : public TabStripFlatEdgeButton {
  METADATA_HEADER(BookmarkRow, TabStripFlatEdgeButton)

 public:
  BookmarkRow() {
    SetCornerRadius(
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    SetForegroundColorId(kColorNewTabButtonCRForegroundFrameActive);
    SetHorizontalAlignment(gfx::ALIGN_LEFT);
    SetIconSize(kIconSize);
    SetImageLabelSpacing(kIconPadding);
    SetShouldShowLabel(true);
    SetPaintTransparent(true);
    SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                             ui::EF_MIDDLE_MOUSE_BUTTON);
    GetViewAccessibility().SetRole(ax::mojom::Role::kTreeItem);
  }

  void Update(const bookmarks::BookmarkNode& node, int depth, bool is_open) {
    id_ = node.id();
    depth_ = depth;
    is_folder_ = node.is_folder();
    is_open_ = is_open;

    std::u16string name(node.GetTitle());
    if (name.empty()) {
      name = is_folder_
                 ? l10n_util::GetStringUTF16(IDS_UNNAMED_BOOKMARK_FOLDER)
                 : url_formatter::FormatUrl(
                       node.url(),
                       url_formatter::kFormatUrlOmitDefaults |
                           url_formatter::kFormatUrlOmitHTTPS |
                           url_formatter::kFormatUrlOmitTrivialSubdomains,
                       base::UnescapeRule::NORMAL, nullptr, nullptr, nullptr);
    }
    const int padding = GetRowPadding();
    const auto insets =
        gfx::Insets::TLBR(0, padding + depth * kIndent, 0, padding / 2);
    SetLabelInsets(insets, insets);
    SetLabelText(name);
    SetTooltipText(is_folder_ ? name
                              : BookmarkBarView::CreateToolTipForURLAndTitle(
                                    kMaxTooltipWidth, label()->font_list(),
                                    node.url(), node.GetTitle()));

    GetViewAccessibility().SetName(name);
    GetViewAccessibility().SetHierarchicalLevel(depth + 1);
    if (is_folder_ && is_open) {
      GetViewAccessibility().SetIsExpanded();
    } else if (is_folder_) {
      GetViewAccessibility().SetIsCollapsed();
    } else {
      GetViewAccessibility().RemoveExpandCollapseState();
    }
  }

  void SetHighlighted(bool highlighted) {
    views::InkDrop::Get(this)->GetInkDrop()->SetHovered(highlighted);
  }

  int64_t id() const { return id_; }
  int depth() const { return depth_; }
  bool is_folder() const { return is_folder_; }
  bool is_open() const { return is_open_; }

 private:
  static constexpr int kMaxTooltipWidth = 400;

  int64_t id_ = 0;
  int depth_ = 0;
  bool is_folder_ = false;
  bool is_open_ = false;
};

BEGIN_METADATA(BookmarkRow)
END_METADATA

struct BookmarksColumn::DropLocation {
  BookmarkParentFolder parent;
  size_t index = 0;
  // The row that it goes before, or the folder that it goes in.
  size_t row = 0;
  bool is_in_folder = false;
  ui::mojom::DragOperation operation = ui::mojom::DragOperation::kNone;
};

BookmarksColumn::BookmarksColumn(BrowserView* browser_view,
                                 BrowserWindowInterface* browser)
    : views::AnimationDelegateViews(this),
      browser_view_(*browser_view),
      browser_(*browser),
      service_(BookmarkMergedSurfaceServiceFactory::GetForProfile(
          browser->GetProfile())),
      bookmarks_(browser),
      auto_hide_(
          std::make_unique<BookmarksAutoHide>(browser_view, this, &bookmarks_)),
      controller_(
          DesktopBookmarkBarInjector::CreateBookmarkBarUIController(browser)) {
  GetViewAccessibility().SetRole(ax::mojom::Role::kTree);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_BOOKMARKS_TITLE));
  set_context_menu_controller(this);
  SetBackground(std::make_unique<ThemedBackground>(browser_view));

  header_ = AddChildView(std::make_unique<SectionHeader>(
      l10n_util::GetStringUTF16(IDS_MUNKIN_BOOKMARKS_OPTIONS),
      base::BindRepeating(
          [](BookmarksColumn* column, const gfx::Rect& anchor,
             const ui::Event& event) {
            column->ShowContextMenuForViewImpl(
                column, anchor.bottom_left(),
                ui::GetMenuSourceTypeForEvent(event));
          },
          base::Unretained(this))));
  header_->SetTitle(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOKMARKS_TITLE));

  scroll_view_ = AddChildView(std::make_unique<views::ScrollView>(
      views::ScrollView::ScrollWithLayers::kEnabled));
  scroll_view_->SetBackgroundColor(std::nullopt);
  scroll_view_->SetDrawOverflowIndicator(false);
  // The list is as tall as its rows, whatever the height of the column.
  scroll_view_->ClipHeightTo(0, std::numeric_limits<int>::max());
  scroll_view_->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  // Over the rows, and only while it's in use.
  scroll_view_->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
      views::ScrollBar::Orientation::kVertical));
  list_ = scroll_view_->SetContents(std::make_unique<RowList>());
  drop_line_ = list_->AddChildView(std::make_unique<views::View>());
  drop_line_->SetBackground(
      views::CreateSolidBackground(kColorBookmarkBarForeground));
  drop_line_->SetVisible(false);

  empty_label_ = AddChildView(std::make_unique<views::Label>(
      l10n_util::GetStringUTF16(IDS_MUNKIN_BOOKMARKS_EMPTY)));
  empty_label_->SetMultiLine(true);
  empty_label_->SetHorizontalAlignment(gfx::ALIGN_LEFT);
  empty_label_->SetEnabledColor(kColorNewTabButtonCRForegroundFrameActive);
  empty_label_->SetAutoColorReadabilityEnabled(false);
  empty_label_->SetSubpixelRenderingEnabled(false);
  empty_label_->SetVisible(false);

  resize_area_ = AddChildView(std::make_unique<views::ResizeArea>(this));
  resize_area_->SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
  resize_area_->GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
  resize_area_->GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_BOOKMARKS_RESIZE));

  PrefService* const prefs = browser->GetProfile()->GetPrefs();
  width_ = std::clamp(prefs->GetInteger(kBookmarksColumnWidthPref), kMinWidth,
                      kMaxWidth);
  pref_registrar_.Init(prefs);
  for (const char* pref :
       {kBookmarksColumnWidthPref, kOpenBookmarkFoldersPref}) {
    pref_registrar_.Add(pref,
                        base::BindRepeating(&BookmarksColumn::OnPrefsChanged,
                                            base::Unretained(this)));
  }
  bookmarks_subscription_ = bookmarks_.RegisterChanged(base::BindRepeating(
      &BookmarksColumn::OnStateChanged, base::Unretained(this)));
  model_observation_.Observe(service_->bookmark_model());
  fade_.SetSlideDuration(gfx::Animation::RichAnimationDuration(kFadeDuration));
  UpdateFloating();
  Update();
}

BookmarksColumn::~BookmarksColumn() = default;

// static
void BookmarksColumn::AddTo(BrowserView* browser_view,
                            BrowserWindowInterface* browser) {
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL &&
      !browser->GetProfile()->IsGuestSession() &&
      BookmarkMergedSurfaceServiceFactory::GetForProfile(
          browser->GetProfile())) {
    // The layout of the window shows it.
    browser_view
        ->AddChildView(std::make_unique<BookmarksColumn>(browser_view, browser))
        ->SetVisible(false);
  }
}

// static
BookmarksColumn* BookmarksColumn::FindIn(const views::View* browser_view) {
  for (views::View* child : browser_view->children()) {
    if (auto* const column = views::AsViewClass<BookmarksColumn>(child)) {
      return column;
    }
  }
  return nullptr;
}

bool BookmarksColumn::IsFloating() const {
  return bookmarks_.IsInColumn() && bookmarks_.IsAutoHide();
}

bool BookmarksColumn::IsShown() const {
  return bookmarks_.IsInColumn() &&
         (bookmarks_.IsOpen() || fade_.is_animating());
}

bool BookmarksColumn::IsDetached() const {
  return IsFloating() &&
         browser_view_->zen_mode().IsSidebarFloatingOnSide(IsRightAligned());
}

int BookmarksColumn::GetWidthThatFits(int available_width) const {
  const int width = std::min(width_, available_width);
  return !IsShown() || width < kMinWidth ? 0 : width;
}

gfx::Rect BookmarksColumn::GetFloatingBounds(const gfx::Rect& page,
                                             const gfx::Rect& tabs) const {
  const int padding = IsDetached() ? kDetachedPadding : 0;
  gfx::Rect bounds = page;
  bounds.Inset(padding);
  // The tabs that float aren't in a place of their own.
  const int left = std::max(bounds.x(), tabs.right() + padding);
  const int right = std::min(bounds.right(), tabs.x() - padding);
  const int width = GetWidthThatFits(IsRightAligned() ? right - bounds.x()
                                                      : bounds.right() - left);
  if (width == 0 || bounds.IsEmpty()) {
    return gfx::Rect();
  }
  bounds.set_x(IsRightAligned() ? right - width : left);
  bounds.set_width(width);
  return bounds;
}

void BookmarksColumn::Layout(PassKey) {
  if (shadow_) {
    // As the tabs that float next to it.
    const bool is_detached = IsDetached();
    const gfx::RoundedCornersF corners(is_detached ? GetGenericFrameRadius()
                                                   : 0);
    shadow_->SetRoundedCorners(corners);
    layer()->SetRoundedCornerRadius(corners);
    layer()->SetIsFastRoundedCorner(true);
    if (is_detached) {
      shadow_->SetHighlightBorder(
          SK_ColorTRANSPARENT,
          GetColorProvider()->GetColor(kColorToolbarContentAreaSeparator));
    } else {
      shadow_->ClearHighlightBorder();
    }
  }
  const int padding = GetPadding();
  const int row_width = std::max(0, width() - 2 * padding);
  const int header_height = header_->GetPreferredSize().height();
  header_->SetBounds(padding, 0, row_width, header_height);
  scroll_view_->SetBounds(padding, header_height, row_width,
                          std::max(0, height() - header_height - padding));
  const int text_x = padding + GetRowPadding();
  const int text_width = std::max(0, width() - 2 * text_x);
  empty_label_->SetBounds(text_x, header_height + padding, text_width,
                          empty_label_->GetHeightForWidth(text_width));
  resize_area_->SetBounds(IsRightAligned() ? 0 : width() - kResizeAreaWidth, 0,
                          kResizeAreaWidth, height());
}

void BookmarksColumn::OnThemeChanged() {
  views::View::OnThemeChanged();
  InvalidateLayout();
}

bool BookmarksColumn::OnKeyPressed(const ui::KeyEvent& event) {
  if (event.key_code() == ui::VKEY_ESCAPE && IsFloating()) {
    bookmarks_.SetOpen(false);
    return true;
  }
  if (resize_area_->HasFocus() && (event.key_code() == ui::VKEY_LEFT ||
                                   event.key_code() == ui::VKEY_RIGHT)) {
    const bool forward =
        (event.key_code() == ui::VKEY_RIGHT) != base::i18n::IsRTL();
    OnResize(forward ? kKeyboardResizeStep : -kKeyboardResizeStep,
             /*done_resizing=*/true);
    return true;
  }
  const auto row = std::ranges::find_if(
      rows_, [](const auto& row) { return row->HasFocus(); });
  return row != rows_.end() && OnKeyPressedOnRow(row - rows_.begin(), event);
}

bool BookmarksColumn::OnKeyPressedOnRow(size_t index,
                                        const ui::KeyEvent& event) {
  const BookmarkRow* const row = rows_[index];
  ui::KeyboardCode key = event.key_code();
  if (base::i18n::IsRTL() && (key == ui::VKEY_LEFT || key == ui::VKEY_RIGHT)) {
    key = key == ui::VKEY_LEFT ? ui::VKEY_RIGHT : ui::VKEY_LEFT;
  }
  switch (key) {
    case ui::VKEY_UP:
      if (index > 0) {
        FocusRow(index - 1);
      }
      return true;
    case ui::VKEY_DOWN:
      FocusRow(index + 1);
      return true;
    case ui::VKEY_HOME:
      FocusRow(0);
      return true;
    case ui::VKEY_END:
      FocusRow(rows_.size() - 1);
      return true;
    case ui::VKEY_RIGHT:
      if (row->is_folder() && !row->is_open()) {
        SetOpen(GetNode(row), true);
      } else if (row->is_folder()) {
        FocusRow(index + 1);
      }
      return true;
    case ui::VKEY_LEFT:
      if (row->is_folder() && row->is_open()) {
        SetOpen(GetNode(row), false);
        return true;
      }
      // Goes to the folder that has it.
      while (index > 0 && rows_[index]->depth() >= row->depth()) {
        --index;
      }
      if (rows_[index]->depth() < row->depth()) {
        FocusRow(index);
      }
      return true;
    default:
      return false;
  }
}

void BookmarksColumn::FocusRow(size_t index) {
  if (index < rows_.size()) {
    SetFocusableRow(index);
    rows_[index]->RequestFocus();
    rows_[index]->ScrollViewToVisible();
  }
}

void BookmarksColumn::SetFocusableRow(size_t index) {
  for (size_t i = 0; i < rows_.size(); ++i) {
    rows_[i]->SetFocusBehavior(i == index
                                   ? views::PlatformStyle::kDefaultFocusBehavior
                                   : FocusBehavior::ACCESSIBLE_ONLY);
  }
}

bool BookmarksColumn::GetDropFormats(
    int* formats,
    std::set<ui::ClipboardFormatType>* format_types) {
  *formats = ui::OSExchangeData::URL;
  format_types->insert(ui::ClipboardFormatType::BookmarkEntriesType());
  return true;
}

bool BookmarksColumn::AreDropTypesRequired() {
  return true;
}

bool BookmarksColumn::CanDrop(const ui::OSExchangeData& data) {
  return service_->loaded() &&
         pref_registrar_.prefs()->GetBoolean(
             bookmarks::prefs::kEditBookmarksEnabled) &&
         drop_data_.Read(data) && drop_data_.size() == 1;
}

int BookmarksColumn::OnDragUpdated(const ui::DropTargetEvent& event) {
  const std::optional<DropLocation> location = GetDropLocation(event);
  ShowDropLocation(location);
  return static_cast<int>(location ? location->operation
                                   : ui::mojom::DragOperation::kNone);
}

void BookmarksColumn::OnDragExited() {
  ShowDropLocation(std::nullopt);
}

views::View::DropCallback BookmarksColumn::GetDropCallback(
    const ui::DropTargetEvent& event) {
  const std::optional<DropLocation> location = GetDropLocation(event);
  ShowDropLocation(std::nullopt);
  if (!location) {
    return base::NullCallback();
  }
  return base::BindOnce(&BookmarksColumn::Drop, drop_factory_.GetWeakPtr(),
                        drop_data_, location->parent, location->index,
                        location->operation == ui::mojom::DragOperation::kCopy);
}

std::optional<BookmarksColumn::DropLocation> BookmarksColumn::GetDropLocation(
    const ui::DropTargetEvent& event) {
  gfx::Point point = event.location();
  views::View::ConvertPointToTarget(this, list_, &point);

  const BookmarkParentFolder bar = BookmarkParentFolder::BookmarkBarFolder();
  DropLocation location{.parent = bar,
                        .index = service_->GetChildrenCount(bar),
                        .row = GetRowCountOfBar()};
  const int row_height = GetRowHeight() + kRowGap;
  if (point.y() < 0 && !rows_.empty()) {
    point.set_y(0);
  }
  const size_t row_index = std::max(0, point.y()) / row_height;
  if (row_index < rows_.size()) {
    const BookmarkRow* const row = rows_[row_index];
    const bookmarks::BookmarkNode* const node = GetNode(row);
    if (!node) {
      return std::nullopt;
    }
    const int y = point.y() % row_height;
    const bool is_last_part = y >= row_height * 3 / 4;
    if (node->is_permanent_node() || (row->is_folder() && y >= row_height / 4 &&
                                      (!is_last_part || row->is_open()))) {
      location = {.parent = BookmarkParentFolder::FromFolderNode(node),
                  .index = service_->GetChildrenCount(
                      BookmarkParentFolder::FromFolderNode(node)),
                  .row = row_index,
                  .is_in_folder = true};
    } else {
      const bool is_after =
          row->is_folder() ? is_last_part : y >= row_height / 2;
      location = {
          .parent = BookmarkParentFolder::FromFolderNode(node->parent()),
          .index = service_->GetIndexOf(node) + is_after,
          .row = row_index + is_after};
    }
  }
  location.operation = chrome::GetBookmarkDropOperation(
      browser_->GetProfile(), event, drop_data_, location.parent,
      location.index);
  if (location.operation == ui::mojom::DragOperation::kNone) {
    return std::nullopt;
  }
  return location;
}

size_t BookmarksColumn::GetRowCountOfBar() const {
  // The other bookmarks go at the end, and they aren't in the bar.
  const int64_t other_id = service_->bookmark_model()->other_node()->id();
  return std::ranges::find(rows_, other_id,
                           [](const auto& row) { return row->id(); }) -
         rows_.begin();
}

void BookmarksColumn::ShowDropLocation(
    const std::optional<DropLocation>& location) {
  BookmarkRow* const folder =
      location && location->is_in_folder ? rows_[location->row] : nullptr;
  if (drop_row_ != folder) {
    if (drop_row_) {
      drop_row_->SetHighlighted(false);
    }
    drop_row_ = folder;
    if (folder) {
      folder->SetHighlighted(true);
    }
  }
  drop_line_->SetVisible(location && !location->is_in_folder);
  if (drop_line_->GetVisible()) {
    const size_t row = std::min(location->row, rows_.size());
    const int y = RowList::GetTop(row) - (kDropLineHeight + kRowGap) / 2;
    drop_line_->SetBounds(0, std::max(0, y), list_->width(), kDropLineHeight);
  }
}

void BookmarksColumn::Drop(
    const bookmarks::BookmarkNodeData& data,
    const BookmarkParentFolder& parent,
    size_t index,
    bool copy,
    const ui::DropTargetEvent& event,
    ui::mojom::DragOperation& output_drag_op,
    std::unique_ptr<ui::LayerTreeOwner> drag_image_layer_owner) {
  output_drag_op =
      BookmarkUIOperationsHelperMergedSurfaces(service_, &parent)
          .DropBookmarks(browser_->GetProfile(), data, index, copy,
                         chrome::BookmarkReorderDropTarget::kBookmarkBarView,
                         &browser_.get());
}

void BookmarksColumn::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  if (!service_->loaded()) {
    return;
  }
  bookmarks::BookmarkNodeId target =
      bookmarks::PermanentFolderType::kBookmarkBarNode;
  if (const auto* const row = views::AsViewClass<BookmarkRow>(source)) {
    const bookmarks::BookmarkNode* const node = GetNode(row);
    if (!node) {
      return;
    }
    if (node->is_permanent_node()) {
      target = bookmarks::PermanentFolderType::kOtherNode;
    } else {
      target = node->id();
    }
  }
  std::ignore =
      controller_->ShowContextMenu(ToMojoNodeId(target), point, source_type);
}

void BookmarksColumn::WriteDragDataForView(views::View* sender,
                                           const gfx::Point& press_pt,
                                           ui::OSExchangeData* data) {
  auto* const row = views::AsViewClass<BookmarkRow>(sender);
  const bookmarks::BookmarkNode* const node = GetNode(row);
  if (!node) {
    return;
  }
  button_drag_utils::SetDragImage(
      node->url(), std::u16string(row->GetText()),
      row->GetImageModel(views::Button::STATE_NORMAL)
          .value_or(ui::ImageModel())
          .Rasterize(GetColorProvider()),
      &press_pt, data, kIconPadding);
  bookmarks::BookmarkNodeData(node).Write(browser_->GetProfile()->GetPath(),
                                          data);
}

int BookmarksColumn::GetDragOperationsForView(views::View* sender,
                                              const gfx::Point& p) {
  const bookmarks::BookmarkNode* const node =
      GetNode(views::AsViewClass<BookmarkRow>(sender));
  return node && !node->is_permanent_node()
             ? chrome::GetBookmarkDragOperation(browser_->GetProfile(), node)
             : ui::DragDropTypes::DRAG_NONE;
}

bool BookmarksColumn::CanStartDragForView(views::View* sender,
                                          const gfx::Point& press_pt,
                                          const gfx::Point& p) {
  return true;
}

void BookmarksColumn::OnResize(int resize_amount, bool done_resizing) {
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
    pref_registrar_.prefs()->SetInteger(kBookmarksColumnWidthPref, width_);
  }
}

void BookmarksColumn::BookmarkModelChanged() {
  UpdateSoon();
}

void BookmarksColumn::BookmarkModelBeingDeleted() {
  model_observation_.Reset();
}

void BookmarksColumn::BookmarkMetaInfoChanged(
    const bookmarks::BookmarkNode* node) {
  UpdateSoon();
}

void BookmarksColumn::BookmarkNodeFaviconChanged(
    const bookmarks::BookmarkNode* node) {
  const auto row = std::ranges::find(rows_, node->id(),
                                     [](const auto& row) { return row->id(); });
  if (row != rows_.end()) {
    UpdateIcon(*row, node);
  }
}

void BookmarksColumn::OnPrefsChanged() {
  if (!width_before_resizing_) {
    width_ = std::clamp(
        pref_registrar_.prefs()->GetInteger(kBookmarksColumnWidthPref),
        kMinWidth, kMaxWidth);
  }
  OnStateChanged();
}

void BookmarksColumn::OnStateChanged() {
  // The bookmarks are in the bar or here.
  if (auto* const bar = BookmarkBarController::From(&browser_.get())) {
    bar->UpdateBookmarkBarState(
        BookmarkBarController::StateChangeReason::kPrefChange);
  }
  UpdateFloating();
  Update();
  PreferredSizeChanged();
  if (parent()) {
    parent()->InvalidateLayout();
  }
  auto_hide_->Update();
}

void BookmarksColumn::UpdateFloating() {
  if (!IsFloating()) {
    fade_.Reset();
    if (shadow_) {
      shadow_.reset();
      DestroyLayer();
    }
    return;
  }
  if (!shadow_) {
    // The pages are layers, so what's over them has to be one too.
    shadow_ = std::make_unique<views::ViewDecoration>(this);
    shadow_->SetShadow(kElevation);
    layer()->SetFillsBoundsOpaquely(false);
  }
  if (bookmarks_.IsOpen()) {
    fade_.Show();
  } else {
    fade_.Hide();
  }
  AnimationProgressed(&fade_);
}

void BookmarksColumn::AnimationProgressed(const gfx::Animation* animation) {
  if (shadow_) {
    layer()->SetOpacity(fade_.GetCurrentValue());
    shadow_->decoration()->layer()->SetOpacity(fade_.GetCurrentValue());
  }
}

void BookmarksColumn::AnimationEnded(const gfx::Animation* animation) {
  AnimationProgressed(animation);
  if (!IsShown()) {
    Update();
    PreferredSizeChanged();
    if (parent()) {
      parent()->InvalidateLayout();
    }
  }
}

void BookmarksColumn::UpdateSoon() {
  update_factory_.InvalidateWeakPtrs();
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&BookmarksColumn::Update, update_factory_.GetWeakPtr()));
}

void BookmarksColumn::Update() {
  if (!service_->loaded() || !model_observation_.IsObserving()) {
    return;
  }
  ShowDropLocation(std::nullopt);

  struct Entry {
    raw_ptr<const bookmarks::BookmarkNode> node;
    int depth;
    bool is_open;
  };
  std::vector<Entry> entries;
  if (IsShown()) {
    const base::ListValue& open_folders =
        pref_registrar_.prefs()->GetList(kOpenBookmarkFoldersPref);
    const auto add = [&](this const auto& self,
                         const bookmarks::BookmarkNode* node,
                         int depth) -> void {
      const bool is_open =
          node->is_folder() && open_folders.contains(GetFolderId(*node));
      entries.push_back({node, depth, is_open});
      if (is_open) {
        for (const bookmarks::BookmarkNode* child : service_->GetChildren(
                 BookmarkParentFolder::FromFolderNode(node))) {
          self(child, depth + 1);
        }
      }
    };
    for (const bookmarks::BookmarkNode* node :
         service_->GetChildren(BookmarkParentFolder::BookmarkBarFolder())) {
      add(node, 0);
    }
    if (service_->GetChildrenCount(BookmarkParentFolder::OtherFolder())) {
      add(service_->bookmark_model()->other_node(), 0);
    }
  }

  while (rows_.size() > entries.size()) {
    list_->RemoveChildViewT(std::exchange(rows_.back(), nullptr).get());
    rows_.pop_back();
  }
  while (rows_.size() < entries.size()) {
    BookmarkRow* const row =
        list_->AddChildView(std::make_unique<BookmarkRow>());
    row->SetCallback(base::BindRepeating(&BookmarksColumn::OnRowPressed,
                                         base::Unretained(this),
                                         base::Unretained(row)));
    row->set_context_menu_controller(this);
    row->set_drag_controller(this);
    row->SetFocusBehavior(FocusBehavior::ACCESSIBLE_ONLY);
    rows_.push_back(row);
  }
  if (std::ranges::none_of(rows_, [](const auto& row) {
        return row->GetFocusBehavior() ==
               views::PlatformStyle::kDefaultFocusBehavior;
      })) {
    SetFocusableRow(0);
  }
  for (size_t i = 0; i < entries.size(); ++i) {
    rows_[i]->Update(*entries[i].node, entries[i].depth, entries[i].is_open);
    UpdateIcon(rows_[i], entries[i].node);
  }
  empty_label_->SetVisible(entries.empty());
  // Over the rows.
  list_->ReorderChildView(drop_line_, list_->children().size());
  static_cast<RowList*>(list_)->SetRowCount(rows_.size());
}

void BookmarksColumn::UpdateIcon(BookmarkRow* row,
                                 const bookmarks::BookmarkNode* node) {
  if (node->is_folder()) {
    row->UpdateIcon(ui::ImageModel::FromVectorIcon(
        row->is_open() ? vector_icons::kFolderOpenIcon
                       : vector_icons::kFolderFlippableIcon));
    return;
  }
  // Asks for it if it isn't there yet.
  const gfx::Image& favicon = service_->bookmark_model()->GetFavicon(node);
  const ui::ImageModel image =
      favicon.IsEmpty()
          ? favicon::GetDefaultFaviconModel(kColorBookmarkBarBackground)
          : ui::ImageModel::FromImage(favicon);
  // The row may have been a folder, with an icon for each state.
  for (const auto state :
       {views::Button::STATE_NORMAL, views::Button::STATE_HOVERED,
        views::Button::STATE_PRESSED, views::Button::STATE_DISABLED}) {
    row->SetImageModel(state, image);
  }
}

const bookmarks::BookmarkNode* BookmarksColumn::GetNode(
    const BookmarkRow* row) const {
  return bookmarks::GetBookmarkNodeByID(service_->bookmark_model(), row->id());
}

void BookmarksColumn::OnRowPressed(BookmarkRow* row, const ui::Event& event) {
  const bookmarks::BookmarkNode* const node = GetNode(row);
  if (!node) {
    return;
  }
  if (node->is_url()) {
    std::ignore = controller_->OnBookmarkPressed(node->id(), event.flags());
  } else if (event.flags() &
             (ui::EF_MIDDLE_MOUSE_BUTTON | ui::EF_CONTROL_DOWN)) {
    // Opens everything that it has.
    std::ignore = controller_->OnFolderPressed(
        ToMojoNodeId(node->is_permanent_node()
                         ? bookmarks::BookmarkNodeId(
                               bookmarks::PermanentFolderType::kOtherNode)
                         : bookmarks::BookmarkNodeId(node->id())),
        event.flags());
  } else {
    SetOpen(node, !row->is_open());
  }
}

void BookmarksColumn::SetOpen(const bookmarks::BookmarkNode* folder,
                              bool open) {
  if (!folder) {
    return;
  }
  const std::string id = GetFolderId(*folder);
  ScopedListPrefUpdate update(pref_registrar_.prefs(),
                              kOpenBookmarkFoldersPref);
  // Forgets the ones that have been deleted too.
  update->EraseIf([&](const base::Value& value) {
    return !value.is_string() || value.GetString() == id ||
           !service_->bookmark_model()->GetNodeByUuid(
               base::Uuid::ParseLowercase(value.GetString()),
               bookmarks::BookmarkModel::NodeTypeForUuidLookup::
                   kLocalOrSyncableNodes);
  });
  if (open) {
    update->Append(id);
  }
}

bool BookmarksColumn::IsRightAligned() const {
  const auto* const tab_strip =
      tabs::VerticalTabStripStateController::From(&browser_.get());
  return tab_strip && tab_strip->ShouldDisplayVerticalTabs() &&
         tab_strip->IsTabStripRightAligned();
}

BEGIN_METADATA(BookmarksColumn)
END_METADATA

}  // namespace munkin
