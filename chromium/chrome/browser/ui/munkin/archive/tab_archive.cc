// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/tab_archive.h"

#include "base/memory/raw_ptr.h"
#include "base/supports_user_data.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"
#include "ui/menus/simple_menu_model.h"

namespace munkin {

namespace {

const int kUserDataKey = 0;

struct AttachedArchive : public base::SupportsUserData::Data {
  explicit AttachedArchive(TabArchive* archive) : archive(archive) {}

  const raw_ptr<TabArchive> archive;
};

}  // namespace

TabArchive::~TabArchive() = default;

// static
bool TabArchive::CanArchive(const std::vector<tabs::TabHandle>& tabs) {
  const TabArchive* const archive = From(tabs);
  return archive && archive->CanPut(tabs);
}

// static
void TabArchive::Archive(const std::vector<tabs::TabHandle>& tabs) {
  if (TabArchive* const archive = From(tabs)) {
    archive->Put(tabs);
  }
}

// static
std::unique_ptr<ui::SimpleMenuModel> TabArchive::CreateMenu(
    BrowserWindowInterface* browser,
    const std::string& space) {
  TabArchive* const archive = From(browser->GetProfile());
  return archive ? archive->CreateMenuFor(browser, space) : nullptr;
}

void TabArchive::Attach(content::BrowserContext* profile) {
  profile->SetUserData(&kUserDataKey, std::make_unique<AttachedArchive>(this));
}

// static
void TabArchive::Detach(content::BrowserContext* profile) {
  profile->RemoveUserData(&kUserDataKey);
}

// static
TabArchive* TabArchive::From(content::BrowserContext* profile) {
  const auto* const attached =
      static_cast<AttachedArchive*>(profile->GetUserData(&kUserDataKey));
  return attached ? attached->archive : nullptr;
}

// static
TabArchive* TabArchive::From(const std::vector<tabs::TabHandle>& tabs) {
  tabs::TabInterface* const tab = tabs.empty() ? nullptr : tabs.front().Get();
  return tab && tab->GetContents()
             ? From(tab->GetContents()->GetBrowserContext())
             : nullptr;
}

}  // namespace munkin
