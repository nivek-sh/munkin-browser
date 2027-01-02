// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/bookmarks/bookmarks_auto_hide.h"

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/ui/munkin/bookmarks/window_bookmarks.h"
#include "chrome/browser/ui/views/bookmarks/bookmark_bar_view.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/helium/zen_mode_controller.h"
#include "ui/display/screen.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/controls/menu/menu_controller.h"
#include "ui/views/event_monitor.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

#if defined(USE_AURA)
#include "ui/aura/client/drag_drop_client.h"
#include "ui/aura/env.h"
#include "ui/aura/window.h"
#endif

namespace munkin {

namespace {

constexpr base::TimeDelta kCheckInterval = base::Milliseconds(100);
constexpr base::TimeDelta kLeaveDelay = base::Milliseconds(400);
// The bar is far from the button.
constexpr base::TimeDelta kArriveDelay = base::Seconds(2);
// It's easy to go a little too far.
constexpr int kLeeway = 8;

bool IsIn(const views::View* view, const gfx::Point& point_in_screen) {
  if (!view || !view->GetWidget() || !view->IsDrawn()) {
    return false;
  }
  gfx::Rect bounds = view->GetBoundsInScreen();
  if (bounds.IsEmpty()) {
    return false;
  }
  bounds.Outset(kLeeway);
  return bounds.Contains(point_in_screen);
}

}  // namespace

BookmarksAutoHide::BookmarksAutoHide(BrowserView* browser_view,
                                     const views::View* column,
                                     WindowBookmarks* bookmarks)
    : browser_view_(*browser_view), column_(*column), bookmarks_(*bookmarks) {}

BookmarksAutoHide::~BookmarksAutoHide() = default;

void BookmarksAutoHide::Update() {
  const bool is_open = bookmarks_->IsAutoHide() && bookmarks_->IsOpen();
  if (is_open && !event_monitor_ && browser_view_->GetWidget()) {
    event_monitor_ = views::EventMonitor::CreateWindowMonitor(
        this, browser_view_->GetWidget()->GetNativeWindow(),
        {ui::EventType::kMousePressed});
    has_been_in_bookmarks_ = false;
    outside_since_.reset();
    is_coming_from_tabs_ =
        IsInTabs(display::Screen::Get()->GetCursorScreenPoint());
    if (TabStripRegionView* const tabs = browser_view_->tab_strip_view();
        tabs && bookmarks_->IsInColumn()) {
      tab_strip_lock_ =
          tabs->GetExpandOnHoverLock(ExpandOnHoverLockType::kKeepCurrentState);
    }
  } else if (!is_open && event_monitor_) {
    event_monitor_.reset();
    tab_strip_lock_.reset();
  } else {
    return;
  }
  timer_.Start(
      FROM_HERE, kCheckInterval,
      base::BindRepeating(&BookmarksAutoHide::Check, base::Unretained(this)));
  browser_view_->zen_mode().OnBookmarksChanged();
}

void BookmarksAutoHide::OnEvent(const ui::Event& event) {
  const gfx::Point point = event_monitor_->GetLastMouseLocation();
  if (IsInBookmarks(point)) {
    return;
  }
  if (IsInTabs(point)) {
    // It may be the button. If it's a tab, the bookmarks aren't next.
    is_coming_from_tabs_ = false;
    has_been_in_bookmarks_ = true;
    return;
  }
  // Closing them deletes the monitor.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&BookmarksAutoHide::Close, weak_factory_.GetWeakPtr()));
}

void BookmarksAutoHide::Check() {
  if (!event_monitor_) {
    // The bar stays over the page until it's gone.
    BookmarkBarView* const bar = browser_view_->bookmark_bar();
    if (!bar || !bar->size_animation().is_animating()) {
      timer_.Stop();
      browser_view_->zen_mode().OnBookmarksChanged();
    }
    return;
  }
  if (browser_view_->IsFullscreen()) {
    Close();
    return;
  }

  const gfx::Point point = display::Screen::Get()->GetCursorScreenPoint();
  if (IsBusy()) {
    outside_since_.reset();
  } else if (IsInBookmarks(point)) {
    has_been_in_bookmarks_ = true;
    is_coming_from_tabs_ = false;
    outside_since_.reset();
  } else if (is_coming_from_tabs_ && IsInTabs(point)) {
    outside_since_.reset();
  } else if (is_coming_from_tabs_ || has_been_in_bookmarks_) {
    const base::TimeTicks now = base::TimeTicks::Now();
    if (!outside_since_) {
      outside_since_ = now;
    }
    if (now - *outside_since_ >=
        (has_been_in_bookmarks_ ? kLeaveDelay : kArriveDelay)) {
      Close();
    }
  }
}

void BookmarksAutoHide::Close() {
  if (event_monitor_) {
    bookmarks_->SetOpen(false);
  }
}

bool BookmarksAutoHide::IsBusy() const {
  if (views::MenuController::GetActiveInstance()) {
    return true;
  }
#if defined(USE_AURA)
  if (aura::Env::GetInstance()->IsMouseButtonDown()) {
    return true;
  }
  auto* const drag_drop_client = aura::client::GetDragDropClient(
      browser_view_->GetWidget()->GetNativeWindow()->GetRootWindow());
  return drag_drop_client && drag_drop_client->IsDragDropInProgress();
#else
  return false;
#endif
}

bool BookmarksAutoHide::IsInBookmarks(const gfx::Point& point_in_screen) const {
  return bookmarks_->IsInColumn()
             ? IsIn(&column_.get(), point_in_screen)
             : IsIn(browser_view_->bookmark_bar(), point_in_screen);
}

bool BookmarksAutoHide::IsInTabs(const gfx::Point& point_in_screen) const {
  return IsIn(browser_view_->tab_strip_view(), point_in_screen);
}

}  // namespace munkin
