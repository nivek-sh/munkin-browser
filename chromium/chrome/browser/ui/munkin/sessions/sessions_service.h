// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_SERVICE_H_
#define CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_SERVICE_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/callback_list.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/scoped_observation.h"
#include "base/threading/sequence_bound.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_collection_observer.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/munkin/sessions/session_store.h"
#include "chrome/browser/ui/tabs/tab_strip_model_observer.h"
#include "components/history/core/browser/history_service.h"
#include "components/history/core/browser/history_service_observer.h"
#include "components/keyed_service/core/keyed_service.h"

class BrowserWindowInterface;
class Profile;

namespace munkin {

// Saves the sessions of a profile, and opens them again. Chromium keeps only
// one, which is lost if its file is. This saves the ones that someone gives a
// name, and makes a copy of what's open every few minutes.
class SessionsService : public KeyedService,
                        public BrowserCollectionObserver,
                        public TabStripModelObserver,
                        public history::HistoryServiceObserver {
 public:
  // Gets whether it worked.
  using DoneCallback = base::OnceCallback<void(bool)>;

  explicit SessionsService(Profile* profile);
  SessionsService(const SessionsService&) = delete;
  SessionsService& operator=(const SessionsService&) = delete;
  ~SessionsService() override;

  // The ones with a name, and then the automatic copies, from the newest.
  const std::vector<SessionInfo>& sessions() const { return sessions_; }

  bool AreCopiesOn() const;
  void SetCopiesOn(bool on);

  // These save all the windows, or only `window` if there's one.
  void Save(const std::u16string& name,
            BrowserWindowInterface* window,
            DoneCallback done);
  void Replace(const base::FilePath& path, DoneCallback done);

  void Rename(const base::FilePath& path,
              const std::u16string& name,
              DoneCallback done);
  void Delete(const base::FilePath& path, DoneCallback done);
  void Export(const base::FilePath& path,
              const base::FilePath& target,
              DoneCallback done);
  void Import(const base::FilePath& source,
              base::OnceCallback<void(std::optional<SessionInfo>)> done);

  // Deletes the automatic copies.
  void DeleteCopies();

  // Opens the windows of the session next to the ones that are open. If there's
  // only a window with nothing in it, they take its place.
  void Open(const base::FilePath& path, DoneCallback done);

  base::WeakPtr<SessionsService> GetWeakPtr();

  // KeyedService:
  void Shutdown() override;

 private:
  // BrowserCollectionObserver:
  void OnBrowserCreated(BrowserWindowInterface* browser) override;
  void OnBrowserClosed(BrowserWindowInterface* browser) override;

  // TabStripModelObserver:
  void WillCloseAllTabs(TabStripModel* tab_strip_model) override;

  // history::HistoryServiceObserver:
  void OnHistoryDeletions(history::HistoryService* history_service,
                          const history::DeletionInfo& deletion_info) override;

  // Gets whether all the windows are closing, or they no longer are.
  void OnClosingAllBrowsers(bool closing);

  void SaveCopy();
  void OnRead(DoneCallback done, std::optional<SavedSession> session);
  void OnWritten(DoneCallback done, bool success);
  void Refresh();
  void OnListed(std::vector<SessionInfo> sessions);

  void OnSessionRestored(Profile* profile, int tabs);
  // Offers the last copy if Chromium had to restore its session, but it was
  // lost. It's not the same as having closed all the tabs.
  void OnLastSessionChecked(bool is_lost);

  const raw_ref<Profile> profile_;
  base::SequenceBound<SessionStore> store_;
  std::vector<SessionInfo> sessions_;

  // The windows that close along with all the others don't need a copy each,
  // which would have fewer tabs than the last one.
  bool closing_all_browsers_ = false;

  base::RepeatingTimer copy_timer_;
  base::CallbackListSubscription closing_subscription_;
  base::CallbackListSubscription restored_subscription_;
  base::ScopedObservation<ProfileBrowserCollection, BrowserCollectionObserver>
      browser_collection_observation_{this};
  base::ScopedObservation<history::HistoryService,
                          history::HistoryServiceObserver>
      history_observation_{this};
  base::WeakPtrFactory<SessionsService> weak_factory_{this};
};

class SessionsServiceFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles, and when sessions are off.
  static SessionsService* GetForProfile(Profile* profile);
  static SessionsServiceFactory* GetInstance();

 private:
  friend class base::NoDestructor<SessionsServiceFactory>;
  SessionsServiceFactory();
  ~SessionsServiceFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
  bool ServiceIsCreatedWithBrowserContext() const override;
  bool ServiceIsNULLWhileTesting() const override;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SESSIONS_SESSIONS_SERVICE_H_
