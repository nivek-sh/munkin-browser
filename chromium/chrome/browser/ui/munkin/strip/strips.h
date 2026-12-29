// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_STRIP_STRIPS_H_
#define CHROME_BROWSER_UI_MUNKIN_STRIP_STRIPS_H_

#include <optional>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "components/tab_groups/tab_group_id.h"
#include "ui/base/unowned_user_data/scoped_unowned_user_data.h"

class BrowserWindowInterface;
class TabStripModel;

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

// What Chromium's code needs from the strips of a window. The pages of a folder
// that's shown as a strip are side by side, and the window shows two halves or
// a whole one of them at a time, as in strip_layout.h. Popups and apps don't
// have strips.
class Strips {
 public:
  DECLARE_USER_DATA(Strips);

  // A page that the window shows, which starts `start` halves after the view.
  struct PageInView {
    raw_ptr<tabs::TabInterface> tab;
    int start = 0;
    bool is_whole = false;
  };

  virtual ~Strips() = default;

  // Returns whether the folders of `browser` can be shown so.
  static bool AreEnabled(BrowserWindowInterface* browser);

  // Shows `group` as a strip, or stops doing it.
  static void Toggle(BrowserWindowInterface* browser,
                     const tab_groups::TabGroupId& group);

  // Returns whether the page of `tab` can go beside another one in a strip,
  // instead of in Chromium's split view. Pinned tabs can't be in folders.
  static bool CanPutTogether(const tabs::TabInterface* tab);
  // Puts the tabs at `indices` side by side in a strip, or the only one of them
  // beside the active tab. Returns false without doing it if they can't.
  static bool PutTogether(TabStripModel* model,
                          const std::vector<int>& indices);

  // Returns whether the page of `tab` is shown along with the active one.
  static bool IsInView(const tabs::TabInterface* tab);
  // Returns the pages that are behind the glance of the active tab, if it's
  // over one in a strip.
  static std::vector<PageInView> GetBehindGlance(
      BrowserWindowInterface* browser);

  // Takes the page of `tab`, which is going to sleep, out of its strip until
  // it's activated. If it's the active one, another one takes its place, unless
  // there are no more. Returns whether there was one.
  static bool TakeOut(tabs::TabInterface* tab);

  // Returns the text of the menu item that makes the page of `tab` take the
  // whole view or a half. There's no value if it isn't in a strip.
  static std::optional<int> GetSizeLabel(const tabs::TabInterface* tab);
  static void ToggleSize(tabs::TabInterface* tab);

  // Runs a command from strip_commands.h.
  static void RunCommand(BrowserWindowInterface* browser, int command_id);

 protected:
  virtual bool IsEnabled() const = 0;
  virtual void ToggleStrip(const tab_groups::TabGroupId& group) = 0;
  virtual bool PutSideBySide(std::vector<int> indices) = 0;
  virtual bool IsTabInView(const tabs::TabInterface* tab) const = 0;
  virtual std::vector<PageInView> GetPagesBehind() const = 0;
  virtual bool TakeTabOut(tabs::TabInterface* tab) = 0;
  virtual void SetWhole(tabs::TabInterface* tab, bool is_whole) = 0;
  virtual void Run(int command_id) = 0;

 private:
  static Strips* From(const tabs::TabInterface* tab);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_STRIP_STRIPS_H_
