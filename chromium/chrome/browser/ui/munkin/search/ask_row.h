// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_ASK_ROW_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_ASK_ROW_H_

#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/button.h"

class BrowserWindowInterface;

namespace munkin {

// The last row of the search, that asks the AI what has been typed. It looks
// like the suggestions, but it isn't one of them, so it never moves nor is the
// one that Enter chooses.
class AskRow : public views::Button {
  METADATA_HEADER(AskRow, views::Button)

 public:
  AskRow(BrowserWindowInterface* browser, PressedCallback callback);
  ~AskRow() override;

  static bool IsAvailable(BrowserWindowInterface* browser);

  // views::Button:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;
  void StateChanged(ButtonState old_state) override;
  void OnThemeChanged() override;

 private:
  void UpdateBackground();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_ASK_ROW_H_
