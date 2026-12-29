// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_THEMES_STEADY_ANIMATION_H_
#define CHROME_BROWSER_UI_MUNKIN_THEMES_STEADY_ANIMATION_H_

#include "base/time/time.h"
#include "ui/gfx/animation/linear_animation.h"

namespace munkin {

// An animation that waits for the frames that are late instead of skipping
// ahead. Showing another space is a lot of work for the first ones.
class SteadyAnimation : public gfx::LinearAnimation {
 public:
  SteadyAnimation(base::TimeDelta duration, gfx::AnimationDelegate* delegate);
  SteadyAnimation(const SteadyAnimation&) = delete;
  SteadyAnimation& operator=(const SteadyAnimation&) = delete;
  ~SteadyAnimation() override;

  // Whether the person hasn't asked the system for fewer animations.
  static bool IsWanted();

 protected:
  // gfx::LinearAnimation:
  void Step(base::TimeTicks time_now) override;
  void AnimationStarted() override;

 private:
  base::TimeTicks last_step_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_THEMES_STEADY_ANIMATION_H_
