// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SECTION_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SECTION_H_

#include <memory>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/menus/simple_menu_model.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

class BrowserWindowInterface;
class ExpandOnHoverLock;

namespace ui {
class Event;
}  // namespace ui

namespace views {
class MenuRunner;
class ScrollView;
}  // namespace views

namespace munkin {

class ArchiveRow;
class ArchiveService;
class WindowSpaces;

// What's archived in the active space, under the tabs of the vertical tab
// strip. It's only a line until someone opens it. It isn't there if there's
// nothing in it, or if the tab strip is collapsed.
class ArchiveSection : public views::View,
                       public views::ContextMenuController,
                       public ui::SimpleMenuModel::Delegate {
  METADATA_HEADER(ArchiveSection, views::View)

 public:
  ArchiveSection(BrowserWindowInterface* browser,
                 ArchiveService* service,
                 WindowSpaces* spaces);
  ~ArchiveSection() override;

  // Adds one at the end of `parent`, unless the window doesn't have an archive.
  static void AddTo(views::View* parent, BrowserWindowInterface* browser);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  gfx::Size GetMinimumSize() const override;
  void Layout(PassKey) override;

 private:
  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // ui::SimpleMenuModel::Delegate:
  void ExecuteCommand(int command_id, int event_flags) override;

  std::string GetSpace() const;
  void Update();
  void ToggleOpen();
  void ShowMore();
  void OnRowPressed(ArchiveRow* row, const ui::Event& event);
  void OnMenuClosed();

  const raw_ref<BrowserWindowInterface> browser_;
  const base::WeakPtr<ArchiveService> service_;
  // Null if the window doesn't have spaces.
  const base::WeakPtr<WindowSpaces> spaces_;
  bool is_strip_expanded_ = true;
  bool is_open_ = false;
  // How many rows there can be, for the space that they're from.
  size_t max_rows_;
  std::string shown_space_;

  raw_ptr<ArchiveRow> header_ = nullptr;
  raw_ptr<views::ScrollView> scroll_view_ = nullptr;
  raw_ptr<views::View> list_ = nullptr;
  std::vector<raw_ptr<ArchiveRow>> rows_;
  raw_ptr<ArchiveRow> more_row_ = nullptr;

  // The id of the item that the menu is about.
  std::string menu_item_;
  std::unique_ptr<ui::SimpleMenuModel> menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
  // Keeps a collapsed tab strip that the pointer has expanded as it is.
  std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;

  base::CallbackListSubscription archive_subscription_;
  base::CallbackListSubscription spaces_subscription_;
  base::CallbackListSubscription collapse_subscription_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SECTION_H_
