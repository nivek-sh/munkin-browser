// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_START_WINDOW_START_H_
#define CHROME_BROWSER_UI_MUNKIN_START_WINDOW_START_H_

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserView;
class BrowserWindowInterface;

namespace munkin {

// Takes care of the start tab of a window: it isn't in the list, the window
// shows through it, and it closes when there's something else to show.
class WindowStart : public TabStripModelObserver,
                    public content::WebContentsObserver {
 public:
  DECLARE_USER_DATA(WindowStart);

  WindowStart(BrowserView* browser_view, BrowserWindowInterface* browser);
  WindowStart(const WindowStart&) = delete;
  WindowStart& operator=(const WindowStart&) = delete;
  ~WindowStart() override;

  static void AddTo(BrowserView* browser_view, BrowserWindowInterface* browser);
  // Returns null if `browser` can't have one.
  static WindowStart* From(BrowserWindowInterface* browser);

  // The active tab, that is empty, has asked for the search. It doesn't open
  // now, because whoever opens a tab may then activate the window, and that
  // would close it.
  void OnSearchNeeded();

  // The search opened, by itself or not.
  void OnSearchShown();

  // The search closed without choosing anything. A start tab that isn't the
  // only thing that there is goes with it.
  void OnSearchDismissed();

 private:
  // TabStripModelObserver:
  void OnTabStripModelChanged(
      TabStripModel* tab_strip_model,
      const TabStripModelChange& change,
      const TabStripSelectionChange& selection) override;
  void OnSplitTabChanged(const SplitTabChange& change) override;
  void TabGroupedStateChanged(TabStripModel* tab_strip_model,
                              std::optional<tab_groups::TabGroupId> old_group,
                              std::optional<tab_groups::TabGroupId> new_group,
                              tabs::TabInterface* tab,
                              int index) override;

  // content::WebContentsObserver:
  void DidStartNavigation(content::NavigationHandle* navigation) override;
  void DidFinishNavigation(content::NavigationHandle* navigation) override;

  void OnBecameActive(BrowserWindowInterface* browser);
  void OfferSearch(bool is_needed);
  void Update();
  void UpdateSoon();
  void CloseIfDismissed();
  // Closes `handle` if nobody has used it and there are others.
  void CloseIfLeft(tabs::TabHandle handle);

  const raw_ref<BrowserView> browser_view_;
  const raw_ref<BrowserWindowInterface> browser_;
  // The start tab that it has now, or null.
  tabs::TabHandle start_tab_ = tabs::TabHandle::Null();
  // The last tab over which the search has opened.
  tabs::TabHandle offered_tab_ = tabs::TabHandle::Null();
  PrefChangeRegistrar pref_registrar_;
  base::CallbackListSubscription active_subscription_;
  ui::ScopedUnownedUserData<WindowStart> scoped_unowned_user_data_;
  base::WeakPtrFactory<WindowStart> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_START_WINDOW_START_H_
