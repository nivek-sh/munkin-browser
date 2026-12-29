// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_HEADER_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_HEADER_H_

#include <memory>
#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/timer/timer.h"
#include "components/tab_groups/tab_group_color.h"
#include "components/tab_groups/tab_group_id.h"
#include "third_party/skia/include/core/SkColor.h"

class BrowserWindowInterface;

namespace views {
class ImageButton;
class Label;
class View;
class Widget;
}  // namespace views

namespace munkin {

class FolderList;
class FolderMark;

// What the header of a tab group needs to be a folder in the vertical tabs: its
// icon with the colour, how many tabs it has while it's closed, the button to
// see it as a strip, and the list of its tabs that opens when the mouse stays
// over it.
class FolderHeader {
 public:
  // Adds its views to `header`, around `title`, which shows the name.
  FolderHeader(BrowserWindowInterface* browser,
               views::View* header,
               views::Label* title);
  FolderHeader(const FolderHeader&) = delete;
  FolderHeader& operator=(const FolderHeader&) = delete;
  ~FolderHeader();

  // `is_button_shown` is whether the button that opens the menu is where the
  // number of tabs goes, because the header is being used.
  void Update(const tab_groups::TabGroupId& group,
              tab_groups::TabGroupColorId color,
              bool is_closed,
              bool is_button_shown,
              SkColor foreground);

  void OnMouseEntered();
  void OnMouseExited();
  // Closes the list, because the header is being used for something else.
  void HideList();

 private:
  void ShowList();
  void ToggleStrip();

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<views::View> header_;
  const raw_ref<views::Label> title_;
  raw_ptr<FolderMark> mark_ = nullptr;
  raw_ptr<views::Label> count_ = nullptr;
  raw_ptr<views::ImageButton> strip_button_ = nullptr;

  std::optional<tab_groups::TabGroupId> group_;
  bool is_closed_ = false;

  base::OneShotTimer show_timer_;
  base::WeakPtr<FolderList> list_;
};

// Returns the colour of the text of the tabs that aren't active, in the window
// of `view`, which is also the one of the folders.
SkColor GetFolderTextColor(const views::View* view);

// Paints `view` like a tab that isn't active, with the mouse over it or not.
void SetFolderBackground(views::View* view, bool is_highlighted);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_FOLDER_HEADER_H_
