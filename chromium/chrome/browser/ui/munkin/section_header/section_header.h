// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SECTION_HEADER_SECTION_HEADER_H_
#define CHROME_BROWSER_UI_MUNKIN_SECTION_HEADER_SECTION_HEADER_H_

#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/view.h"

class TabStripFlatEdgeButton;

namespace ui {
class Event;
}  // namespace ui

namespace views {
class Label;
}  // namespace views

namespace munkin {

// The title of a list in a side bar, and a button with three dots that opens a
// menu. Unlike the items of the list, it has no icon nor background.
class SectionHeader : public views::View {
  METADATA_HEADER(SectionHeader, views::View)

 public:
  using ShowMenuCallback =
      base::RepeatingCallback<void(const gfx::Rect& anchor,
                                   const ui::Event& event)>;

  // `options` is the name of the button.
  SectionHeader(const std::u16string& options, ShowMenuCallback show_menu);
  ~SectionHeader() override;

  void SetTitle(const std::u16string& title);

  // Runs when someone double-clicks on the title.
  void SetDoubleClickCallback(base::RepeatingClosure callback);

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void Layout(PassKey) override;
  bool OnMousePressed(const ui::MouseEvent& event) override;

 private:
  base::RepeatingClosure double_click_callback_;
  raw_ptr<views::Label> label_ = nullptr;
  raw_ptr<TabStripFlatEdgeButton> menu_button_ = nullptr;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SECTION_HEADER_SECTION_HEADER_H_
