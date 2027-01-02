// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_COLUMN_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_COLUMN_H_

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/ui/munkin/bookmarks/window_bookmarks.h"
#include "components/bookmarks/browser/base_bookmark_model_observer.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node_data.h"
#include "components/prefs/pref_change_registrar.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/animation/slide_animation.h"
#include "ui/views/animation/animation_delegate_views.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/controls/resize_area_delegate.h"
#include "ui/views/drag_controller.h"
#include "ui/views/view.h"

class BookmarkMergedSurfaceService;
class BrowserView;
class BrowserWindowInterface;
struct BookmarkParentFolder;

namespace bookmark_bar_api {
class BookmarkBarUIController;
}  // namespace bookmark_bar_api

namespace bookmarks {
class BookmarkNode;
}  // namespace bookmarks

namespace gfx {
class Rect;
}  // namespace gfx

namespace ui {
class LayerTreeOwner;
}  // namespace ui

namespace views {
class Label;
class ResizeArea;
class ScrollView;
class ViewDecoration;
}  // namespace views

namespace munkin {

class BookmarkRow;
class BookmarksAutoHide;
class SectionHeader;

// The bookmarks, in a column between the tabs and the page. Folders open in
// place. WindowBookmarks says when it's open. If it hides on its own, it floats
// over the page. It never takes the place of a side panel.
class BookmarksColumn : public views::View,
                        public views::AnimationDelegateViews,
                        public views::ContextMenuController,
                        public views::DragController,
                        public views::ResizeAreaDelegate,
                        public bookmarks::BaseBookmarkModelObserver {
  METADATA_HEADER(BookmarksColumn, views::View)

 public:
  BookmarksColumn(BrowserView* browser_view, BrowserWindowInterface* browser);
  ~BookmarksColumn() override;

  // Adds one to `browser_view`, unless its window can't have it.
  static void AddTo(BrowserView* browser_view, BrowserWindowInterface* browser);
  // Returns the one that `browser_view` has, or null.
  static BookmarksColumn* FindIn(const views::View* browser_view);

  // Whether it's at the right of the page, next to the tabs.
  bool IsRightAligned() const;

  bool IsFloating() const;

  // The one that someone has chosen, or less if there isn't so much space. Zero
  // if there isn't enough, or if it's closed.
  int GetWidthThatFits(int available_width) const;

  // Where it goes when it floats: in `page`, next to `tabs`, which may be over
  // it. Empty if it's closed.
  gfx::Rect GetFloatingBounds(const gfx::Rect& page,
                              const gfx::Rect& tabs) const;

  // views::View:
  void Layout(PassKey) override;
  void OnThemeChanged() override;
  bool OnKeyPressed(const ui::KeyEvent& event) override;
  bool GetDropFormats(int* formats,
                      std::set<ui::ClipboardFormatType>* format_types) override;
  bool AreDropTypesRequired() override;
  bool CanDrop(const ui::OSExchangeData& data) override;
  int OnDragUpdated(const ui::DropTargetEvent& event) override;
  void OnDragExited() override;
  DropCallback GetDropCallback(const ui::DropTargetEvent& event) override;

 private:
  // Where what's being dragged would go.
  struct DropLocation;

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // views::DragController:
  void WriteDragDataForView(views::View* sender,
                            const gfx::Point& press_pt,
                            ui::OSExchangeData* data) override;
  int GetDragOperationsForView(views::View* sender,
                               const gfx::Point& p) override;
  bool CanStartDragForView(views::View* sender,
                           const gfx::Point& press_pt,
                           const gfx::Point& p) override;

  // views::ResizeAreaDelegate:
  void OnResize(int resize_amount, bool done_resizing) override;

  // bookmarks::BaseBookmarkModelObserver:
  void BookmarkModelChanged() override;
  void BookmarkModelBeingDeleted() override;
  void BookmarkMetaInfoChanged(const bookmarks::BookmarkNode* node) override;
  void BookmarkNodeFaviconChanged(const bookmarks::BookmarkNode* node) override;

  void OnPrefsChanged();
  void OnStateChanged();
  void UpdateFloating();
  // Whether it can be seen, which is a little longer than what it's open.
  bool IsShown() const;
  // Whether the tabs float too, apart from the edges of the window.
  bool IsDetached() const;
  void UpdateSoon();
  void Update();
  void UpdateIcon(BookmarkRow* row, const bookmarks::BookmarkNode* node);

  // Null if it isn't there anymore.
  const bookmarks::BookmarkNode* GetNode(const BookmarkRow* row) const;
  void OnRowPressed(BookmarkRow* row, const ui::Event& event);
  void SetOpen(const bookmarks::BookmarkNode* folder, bool open);
  bool OnKeyPressedOnRow(size_t index, const ui::KeyEvent& event);
  void FocusRow(size_t index);
  // The Tab key stops at one row. The arrows go through the rest.
  void SetFocusableRow(size_t index);

  std::optional<DropLocation> GetDropLocation(const ui::DropTargetEvent& event);
  // How many rows are of the bookmarks bar.
  size_t GetRowCountOfBar() const;
  void ShowDropLocation(const std::optional<DropLocation>& location);
  void Drop(const bookmarks::BookmarkNodeData& data,
            const BookmarkParentFolder& parent,
            size_t index,
            bool copy,
            const ui::DropTargetEvent& event,
            ui::mojom::DragOperation& output_drag_op,
            std::unique_ptr<ui::LayerTreeOwner> drag_image_layer_owner);

  const raw_ref<BrowserView> browser_view_;
  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ptr<BookmarkMergedSurfaceService> service_;
  WindowBookmarks bookmarks_;
  const std::unique_ptr<BookmarksAutoHide> auto_hide_;
  // It opens the bookmarks and their menu, as in the bookmarks bar.
  const std::unique_ptr<bookmark_bar_api::BookmarkBarUIController> controller_;
  int width_ = 0;
  std::optional<int> width_before_resizing_;

  // Only while it floats.
  std::unique_ptr<views::ViewDecoration> shadow_;
  gfx::SlideAnimation fade_{this};

  raw_ptr<SectionHeader> header_ = nullptr;
  raw_ptr<views::ScrollView> scroll_view_ = nullptr;
  raw_ptr<views::View> list_ = nullptr;
  raw_ptr<views::Label> empty_label_ = nullptr;
  // Where a drop would go between two rows.
  raw_ptr<views::View> drop_line_ = nullptr;
  raw_ptr<views::ResizeArea> resize_area_ = nullptr;
  std::vector<raw_ptr<BookmarkRow>> rows_;
  // The folder that a drop would go in.
  raw_ptr<BookmarkRow> drop_row_ = nullptr;
  bookmarks::BookmarkNodeData drop_data_;

  PrefChangeRegistrar pref_registrar_;
  base::CallbackListSubscription bookmarks_subscription_;
  base::ScopedObservation<bookmarks::BookmarkModel,
                          bookmarks::BookmarkModelObserver>
      model_observation_{this};
  // Only for the updates that are waiting.
  base::WeakPtrFactory<BookmarksColumn> update_factory_{this};
  base::WeakPtrFactory<BookmarksColumn> drop_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_COLUMN_H_
