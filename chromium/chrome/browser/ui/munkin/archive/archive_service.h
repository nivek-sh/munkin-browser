// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SERVICE_H_
#define CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SERVICE_H_

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/threading/sequence_bound.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/ui/munkin/archive/archive_store.h"
#include "chrome/browser/ui/munkin/archive/tab_archive.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/tabs/public/tab_interface.h"

class BrowserWindowInterface;
class Profile;

namespace content {
class WebContents;
}  // namespace content

namespace munkin {

// The tabs of a profile that have been put away. The ones that nobody uses go
// there by themselves after some days, and stay until someone opens or deletes
// them. Groups and split views go together.
class ArchiveService : public KeyedService, public TabArchive {
 public:
  explicit ArchiveService(Profile* profile);
  ArchiveService(const ArchiveService&) = delete;
  ArchiveService& operator=(const ArchiveService&) = delete;
  ~ArchiveService() override;

  // Returns what's archived in `space`, or in any if it's empty, from the
  // newest. They're only valid until something changes.
  std::vector<const ArchivedItem*> GetItems(const std::string& space) const;

  enum class Show { kNow, kInBackground };
  // Takes the item with this id out of the archive and opens it in `browser`,
  // in the space where it was.
  void Open(const std::string& id, BrowserWindowInterface* browser, Show show);

  void Delete(const std::string& id);
  void DeleteAll(const std::string& space);

  // Runs `callback` when the archive changes, and from time to time, because
  // what's in it gets old.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  base::WeakPtr<ArchiveService> GetWeakPtr();

  // KeyedService:
  void Shutdown() override;

 private:
  class ClosingTab;
  // Tabs that are archived together.
  using Unit = std::vector<tabs::TabInterface*>;

  // TabArchive:
  bool CanPut(const std::vector<tabs::TabHandle>& tabs) const override;
  void Put(const std::vector<tabs::TabHandle>& tabs) override;
  std::unique_ptr<ui::SimpleMenuModel> CreateMenuFor(
      BrowserWindowInterface* browser,
      const std::string& space) override;

  // Returns how long tabs can go unused, or zero if they're not archived.
  base::TimeDelta GetLimit() const;

  void ArchiveUnused();
  bool IsUnused(tabs::TabInterface* tab, base::TimeDelta limit) const;
  base::Time GetLastUsed(tabs::TabInterface* tab) const;

  // Remembers which tabs are shown now, and that the browser is running.
  void NoteUse();

  enum class Reason { kUnused, kAsked };
  // Archives `unit`, which is from `browser`. Its tabs are only closed once
  // they're on the disk.
  void PutUnit(BrowserWindowInterface* browser,
               const Unit& unit,
               Reason reason);
  void OnWritten(ArchivedItem item,
                 const std::vector<tabs::TabHandle>& tabs,
                 Reason reason,
                 bool success);
  void CloseTabs(const std::string& id,
                 const std::vector<tabs::TabHandle>& tabs,
                 Reason reason);
  // `kept` is whether the page has asked not to be closed, and someone has
  // agreed.
  void OnTabClosed(ClosingTab* tab, const std::string& id, bool kept);

  void OnRead(base::WeakPtr<BrowserWindowInterface> browser,
              ArchivedItem item,
              Show show,
              std::optional<SavedWindow> window);
  void OpenTabs(BrowserWindowInterface* browser,
                const ArchivedItem& item,
                const SavedWindow& window,
                Show show);

  // Deletes the files of what has been opened, once Chromium's session has had
  // time to write the tabs.
  void DeleteOpened();

  void OnListed(std::vector<ArchivedItem> items);
  void OnSpaceRemoved(const std::string& space, const std::string& heir);
  void AddItem(ArchivedItem item);

  const raw_ref<Profile> profile_;
  base::SequenceBound<ArchiveStore> store_;
  // From the newest.
  std::vector<ArchivedItem> items_;
  // What has been opened and still has a file.
  std::vector<std::string> opened_;
  // The tabs that are being written.
  std::set<tabs::TabHandle> pending_;
  std::vector<std::unique_ptr<ClosingTab>> closing_;
  // When the tabs that have been shown since the browser started were last
  // seen.
  std::map<tabs::TabHandle, base::Time> last_seen_;

  base::RepeatingTimer check_timer_;
  base::OneShotTimer delete_timer_;
  base::CallbackListSubscription space_subscription_;
  base::RepeatingClosureList changed_callbacks_;
  base::WeakPtrFactory<ArchiveService> weak_factory_{this};
};

class ArchiveServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles, and when the archive is off.
  static ArchiveService* GetForProfile(Profile* profile);
  static ArchiveServiceFactory* GetInstance();

 private:
  friend class base::NoDestructor<ArchiveServiceFactory>;
  ArchiveServiceFactory();
  ~ArchiveServiceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_ARCHIVE_ARCHIVE_SERVICE_H_
