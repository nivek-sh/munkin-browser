// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_LAYOUT_NAVIGATION_HEADER_H_
#define CHROME_BROWSER_UI_MUNKIN_LAYOUT_NAVIGATION_HEADER_H_

#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "ui/views/layout/flex_layout_view.h"

class BrowserWindowInterface;

namespace gfx {
class Point;
}  // namespace gfx

namespace munkin {

// The top of the vertical tabs when they take the whole height of the window:
// the menu, the button to collapse them, back, forward and reload.
//
// They are the buttons of the toolbar, which still owns their state. They go
// back to it when the tabs are collapsed, because they don't fit here, and when
// the tabs are not vertical.
class NavigationHeader : public views::FlexLayoutView {
  METADATA_HEADER(NavigationHeader, views::FlexLayoutView)

 public:
  DECLARE_USER_DATA(NavigationHeader);

  struct ToolbarViews {
    raw_ptr<views::View> toolbar;
    raw_ptr<views::View> menu;
    raw_ptr<views::View> collapse;
    raw_ptr<views::View> back;
    raw_ptr<views::View> forward;
    raw_ptr<views::View> reload;
    raw_ptr<views::View> extensions;
    // What is next to the extensions in Helium, and what ends the toolbar.
    raw_ptr<views::View> before_extensions;
    raw_ptr<views::View> overflow;
  };

  explicit NavigationHeader(BrowserWindowInterface* browser);
  ~NavigationHeader() override;

  // Adds one at the start of `parent`.
  static NavigationHeader* AddTo(views::View* parent,
                                 BrowserWindowInterface* browser);

  static NavigationHeader* From(BrowserWindowInterface* browser);

  // Moves the buttons here or to the toolbar, and the extensions to the side of
  // the toolbar where the tabs are.
  void Update(const ToolbarViews& views);

  // Gives the buttons back to the toolbar, before it is destroyed.
  void ReturnButtons(const ToolbarViews& views);

  // Whether dragging from `point` moves the window.
  bool IsPositionInWindowCaption(const gfx::Point& point) const;

 private:
  bool ShouldHaveButtons() const;
  void TakeButtons(const ToolbarViews& views);
  void PlaceExtensions(const ToolbarViews& views);

  const raw_ref<BrowserWindowInterface> browser_;
  raw_ptr<views::View> spacer_ = nullptr;
  ui::ScopedUnownedUserData<NavigationHeader> scoped_unowned_user_data_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_LAYOUT_NAVIGATION_HEADER_H_
