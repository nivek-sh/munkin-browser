// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_GLANCE_LINK_CLICKS_H_
#define CHROME_BROWSER_UI_MUNKIN_GLANCE_LINK_CLICKS_H_

#include <memory>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "ui/aura/window.h"
#include "ui/aura/window_observer.h"
#include "ui/events/event_handler.h"
#include "url/gurl.h"

namespace content {
class WebContents;
}  // namespace content

namespace munkin {

class WindowGlances;

// Opens in a glance the links that are clicked with Alt in the pages of a
// window. The renderer would download them, so the clicks don't reach it.
class LinkClicks : public ui::EventHandler, public aura::WindowObserver {
 public:
  LinkClicks(aura::Window* window, WindowGlances* glances);
  LinkClicks(const LinkClicks&) = delete;
  LinkClicks& operator=(const LinkClicks&) = delete;
  ~LinkClicks() override;

  // ui::EventHandler:
  void OnMouseEvent(ui::MouseEvent* event) override;

  // aura::WindowObserver:
  void OnWindowDestroying(aura::Window* window) override;

 private:
  struct Press;

  // Returns the press that `event` starts, or null if it isn't for a link.
  std::unique_ptr<Press> StartPress(const ui::MouseEvent& event) const;

  const raw_ref<WindowGlances> glances_;

  // The one whose release opens the link.
  std::unique_ptr<Press> press_;

  base::ScopedObservation<aura::Window, aura::WindowObserver> observation_{
      this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_GLANCE_LINK_CLICKS_H_
