// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/steady_animation.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kMaxStep = base::Milliseconds(34);

}  // namespace

SteadyAnimation::SteadyAnimation(base::TimeDelta duration,
                                 gfx::AnimationDelegate* delegate)
    : gfx::LinearAnimation(duration, kDefaultFrameRate, delegate) {}

SteadyAnimation::~SteadyAnimation() = default;

// static
bool SteadyAnimation::IsWanted() {
  return gfx::Animation::ShouldRenderRichAnimation() &&
         !gfx::Animation::PrefersReducedMotion();
}

void SteadyAnimation::Step(base::TimeTicks time_now) {
  const base::TimeDelta late = time_now - last_step_ - kMaxStep;
  if (late.is_positive()) {
    SetStartTime(start_time() + late);
  }
  last_step_ = time_now;
  gfx::LinearAnimation::Step(time_now);
}

void SteadyAnimation::AnimationStarted() {
  gfx::LinearAnimation::AnimationStarted();
  last_step_ = start_time();
}

}  // namespace munkin
