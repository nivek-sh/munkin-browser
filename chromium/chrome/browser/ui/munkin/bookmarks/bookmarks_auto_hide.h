// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_AUTO_HIDE_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_AUTO_HIDE_H_

#include <memory>
#include <optional>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "ui/events/event_observer.h"

class BrowserView;
class ExpandOnHoverLock;

namespace gfx {
class Point;
}  // namespace gfx

namespace views {
class EventMonitor;
class View;
}  // namespace views

namespace munkin {

class WindowBookmarks;

// Closes the bookmarks that hide on their own once the mouse leaves them, or
// with a click somewhere else. The ones that the keyboard has opened wait for
// the mouse to get to them.
class BookmarksAutoHide : public ui::EventObserver {
 public:
  // `column` is the one that has the bookmarks when they aren't in the bar.
  BookmarksAutoHide(BrowserView* browser_view,
                    const views::View* column,
                    WindowBookmarks* bookmarks);
  BookmarksAutoHide(const BookmarksAutoHide&) = delete;
  BookmarksAutoHide& operator=(const BookmarksAutoHide&) = delete;
  ~BookmarksAutoHide() override;

  // Has to be called every time that they change.
  void Update();

 private:
  // ui::EventObserver:
  void OnEvent(const ui::Event& event) override;

  void Check();
  void Close();
  // Whether there's a menu, or something is being dragged.
  bool IsBusy() const;
  bool IsInBookmarks(const gfx::Point& point_in_screen) const;
  bool IsInTabs(const gfx::Point& point_in_screen) const;

  const raw_ref<BrowserView> browser_view_;
  const raw_ref<const views::View> column_;
  const raw_ref<WindowBookmarks> bookmarks_;

  // Only while they're open.
  std::unique_ptr<views::EventMonitor> event_monitor_;
  // The column is next to the tabs, so they stay as wide as they are.
  std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;
  // The mouse is on its way from the button, which is in the tabs.
  bool is_coming_from_tabs_ = false;
  bool has_been_in_bookmarks_ = false;
  std::optional<base::TimeTicks> outside_since_;
  // It's easier than knowing of every menu and every drag that ends.
  base::RepeatingTimer timer_;
  base::WeakPtrFactory<BookmarksAutoHide> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOKMARKS_BOOKMARKS_AUTO_HIDE_H_
