// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_TAB_ARCHIVE_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_TAB_ARCHIVE_H_

#include <memory>
#include <string>
#include <vector>

#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;

namespace content {
class BrowserContext;
}  // namespace content

namespace ui {
class SimpleMenuModel;
}  // namespace ui

namespace munkin {

// What the rest of the code needs from the archive of a profile. It depends on
// little, so that the tab strip model can depend on it. Incognito and guest
// profiles don't have an archive.
class TabArchive {
 public:
  virtual ~TabArchive();

  // Returns whether `tabs` can be archived. Pinned tabs can't.
  static bool CanArchive(const std::vector<tabs::TabHandle>& tabs);

  // Archives `tabs` because someone asks for it, even if they're in use.
  static void Archive(const std::vector<tabs::TabHandle>& tabs);

  // Returns the menu with what's archived in `space`, or null if there's
  // nothing.
  static std::unique_ptr<ui::SimpleMenuModel> CreateMenu(
      BrowserWindowInterface* browser,
      const std::string& space);

 protected:
  // Makes these functions use this one for `profile`, or none.
  void Attach(content::BrowserContext* profile);
  static void Detach(content::BrowserContext* profile);

  virtual bool CanPut(const std::vector<tabs::TabHandle>& tabs) const = 0;
  virtual void Put(const std::vector<tabs::TabHandle>& tabs) = 0;
  virtual std::unique_ptr<ui::SimpleMenuModel> CreateMenuFor(
      BrowserWindowInterface* browser,
      const std::string& space) = 0;

 private:
  static TabArchive* From(content::BrowserContext* profile);
  static TabArchive* From(const std::vector<tabs::TabHandle>& tabs);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_TAB_ARCHIVE_H_
