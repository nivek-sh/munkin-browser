// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_BAR_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_BAR_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/munkin/spaces/spaces_drop_target.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/context_menu_controller.h"
#include "ui/views/view.h"

class BrowserWindowInterface;
class ExpandOnHoverLock;

namespace tab_groups {
class STGEverythingMenu;
}  // namespace tab_groups

namespace views {
class MenuRunner;
}  // namespace views

namespace munkin {

class SpaceButton;
class SpaceSlider;
class SpacesMenu;
class WindowSpaces;

// The spaces at the foot of the vertical tab strip: an icon for each one, and a
// button to add one. When the tab strip is collapsed, they're in a column. Tabs
// can be dropped on them. The name of the active one is above the tabs, unless
// it's the only one.
//
// Between them there are two more buttons: one opens the column of bookmarks,
// and the other one the menu of the saved tab groups.
//
// It also hides the tabs of the other spaces from the tab strip.
class SpacesBar : public views::View,
                  public views::ContextMenuController,
                  public SpacesDropTarget {
  METADATA_HEADER(SpacesBar, views::View)

 public:
  SpacesBar(BrowserWindowInterface* browser, WindowSpaces* spaces);
  ~SpacesBar() override;

  // Adds one at the end of `parent`, unless the window doesn't have spaces.
  static views::View* AddTo(views::View* parent,
                            BrowserWindowInterface* browser);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;

 private:
  // views::ContextMenuController:
  void ShowContextMenuForViewImpl(
      views::View* source,
      const gfx::Point& point,
      ui::mojom::MenuSourceType source_type) override;

  // SpacesDropTarget:
  gfx::Rect GetDropArea() const override;
  bool HighlightAt(const std::optional<gfx::Point>& point_in_screen) override;
  base::OnceClosure TakeTabs(std::vector<tabs::TabHandle> tabs) override;

  void OnSpacesChanged();
  void ShowMenu(const std::string& space,
                const gfx::Rect& anchor,
                ui::mojom::MenuSourceType source_type);
  void OnMenuClosed();
  void SetStacked(bool stacked);

  void AddBookmarksButton();
  void UpdateBookmarksButton();
  void AddTabGroupsButton();
  void ShowTabGroups();

  void UpdateButtons();
  // Adds the header to the tab strip if it doesn't have it.
  void UpdateHeader();
  void UpdateTabs();
  void UpdateTabsSoon();
  // The tab strip did it before the tabs of the space were visible.
  void ScrollToActiveTab();

  // Counts the ones that are visible.
  int GetButtonCount() const;
  // Returns how many buttons fit in each row, for a bar that's `width` wide.
  int GetColumns(int width) const;

  const raw_ref<BrowserWindowInterface> browser_;
  const base::WeakPtr<WindowSpaces> spaces_;
  bool stacked_ = false;

  // One for each space.
  std::vector<raw_ptr<SpaceButton>> buttons_;
  // Null if the window can't have them.
  raw_ptr<SpaceButton> bookmarks_button_ = nullptr;
  raw_ptr<SpaceButton> tab_groups_button_ = nullptr;
  raw_ptr<SpaceButton> new_space_button_ = nullptr;
  // The one that would take the tabs that are being dragged.
  raw_ptr<SpaceButton> drop_button_ = nullptr;

  // The last space that has been scrolled.
  std::string scrolled_space_;
  std::unique_ptr<SpaceSlider> slider_;
  std::unique_ptr<SpacesMenu> menu_;
  std::unique_ptr<views::MenuRunner> menu_runner_;
  std::unique_ptr<tab_groups::STGEverythingMenu> tab_groups_menu_;
  // Keeps a collapsed tab strip that the pointer has expanded as it is.
  std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;

  base::CallbackListSubscription changed_subscription_;
  base::CallbackListSubscription collapse_subscription_;
  base::CallbackListSubscription mode_subscription_;
  base::CallbackListSubscription bookmarks_subscription_;
  base::WeakPtrFactory<SpacesBar> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SPACES_BAR_H_
