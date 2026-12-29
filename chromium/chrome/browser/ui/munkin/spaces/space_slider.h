// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_SLIDER_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_SLIDER_H_

#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/munkin/themes/steady_animation.h"
#include "components/tabs/public/tab_interface.h"
#include "ui/base/class_property.h"
#include "ui/events/event_handler.h"
#include "ui/views/animation/animation_delegate_views.h"
#include "ui/views/view_tracker.h"

class BrowserWindowInterface;

namespace gfx {
class Rect;
}  // namespace gfx

namespace views {
class View;
}  // namespace views

namespace munkin {

struct ViewPicture;
class WindowSpaces;

// Whether a view of the vertical tab strip is about the active space, so that
// it has to slide with the tabs.
extern const ui::ClassProperty<bool>* const kSlidesWithSpacesKey;

// Slides the tabs of the vertical tab strip when the window goes from one space
// to another, which it also does when someone swipes over it. The tab strip
// only has the views of the active space, so what leaves is a picture.
class SpaceSlider : public ui::EventHandler,
                    public views::AnimationDelegateViews {
 public:
  // `strip` has the tab strip, `bar`, with the spaces, and the button to open a
  // tab.
  SpaceSlider(BrowserWindowInterface* browser,
              WindowSpaces* spaces,
              views::View* strip,
              views::View* bar);
  SpaceSlider(const SpaceSlider&) = delete;
  SpaceSlider& operator=(const SpaceSlider&) = delete;
  ~SpaceSlider() override;

  // If the space has changed, Prepare() puts back what was shown before, and
  // Start() slides from there. In between, the space can still change.
  void Prepare();
  void Start();

  // ui::EventHandler:
  void OnMouseEvent(ui::MouseEvent* event) override;

  // views::AnimationDelegateViews:
  void AnimationProgressed(const gfx::Animation* animation) override;
  void AnimationEnded(const gfx::Animation* animation) override;

 private:
  enum class Swipe { kNone, kHorizontal, kVertical };

  // Takes the pictures.
  void OnWillSwitch(bool forward);

  // Handles the wheel over the spaces or with Ctrl. Each notch is a space.
  void Turn(int offset);
  // Handles the two fingers on a touchpad. The tabs follow them, and past some
  // distance, the space changes. `offset` is positive to the right.
  void SwipeBy(const ui::MouseWheelEvent& event, int x_offset, int y_offset);
  void EndSwipe();
  void SwitchToNext(bool forward);

  // Moves everything to where it is at this point of the animation.
  void Place();
  void Stop();

  bool CanSlide() const;
  std::vector<tabs::TabHandle> GetShownPins() const;

  // Returns the views of the tab strip that slide, which it can replace.
  std::vector<views::View*> GetSlidingViews(bool with_pins) const;
  void SetOffset(float offset);

  const raw_ref<BrowserWindowInterface> browser_;
  const base::WeakPtr<WindowSpaces> spaces_;
  const raw_ref<views::View> strip_;
  const raw_ref<views::View> bar_;
  base::CallbackListSubscription will_switch_subscription_;

  // What was shown before the switch, until it slides.
  std::vector<ViewPicture> pictures_;
  std::string old_space_;
  std::vector<tabs::TabHandle> old_pins_;
  bool forward_ = false;
  bool is_prepared_ = false;

  // Moves from an offset to its place, while the pictures leave.
  SteadyAnimation animation_;
  views::ViewTracker outgoing_;
  float start_offset_ = 0;
  float outgoing_start_offset_ = 0;
  bool slides_pins_ = false;

  Swipe swipe_ = Swipe::kNone;
  // How far the fingers have gone, and how far the tabs have.
  float swipe_x_ = 0;
  float swipe_y_ = 0;
  float pull_ = 0;
  bool has_switched_in_swipe_ = false;
  base::RetainingOneShotTimer swipe_timer_;

  int turned_ = 0;
  base::TimeTicks last_turn_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SPACE_SLIDER_H_
