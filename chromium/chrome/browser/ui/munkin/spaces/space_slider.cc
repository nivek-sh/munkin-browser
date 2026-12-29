// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/space_slider.h"

#include <cmath>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "build/build_config.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/spaces/space_header.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/munkin/spaces/view_picture.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/munkin/themes/window_theme.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "chrome/browser/ui/views/tabs/vertical/vertical_tab_strip_bottom_container.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/animation/tween.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kReturnDuration = base::Milliseconds(160);

// Nothing says when the fingers leave the touchpad.
constexpr base::TimeDelta kSwipeTimeout = base::Milliseconds(300);
// How far they go before it's clear in which direction.
constexpr float kSwipeStart = 12;
constexpr float kSwipeToSwitch = 90;
constexpr float kPullRatio = 0.4f;

}  // namespace

DEFINE_UI_CLASS_PROPERTY_KEY(bool, kSlidesWithSpacesKey, false)

SpaceSlider::SpaceSlider(BrowserWindowInterface* browser,
                         WindowSpaces* spaces,
                         views::View* strip,
                         views::View* bar)
    : views::AnimationDelegateViews(strip),
      browser_(*browser),
      spaces_(spaces->GetWeakPtr()),
      strip_(*strip),
      bar_(*bar),
      animation_(kThemeFadeDuration, this),
      swipe_timer_(
          FROM_HERE,
          kSwipeTimeout,
          base::BindRepeating(&SpaceSlider::EndSwipe, base::Unretained(this))) {
  strip->AddPreTargetHandler(this);
  will_switch_subscription_ = spaces->RegisterWillSwitch(
      base::BindRepeating(&SpaceSlider::OnWillSwitch, base::Unretained(this)));
}

SpaceSlider::~SpaceSlider() {
  strip_->RemovePreTargetHandler(this);
}

void SpaceSlider::Prepare() {
  if (!pictures_.empty()) {
    slides_pins_ = GetShownPins() != old_pins_;
    if (!slides_pins_) {
      pictures_.erase(pictures_.begin());
    }
    views::View* const outgoing =
        strip_->AddChildView(CreatePicturesView(std::exchange(pictures_, {})));
    outgoing->SetProperty(views::kViewIgnoredByLayoutKey, true);
    outgoing->SetBoundsRect(strip_->GetLocalBounds());
    outgoing_.SetView(outgoing);
    outgoing_start_offset_ = std::exchange(pull_, 0);
    is_prepared_ = true;
  }
  if (is_prepared_) {
    const float side = forward_ == base::i18n::IsRTL() ? -1 : 1;
    start_offset_ = outgoing_start_offset_ + side * strip_->width();
    Place();
  }
}

void SpaceSlider::Start() {
  if (!is_prepared_) {
    return;
  }
  // Closing the last page of a space shows another one for a moment.
  if (!spaces_ || spaces_->active_space() == old_space_) {
    Stop();
    return;
  }
  is_prepared_ = false;
  animation_.SetDuration(kThemeFadeDuration);
  animation_.Start();
}

void SpaceSlider::OnMouseEvent(ui::MouseEvent* event) {
  if (!event->IsMouseWheelEvent() || !spaces_ ||
      spaces_->service().spaces().size() < 2 ||
      !browser_->GetTabStripModel()->delegate()->IsTabStripEditable()) {
    return;
  }
  const ui::MouseWheelEvent& wheel = *event->AsMouseWheelEvent();
  int x_offset = wheel.x_offset();
#if BUILDFLAG(IS_WIN)
  // Windows has it the other way around.
  x_offset = -x_offset;
#endif
  const bool turns = wheel.IsControlDown() ||
                     bar_->Contains(static_cast<views::View*>(event->target()));
  if (turns && wheel.y_offset() != 0) {
    Turn(wheel.y_offset());
    event->SetHandled();
    event->StopPropagation();
    return;
  }
  SwipeBy(wheel, x_offset, wheel.y_offset());
  if (swipe_ == Swipe::kHorizontal) {
    event->SetHandled();
    event->StopPropagation();
  }
}

void SpaceSlider::AnimationProgressed(const gfx::Animation* animation) {
  Place();
}

void SpaceSlider::AnimationEnded(const gfx::Animation* animation) {
  Stop();
}

void SpaceSlider::OnWillSwitch(bool forward) {
  forward_ = forward;
  if (!pictures_.empty() || is_prepared_) {
    // Nobody has seen the space that it was going to.
    return;
  }
  if (!CanSlide()) {
    Stop();
    return;
  }

  // The tabs are followed by the fingers, not by the pictures.
  const float pull = pull_;
  Stop();
  old_space_ = spaces_->active_space();
  old_pins_ = GetShownPins();
  for (views::View* view : GetSlidingViews(/*with_pins=*/true)) {
    if (view->GetVisible() || !view->GetProperty(kSlidesWithSpacesKey)) {
      pictures_.push_back(TakePicture(view, &strip_.get()));
    }
  }
  pull_ = pull;
  SetOffset(pull);
}

