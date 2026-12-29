// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_VIEW_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_VIEW_H_

#include <stddef.h>

#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/munkin/strip/strip_input.h"
#include "chrome/browser/ui/munkin/strip/window_strips.h"
#include "chrome/browser/ui/munkin/themes/steady_animation.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rounded_corners_f.h"
#include "ui/views/animation/animation_delegate_views.h"
#include "ui/views/view.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

namespace views {
class WebView;
}  // namespace views

namespace munkin {

// The place where the pages of a strip are. It says which ones have to be shown
// and where, and slides them when the view moves. The ones that come are above,
// in the views that Chromium has for the two sides of a split view, because
// there are never more than two. This one shows the ones that are leaving.
class StripView : public views::View, public views::AnimationDelegateViews {
  METADATA_HEADER(StripView, views::View)

 public:
  StripView(BrowserWindowInterface* browser,
            base::RepeatingClosure changed_callback,
            base::RepeatingClosure moved_callback);
  StripView(const StripView&) = delete;
  StripView& operator=(const StripView&) = delete;
  ~StripView() override;

  // Adds one to `contents_area` at `index`, if `browser` has strips. Returns
  // null if it doesn't. `changed_callback` runs when Update() has to be called,
  // and `moved_callback` when what GetPageBounds() returns changes.
  static StripView* AddTo(views::View* contents_area,
                          size_t index,
                          BrowserWindowInterface* browser,
                          base::RepeatingClosure changed_callback,
                          base::RepeatingClosure moved_callback);

  // Follows the strip of the active tab. Returns the pages to show, which are
  // one or two, or none if it isn't in one or there's a glance over it.
  std::vector<content::WebContents*> Update();

  // Returns whether the strip that's shown is still the one of the active tab.
  bool IsStripOfActiveTab() const;

  // Returns where the page at `index`, among the ones that Update() returned,
  // is now if the strip is in `space`. They're in the same coordinates.
  gfx::Rect GetPageBounds(size_t index, const gfx::Rect& space) const;

  // Shows `contents`, which nothing can be showing, while it leaves from
  // `bounds`. It does nothing if it doesn't have to.
  void ShowLeaving(content::WebContents* contents,
                   const gfx::Rect& bounds,
                   const gfx::RoundedCornersF& corners);

  // Lets go of all the pages, or only of `contents`.
  void Release();
  void Release(content::WebContents* contents);

  // Cuts what `page` paints out of the bounds of `area`, which contains it. The
  // web pages in it already are.
  static void ClipPage(views::View& page, const views::View& area);

  // views::View:
  void AddedToWidget() override;
  void RemovedFromWidget() override;

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;
  void AnimationCanceled(const gfx::Animation* animation) override;

 private:
  // How the strip was the last time.
  struct Layout {
    std::optional<size_t> Find(tabs::TabHandle tab) const;

    tab_groups::TabGroupId group;
    std::vector<tabs::TabHandle> tabs;
    std::vector<StripPage> pages;
    std::vector<size_t> in_view;
    int offset = 0;
    bool is_fullscreen = false;
  };
  struct Leaving {
    tabs::TabHandle tab;
    raw_ptr<views::WebView> view = nullptr;
    // Where it was when it started to leave.
    gfx::Rect bounds;
    int distance = 0;
  };

  // Starts to move the pages from where they are in `layout_` to `layout`.
  void StartSlide(const Layout& layout);
  void EndSlide();

  // Returns how far from its place is a page that has to move `distance`.
  int GetDisplacement(int distance) const;

  // Returns where the page of `tab` is now, if it was shown.
  std::optional<int> GetShownX(tabs::TabHandle tab) const;

  void PlaceLeaving();
  void OnPressed();

  const raw_ref<BrowserWindowInterface> browser_;
  const base::RepeatingClosure changed_callback_;
  const base::RepeatingClosure moved_callback_;
  WindowStrips strips_;
  std::unique_ptr<StripInput> input_;

  std::optional<Layout> layout_;

  SteadyAnimation animation_;
  // How far each page starts from its place.
  std::map<tabs::TabHandle, int> distances_;
  std::vector<Leaving> leaving_;

  base::CallbackListSubscription changed_subscription_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_VIEW_H_
