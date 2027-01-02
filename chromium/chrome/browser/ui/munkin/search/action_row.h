// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_ACTION_ROW_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_ACTION_ROW_H_

#include <string>

#include "base/memory/raw_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/button.h"

namespace ui {
class ImageModel;
}

namespace views {
class Label;
}

namespace munkin {

// A row of the search that does something with what has been typed. It looks
// like the suggestions, but it isn't one of them. The text field keeps the
// focus.
class ActionRow : public views::Button {
  METADATA_HEADER(ActionRow, views::Button)

 public:
  // `detail` goes next to `title`, and `key` at the end. Both may be empty.
  ActionRow(const ui::ImageModel& icon,
            const std::u16string& title,
            const std::u16string& detail,
            const std::u16string& key,
            PressedCallback callback);
  ActionRow(const ActionRow&) = delete;
  ActionRow& operator=(const ActionRow&) = delete;
  ~ActionRow() override;

  // Whether it's the one that Enter chooses.
  void SetSelected(bool is_selected);

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void StateChanged(ButtonState old_state) override;
  void OnThemeChanged() override;

 private:
  void UpdateLook();

  bool is_selected_ = false;
  raw_ptr<views::Label> title_ = nullptr;
  raw_ptr<views::Label> detail_ = nullptr;
  raw_ptr<views::Label> key_ = nullptr;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_ACTION_ROW_H_
