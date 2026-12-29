// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_FOLDERS_TAB_SLEEP_H_
#define CHROME_BROWSER_UI_MUNKIN_FOLDERS_TAB_SLEEP_H_

#include <vector>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;

namespace content {
class WebContents;
}  // namespace content

namespace munkin {

// Puts tabs to sleep: they stay where they are, without their page in memory
// until they're activated. Helium does the same with its pinned tabs.
class TabSleep {
 public:
  explicit TabSleep(BrowserWindowInterface* browser);
  TabSleep(const TabSleep&) = delete;
  TabSleep& operator=(const TabSleep&) = delete;
  ~TabSleep();

  // Returns whether `contents` has nothing in memory.
  static bool IsAsleep(content::WebContents* contents);

  // Puts `tabs` to sleep, unless their pages ask the user and they choose to
  // stay. If the active tab is among them, another one takes its place.
  void Sleep(const std::vector<tabs::TabInterface*>& tabs);

  // Called when the beforeunload handlers of `tab` are done. Returns whether
  // they ran because of this.
  bool OnBeforeUnloadFired(tabs::TabInterface* tab,
                           bool proceed,
                           bool closing_window);

 private:
  // Returns whether there's something to put to sleep in `tab`.
  bool IsAwake(const tabs::TabInterface* tab) const;

  // Runs the beforeunload handlers of `tab`, if it has them.
  void Request(tabs::TabHandle tab);
  void SleepNow(tabs::TabHandle tab);

  const raw_ref<BrowserWindowInterface> browser_;
  base::WeakPtrFactory<TabSleep> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_FOLDERS_TAB_SLEEP_H_
