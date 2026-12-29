// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_BUTTON_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_BUTTON_H_

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/controls/button/image_button.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

namespace views {
class Widget;
}  // namespace views

namespace munkin {

class TabBoosts;

// The brush at the end of the address bar that opens the boost of the page. It
// has another color if there's one.
class BoostButton : public views::ImageButton {
  METADATA_HEADER(BoostButton, views::ImageButton)

 public:
  explicit BoostButton(BrowserWindowInterface* browser);
  ~BoostButton() override;

  // Adds one to `parent`, or returns null if the window isn't for it.
  static BoostButton* AddTo(views::View* parent,
                            BrowserWindowInterface* browser);

  // Shows what there is about the page of `contents`, which can be null, unless
  // `is_hidden`.
  void Update(content::WebContents* contents, bool is_hidden);

  // views::ImageButton:
  void OnThemeChanged() override;

 private:
  void OnPressed();
  void UpdateIcon();

  const raw_ref<BrowserWindowInterface> browser_;
  base::WeakPtr<TabBoosts> boosts_;
  base::CallbackListSubscription changed_subscription_;
  bool is_active_ = false;
  base::WeakPtr<views::Widget> panel_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_BUTTON_H_
