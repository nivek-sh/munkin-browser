// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_INPUT_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_INPUT_H_

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "ui/aura/window.h"
#include "ui/aura/window_observer.h"
#include "ui/events/event_handler.h"

namespace ui {
class LocatedEvent;
}  // namespace ui

namespace views {
class View;
}  // namespace views

namespace munkin {

// Moves the strip with the wheel and Alt, and knows when its pages are pressed.
// The pages would get those events, so it sees them before.
class StripInput : public ui::EventHandler, public aura::WindowObserver {
 public:
  // The events count in `area`, which is in `window`.
  StripInput(aura::Window* window,
             const views::View& area,
             base::RepeatingCallback<void(bool forward)> moved_callback,
             base::RepeatingClosure pressed_callback);
  StripInput(const StripInput&) = delete;
  StripInput& operator=(const StripInput&) = delete;
  ~StripInput() override;

  void SetIsEnabled(bool is_enabled);

  bool is_pressed() const { return is_pressed_; }

  // ui::EventHandler:
  void OnMouseEvent(ui::MouseEvent* event) override;
  void OnKeyEvent(ui::KeyEvent* event) override;

  // aura::WindowObserver:
  void OnWindowDestroying(aura::Window* window) override;

 private:
  bool IsInArea(const ui::LocatedEvent& event) const;
  void SetIsPressed(bool is_pressed);

  // Moves the strip a place each time that the wheel turns enough.
  void Turn(int offset, base::TimeTicks time);

  const raw_ref<const views::View> area_;
  const base::RepeatingCallback<void(bool forward)> moved_callback_;
  // Runs when a page starts to be pressed, and some time after it ends.
  const base::RepeatingClosure pressed_callback_;

  bool is_enabled_ = false;
  bool is_pressed_ = false;
  int turned_ = 0;
  // Whether the Alt that's being held has been used with the wheel.
  bool has_used_alt_ = false;
  base::TimeTicks last_turn_;

  base::ScopedObservation<aura::Window, aura::WindowObserver> observation_{
      this};
  base::WeakPtrFactory<StripInput> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIP_INPUT_H_