void SpaceSlider::Turn(int offset) {
  const base::TimeTicks now = base::TimeTicks::Now();
  if (now - last_turn_ > kSwipeTimeout || (offset > 0) != (turned_ > 0)) {
    turned_ = 0;
  }
  last_turn_ = now;
  turned_ += offset;
  if (std::abs(turned_) >= ui::MouseWheelEvent::kWheelDelta) {
    const bool forward = turned_ < 0;
    turned_ = 0;
    SwitchToNext(forward);
  }
}

void SpaceSlider::SwipeBy(const ui::MouseWheelEvent& event,
                          int x_offset,
                          int y_offset) {
  swipe_timer_.Reset();
  swipe_x_ += x_offset;
  swipe_y_ += y_offset;
  if (swipe_ == Swipe::kNone) {
    if (std::abs(swipe_x_) >= kSwipeStart &&
        std::abs(swipe_x_) > std::abs(swipe_y_)) {
      swipe_ = Swipe::kHorizontal;
    } else if (std::abs(swipe_y_) >= kSwipeStart) {
      swipe_ = Swipe::kVertical;
    }
  }
  // The touchpad goes on for a while after the fingers leave it.
  if (swipe_ != Swipe::kHorizontal || has_switched_in_swipe_) {
    return;
  }

  if (std::abs(swipe_x_) >= kSwipeToSwitch) {
    has_switched_in_swipe_ = true;
    SwitchToNext((swipe_x_ < 0) != base::i18n::IsRTL());
  } else if (CanSlide()) {
    Stop();
    pull_ = swipe_x_ * kPullRatio;
    SetOffset(pull_);
  }
}

void SpaceSlider::EndSwipe() {
  swipe_ = Swipe::kNone;
  swipe_x_ = 0;
  swipe_y_ = 0;
  has_switched_in_swipe_ = false;
  if (pull_ != 0) {
    slides_pins_ = false;
    start_offset_ = std::exchange(pull_, 0);
    animation_.SetDuration(kReturnDuration);
    animation_.Start();
  }
}

void SpaceSlider::SwitchToNext(bool forward) {
  if (spaces_) {
    spaces_->SwitchToNext(forward);
  }
}

void SpaceSlider::Place() {
  const double progress = gfx::Tween::CalculateValue(
      gfx::Tween::EASE_OUT_3,
      animation_.is_animating() ? animation_.GetCurrentValue() : 0);
  SetOffset(gfx::Tween::FloatValueBetween(progress, start_offset_, 0));
  if (views::View* const outgoing = outgoing_.view()) {
    const float side = start_offset_ > 0 ? -1 : 1;
    outgoing->SetTransform(gfx::Transform::MakeTranslation(
        gfx::Tween::FloatValueBetween(progress, outgoing_start_offset_,
                                      side * strip_->width()),
        0));
  }
}

void SpaceSlider::Stop() {
  animation_.Stop();
  is_prepared_ = false;
  pull_ = 0;
  SetOffset(0);
  slides_pins_ = false;
  if (views::View* const outgoing = outgoing_.view()) {
    strip_->RemoveChildViewT(outgoing);
  }
}

bool SpaceSlider::CanSlide() const {
  return spaces_ && SteadyAnimation::IsWanted() && strip_->IsDrawn() &&
         strip_->GetWidget()->IsVisible() &&
         browser_->GetTabStripModel()->delegate()->IsTabStripEditable();
}

std::vector<tabs::TabHandle> SpaceSlider::GetShownPins() const {
  std::vector<tabs::TabHandle> pins;
  for (tabs::TabInterface* tab : *browser_->GetTabStripModel()) {
    if (tab->IsPinned() && !TabSpaces::IsTabHidden(tab)) {
      pins.push_back(tab->GetHandle());
    }
  }
  return pins;
}

std::vector<views::View*> SpaceSlider::GetSlidingViews(bool with_pins) const {
  std::vector<views::View*> sliding;
  for (views::View* child : strip_->children()) {
    if (auto* const tab_strip = views::AsViewClass<TabStripView>(child)) {
      if (with_pins) {
        sliding.insert(sliding.begin(), tab_strip->pinned_tabs_scroll_view());
      }
      if (SpaceHeader* const header = SpaceHeader::FindIn(tab_strip)) {
        sliding.push_back(header);
      }
      sliding.push_back(tab_strip->unpinned_tabs_scroll_view());
    } else if (views::IsViewClass<VerticalTabStripBottomContainer>(child) ||
               child->GetProperty(kSlidesWithSpacesKey)) {
      sliding.push_back(child);
    }
  }
  return sliding;
}

void SpaceSlider::SetOffset(float offset) {
  // The rest of the window is next to it.
  if (strip_->layer()) {
    strip_->layer()->SetMasksToBounds(offset != 0);
  }
  for (views::View* view : GetSlidingViews(slides_pins_)) {
    view->SetTransform(gfx::Transform::MakeTranslation(offset, 0));
  }
}

}  // namespace munkin
