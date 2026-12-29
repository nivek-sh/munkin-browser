// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_LIST_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_LIST_H_

#include <memory>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout_view.h"

class BrowserWindowInterface;

namespace views {
class Label;
class Textfield;
}  // namespace views

namespace munkin {

// The tabs of a closed folder, with a box to look for them, floating beside it.
// It opens without taking the focus, and closes when the mouse leaves it unless
// it's being used.
class FolderList : public views::BoxLayoutView,
                   public views::TextfieldController {
  METADATA_HEADER(FolderList, views::BoxLayoutView)

 public:
  FolderList(BrowserWindowInterface* browser,
             const tab_groups::TabGroupId& group,
             std::unique_ptr<ExpandOnHoverLock> tab_strip_lock);
  FolderList(const FolderList&) = delete;
  FolderList& operator=(const FolderList&) = delete;
  ~FolderList() override;

  // Opens the one of `group`, whose header is `anchor`.
  static base::WeakPtr<FolderList> Show(BrowserWindowInterface* browser,
                                        views::View* anchor,
                                        const tab_groups::TabGroupId& group);

  void Close();
  // Closes it unless KeepOpen() is called right after.
  void CloseSoon();
  void KeepOpen();

  // views::BoxLayoutView:
  void OnMouseEntered(const ui::MouseEvent& event) override;
  void OnMouseExited(const ui::MouseEvent& event) override;

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override;
  bool HandleKeyEvent(views::Textfield* sender,
                      const ui::KeyEvent& key_event) override;

 private:
  class Row;

  void CloseIfUnused();
  void OpenTab(tabs::TabHandle tab);
  // Moves the focus to the next row that's shown, or to the box.
  void MoveFocus(bool forward);
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;

  const raw_ref<BrowserWindowInterface> browser_;
  std::vector<raw_ptr<Row>> rows_;
  raw_ptr<views::Textfield> search_ = nullptr;
  raw_ptr<views::Label> nothing_found_ = nullptr;

  // Keeps the tab strip as it is, instead of hiding when the mouse leaves it.
  const std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;
  base::OneShotTimer close_timer_;
  base::WeakPtrFactory<FolderList> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_LIST_H_
