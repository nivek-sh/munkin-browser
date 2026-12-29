// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_CENTER_CENTER_BUBBLE_H_
#define CHROME_BROWSER_UI_MUNKIN_CENTER_CENTER_BUBBLE_H_

#include <memory>
#include <optional>
#include <string>

#include "base/memory/raw_ref.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/layout/box_layout_view.h"

class BrowserWindowInterface;

namespace munkin {

// What a bubble in the center of the page shows, like the search. A window has
// one at most.
class CenterBubbleView : public views::BoxLayoutView {
  METADATA_HEADER(CenterBubbleView, views::BoxLayoutView)

 public:
  DECLARE_USER_DATA(CenterBubbleView);

  // Replaces the one that `browser` has.
  explicit CenterBubbleView(BrowserWindowInterface* browser);
  CenterBubbleView(const CenterBubbleView&) = delete;
  CenterBubbleView& operator=(const CenterBubbleView&) = delete;
  ~CenterBubbleView() override;

  // Returns the one that `browser` has open, or null.
  static CenterBubbleView* From(BrowserWindowInterface* browser);

  // Shows `view`. `title` is only for screen readers.
  static void Show(std::unique_ptr<CenterBubbleView> view,
                   const std::u16string& title,
                   bool closes_on_deactivate);

  // Closes it. It's asynchronous, so what calls this can finish.
  void Close();

  // Closes it to open another one.
  void Discard();

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override;

 protected:
  BrowserWindowInterface& browser() const { return *browser_; }

  // The view that gets the focus.
  virtual views::View* GetInitiallyFocused() = 0;

  // Views that the bubble uses until it closes have to be alive until this.
  void ResetBubble();

 private:
  const raw_ref<BrowserWindowInterface> browser_;
  // The window of the bubble doesn't delete it, but it does delete this view.
  std::unique_ptr<views::BubbleDialogDelegate> bubble_;
  std::optional<ui::ScopedUnownedUserData<CenterBubbleView>>
      scoped_unowned_user_data_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_CENTER_CENTER_BUBBLE_H_
