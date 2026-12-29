// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SESSIONS_SAVED_SESSION_H_
#define CHROME_BROWSER_UI_MUNKIN_SESSIONS_SAVED_SESSION_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/time/time.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "components/split_tabs/split_tab_id.h"
#include "components/split_tabs/split_tab_visual_data.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "ui/gfx/geometry/rect.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class Profile;

namespace base {
class DictValue;
}  // namespace base

namespace sessions {
struct SessionWindow;
}  // namespace sessions

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

struct SavedPage {
  GURL url;
  std::u16string title;
  // What Chromium's session has of the page, like what was typed in it, as it
  // writes it. It's empty if it came from outside, and then the page is loaded
  // from its address. Only the UI thread can read and write it.
  std::string state;
};

struct SavedTab {
  SavedTab();
  SavedTab(SavedTab&&);
  SavedTab& operator=(SavedTab&&);
  ~SavedTab();

  // At least one, except while it's being filled in.
  std::vector<SavedPage> pages;
  // The position of the one that it shows.
  size_t page = 0;
  bool pinned = false;
  std::optional<tab_groups::TabGroupId> group;
  std::optional<split_tabs::SplitTabId> split;
  // What Helium and the spaces keep with each tab in Chromium's session.
  std::map<std::string, std::string> extra_data;
};

struct SavedWindow {
  SavedWindow();
  SavedWindow(SavedWindow&&);
  SavedWindow& operator=(SavedWindow&&);
  ~SavedWindow();

  std::vector<SavedTab> tabs;
  // The position of the active one.
  size_t active_tab = 0;
  gfx::Rect bounds;
  bool maximized = false;
  std::map<tab_groups::TabGroupId, tab_groups::TabGroupVisualData> groups;
  std::map<split_tabs::SplitTabId, split_tabs::SplitTabVisualData> splits;
};

// The windows of a session, with their tabs, and what's needed to open them
// again, even in another installation. Chromium has structs like these, but
// they only work on the UI thread.
struct SavedSession {
  SavedSession();
  SavedSession(SavedSession&&);
  SavedSession& operator=(SavedSession&&);
  ~SavedSession();

  int GetTabCount() const;

  // These are empty if it was saved automatically.
  std::u16string name;
  base::Time time;

  // The spaces that its tabs are in.
  std::vector<Space> spaces;
  // From the one that was used the longest ago to the active one.
  std::vector<SavedWindow> windows;
};

// Returns what's open in the normal windows of `profile`, or only in `window`
// if there's one.
SavedSession CaptureSession(Profile* profile, BrowserWindowInterface* window);

// Returns some of the tabs that `browser` has, with their groups and splits.
// The ones without a page to go back to are left out.
SavedWindow CaptureTabs(BrowserWindowInterface* browser,
                        const std::vector<tabs::TabInterface*>& tabs);

// Returns the window as SessionRestore expects it. It has to be called on the
// UI thread, like CaptureSession().
std::unique_ptr<sessions::SessionWindow> ToSessionWindow(
    const SavedWindow& window);

// The pages that were in a container that has since been deleted open without
// one, rather than in one that isn't in any list.
void LeaveMissingContainers(sessions::SessionWindow& window, Profile* profile);

// Who a file is for. The ones that leave the profile don't have what was typed
// in the pages, nor anything that only makes sense in it. What comes from
// outside isn't trusted, so all of that is ignored if it's there, and only web
// pages are opened.
enum class SessionFileUse { kProfile, kOutside };

// These can be called on any sequence.
base::DictValue WindowToValue(const SavedWindow& window, SessionFileUse use);
std::optional<SavedWindow> WindowFromValue(const base::DictValue& value,
                                           SessionFileUse use);
std::string SessionToJson(const SavedSession& session, SessionFileUse use);
std::optional<SavedSession> SessionFromJson(std::string_view json,
                                            SessionFileUse use);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SESSIONS_SAVED_SESSION_H_
