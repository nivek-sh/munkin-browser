// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/glance/link_clicks.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/munkin/glance/window_glances.h"
#include "content/public/browser/web_contents.h"
#include "ui/aura/window_delegate.h"
#include "ui/aura/window_tracker.h"
#include "ui/base/cursor/cursor.h"
#include "ui/base/cursor/mojom/cursor_type.mojom-shared.h"
#include "ui/events/event.h"
#include "ui/events/event_constants.h"
#include "ui/views/view.h"

namespace munkin {

struct LinkClicks::Press {
  Press(base::WeakPtr<content::WebContents> contents,
        const GURL& url,
        aura::Window* window,
        const ui::MouseEvent& event)
      : contents(std::move(contents)), url(url), event(event) {
    windows.Add(window);
  }

  base::WeakPtr<content::WebContents> contents;
  const GURL url;
  // The only one is the window that has been pressed, while it exists.
  aura::WindowTracker windows;
  ui::MouseEvent event;
};

LinkClicks::LinkClicks(aura::Window* window, WindowGlances* glances)
    : glances_(*glances) {
  observation_.Observe(window);
  window->AddPreTargetHandler(this);
}

LinkClicks::~LinkClicks() {
  if (observation_.IsObserving()) {
    observation_.GetSource()->RemovePreTargetHandler(this);
  }
}

void LinkClicks::OnMouseEvent(ui::MouseEvent* event) {
  switch (event->type()) {
    case ui::EventType::kMousePressed:
      press_ = StartPress(*event);
      if (press_) {
        event->SetHandled();
      }
      break;

    case ui::EventType::kMouseDragged:
      if (!press_) {
        break;
      }
      if (!views::View::ExceededDragThreshold(event->root_location() -
                                              press_->event.root_location())) {
        event->SetHandled();
        break;
      }
      // It's to select the text of the link, so the page gets it all.
      if (const std::unique_ptr<Press> press = std::move(press_);
          !press->windows.windows().empty()) {
        aura::Window* const window = press->windows.windows().front();
        ui::Event::DispatcherApi(&press->event).set_target(window);
        window->delegate()->OnMouseEvent(&press->event);
      }
      break;

    case ui::EventType::kMouseReleased:
      if (const std::unique_ptr<Press> press = std::move(press_)) {
        event->SetHandled();
        // Another tab can't be shown while this one is getting an event.
        base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
            FROM_HERE,
            base::BindOnce(
                [](base::WeakPtr<WindowGlances> glances,
                   base::WeakPtr<content::WebContents> contents,
                   const GURL& url) {
                  if (glances && contents) {
                    glances->OpenLink(contents.get(), url);
                  }
                },
                glances_->GetWeakPtr(), press->contents, press->url));
      }
      break;

    case ui::EventType::kMouseCaptureChanged:
      press_.reset();
      break;

    default:
      break;
  }
}

void LinkClicks::OnWindowDestroying(aura::Window* window) {
  press_.reset();
  window->RemovePreTargetHandler(this);
  observation_.Reset();
}

std::unique_ptr<LinkClicks::Press> LinkClicks::StartPress(
    const ui::MouseEvent& event) const {
  constexpr int kModifiers = ui::EF_ALT_DOWN | ui::EF_ALTGR_DOWN |
                             ui::EF_CONTROL_DOWN | ui::EF_SHIFT_DOWN |
                             ui::EF_COMMAND_DOWN;
  content::WebContents* const contents = glances_->GetHoveredContents();
  auto* const window = static_cast<aura::Window*>(event.target());
  if (!event.IsOnlyLeftMouseButton() ||
      (event.flags() & kModifiers) != ui::EF_ALT_DOWN || !contents || !window ||
      !window->delegate() || !contents->GetNativeView()->Contains(window) ||
      !glances_->IsEnabled()) {
    return nullptr;
  }
  // The link that has the focus also counts as the one under the mouse when
  // there's none, but then the cursor isn't the one of the links.
  const ui::mojom::CursorType cursor =
      window->GetCursor(event.location()).type();
  const GURL url = glances_->GetHoveredLink(contents);
  if (!url.SchemeIsHTTPOrHTTPS() ||
      (cursor != ui::mojom::CursorType::kHand &&
       cursor != ui::mojom::CursorType::kCustom)) {
    return nullptr;
  }
  return std::make_unique<Press>(contents->GetWeakPtr(), url, window, event);
}

}  // namespace munkin
