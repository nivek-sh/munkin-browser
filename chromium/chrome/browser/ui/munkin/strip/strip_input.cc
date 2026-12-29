// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strip_input.h"

#include <cmath>
#include <cstdlib>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/rtl.h"
#include "base/task/sequenced_task_runner.h"
#include "build/build_config.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/events/event_target.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/views/view.h"

namespace munkin {

namespace {

// Nothing says when the fingers leave the touchpad.
constexpr base::TimeDelta kTurnTimeout = base::Milliseconds(300);

}  // namespace

StripInput::StripInput(
    aura::Window* window,
    const views::View& area,
    base::RepeatingCallback<void(bool forward)> moved_callback,
    base::RepeatingClosure pressed_callback)
    : area_(area),
      moved_callback_(std::move(moved_callback)),
      pressed_callback_(std::move(pressed_callback)) {
  observation_.Observe(window);
  window->AddPreTargetHandler(this);
}

StripInput::~StripInput() {
  if (observation_.IsObserving()) {
    observation_.GetSource()->RemovePreTargetHandler(this);
  }
}

void StripInput::SetIsEnabled(bool is_enabled) {
  is_enabled_ = is_enabled;
  if (!is_enabled) {
    is_pressed_ = false;
    turned_ = 0;
  }
}

void StripInput::OnMouseEvent(ui::MouseEvent* event) {
  if (!is_enabled_) {
    return;
  }
  constexpr int kModifiers = ui::EF_ALT_DOWN | ui::EF_ALTGR_DOWN |
                             ui::EF_CONTROL_DOWN | ui::EF_SHIFT_DOWN |
                             ui::EF_COMMAND_DOWN;
  switch (event->type()) {
    case ui::EventType::kMousePressed:
      SetIsPressed(IsInArea(*event));
      break;

    case ui::EventType::kMouseReleased:
    case ui::EventType::kMouseCaptureChanged:
      SetIsPressed(false);
      break;

    case ui::EventType::kMousewheel: {
      if ((event->flags() & kModifiers) != ui::EF_ALT_DOWN ||
          !IsInArea(*event)) {
        break;
      }
      has_used_alt_ = true;
      const ui::MouseWheelEvent& wheel = *event->AsMouseWheelEvent();
      int x_offset = wheel.x_offset();
#if BUILDFLAG(IS_WIN)
      // Windows has it the other way around.
      x_offset = -x_offset;
#endif
      if (base::i18n::IsRTL()) {
        x_offset = -x_offset;
      }
      Turn(std::abs(x_offset) > std::abs(wheel.y_offset()) ? x_offset
                                                           : wheel.y_offset(),
           event->time_stamp());
      event->SetHandled();
      event->StopPropagation();
      break;
    }

    default:
      break;
  }
}

void StripInput::OnKeyEvent(ui::KeyEvent* event) {
  const bool is_alt =
      event->key_code() == ui::VKEY_MENU || event->key_code() == ui::VKEY_LMENU;
  if (!is_alt || (event->type() == ui::EventType::kKeyPressed &&
                  (event->flags() & ui::EF_IS_REPEAT))) {
    return;
  }
  // Letting go of it would take the focus from the page to the app menu.
  if (std::exchange(has_used_alt_, false) &&
      event->type() == ui::EventType::kKeyReleased) {
    event->SetHandled();
    event->StopPropagation();
  }
}

void StripInput::OnWindowDestroying(aura::Window* window) {
  window->RemovePreTargetHandler(this);
  observation_.Reset();
}

bool StripInput::IsInArea(const ui::LocatedEvent& event) const {
  if (!event.target() || !area_->GetWidget() || !area_->IsDrawn()) {
    return false;
  }
  return area_->GetBoundsInScreen().Contains(
      gfx::ToFlooredPoint(event.target()->GetScreenLocationF(event)));
}

void StripInput::SetIsPressed(bool is_pressed) {
  if (is_pressed_ == is_pressed) {
    return;
  }
  is_pressed_ = is_pressed;
  if (is_pressed) {
    pressed_callback_.Run();
    return;
  }
  // The page has to get the event before anything moves.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<StripInput> input) {
                       if (input) {
                         input->pressed_callback_.Run();
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

void StripInput::Turn(int offset, base::TimeTicks time) {
  if (time - last_turn_ > kTurnTimeout || (turned_ > 0) != (offset > 0)) {
    turned_ = 0;
  }
  last_turn_ = time;
  turned_ += offset;
  if (std::abs(turned_) < ui::MouseWheelEvent::kWheelDelta) {
    return;
  }
  const bool forward = turned_ < 0;
  turned_ = 0;
  // Another tab can't be shown while this one is getting an event.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<StripInput> input, bool forward) {
                       if (input) {
                         input->moved_callback_.Run(forward);
                       }
                     },
                     weak_factory_.GetWeakPtr(), forward));
}

}  // namespace munkin
