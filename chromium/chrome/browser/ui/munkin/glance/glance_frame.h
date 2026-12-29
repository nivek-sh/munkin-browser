// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCE_FRAME_H_
#define CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCE_FRAME_H_

#include <memory>
#include <optional>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/munkin/glance/link_clicks.h"
#include "chrome/browser/ui/munkin/glance/window_glances.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace aura {
class ScopedWindowEventTargetingBlocker;
}  // namespace aura

namespace views {
class Label;
class WebView;
}  // namespace views

namespace munkin {

// What's around the page of a glance: the dimmed page of its base, the address
// and the buttons. It's below the view with the page of the active tab, which
// is the one of the glance, and says where that one goes.
class GlanceFrame : public views::View, public content::WebContentsObserver {
  METADATA_HEADER(GlanceFrame, views::View)

 public:
  explicit GlanceFrame(BrowserWindowInterface* browser);
  GlanceFrame(const GlanceFrame&) = delete;
  GlanceFrame& operator=(const GlanceFrame&) = delete;
  ~GlanceFrame() override;

  // Adds one to `contents_area` at `index`, if `browser` has glances. Returns
  // null if it doesn't.
  static GlanceFrame* AddTo(views::View* contents_area,
                            size_t index,
                            BrowserWindowInterface* browser);

  // Follows the active tab. It has to be called when no view shows its page,
  // because the page of a base goes from one to another.
  void Update();

  // Returns whether there's a glance to show around. A page in full screen
  // takes everything.
  bool IsNeeded() const;

  // Returns where the page of the glance goes if this is in `bounds`, both in
  // the same coordinates.
  static gfx::Rect GetPageBounds(const gfx::Rect& bounds);
  static gfx::RoundedCornersF GetPageCorners();

  // Returns whether the base is one of the two pages of a split or a strip,
  // which are both shown, and how they're laid out.
  bool CoversSplit() const {
    return split_look_.has_value() || strip_pages_.size() > 1;
  }
  split_tabs::SplitTabLayout GetSplitLayout() const;

  // Sets the space that the two pages of a split leave between them, and the
  // corners of the page that's behind.
  void SetBaseLook(int split_gap, const gfx::RoundedCornersF& corners);

  // views::View:
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void Layout(PassKey) override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;
  bool AcceleratorPressed(const ui::Accelerator& accelerator) override;

  // content::WebContentsObserver:
  void DidStartNavigation(content::NavigationHandle* handle) override;
  void DidFinishNavigation(content::NavigationHandle* handle) override;

 private:
  class Card;
  class Dim;

  // Shows the pages of `bases`, or none.
  void SetBases(const std::vector<content::WebContents*>& bases);
  void UpdateAddress();
  void UpdateAccelerator();
  void OnGlancesChanged();

  const raw_ref<BrowserWindowInterface> browser_;
  WindowGlances glances_;
  std::unique_ptr<LinkClicks> link_clicks_;

  // The second one is for a base in a split.
  std::vector<raw_ptr<views::WebView>> base_views_;
  std::vector<std::unique_ptr<aura::ScopedWindowEventTargetingBlocker>>
      base_blockers_;
  raw_ptr<Dim> dim_ = nullptr;
  raw_ptr<Card> card_ = nullptr;
  raw_ptr<views::View> buttons_ = nullptr;
  raw_ptr<views::View> beside_button_ = nullptr;

  bool has_accelerator_ = false;
  std::optional<split_tabs::SplitTabVisualData> split_look_;
  std::vector<Strips::PageInView> strip_pages_;
  int split_gap_ = 0;
  gfx::RoundedCornersF base_corners_;

  base::CallbackListSubscription changed_subscription_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_GLANCE_GLANCE_FRAME_H_
