// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/sessions/sessions_service.h"

#include <algorithm>
#include <limits>
#include <set>
#include <string_view>
#include <utility>

#include "base/feature_list.h"
#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/metrics/field_trial_params.h"
#include "base/pickle.h"
#include "base/process/process.h"
#include "base/strings/strcat.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/lifetime/application_lifetime_desktop.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/ui/browser_manager_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/punku/sessions/session_dialogs.h"
#include "chrome/browser/ui/punku/spaces/spaces_service.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/common/webui_url_constants.h"
#include "components/history/core/browser/history_types.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/core/command_storage_features.h"
#include "components/sessions/core/serialized_navigation_entry.h"
#include "components/sessions/core/session_constants.h"
#include "components/sessions/core/session_types.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "url/gurl.h"

namespace punku {

namespace {

// Turns sessions off with --disable-features=PunkuSessions. What's saved stays
// for when they're turned on again.
BASE_FEATURE(kPunkuSessions, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE_PARAM(base::TimeDelta,
                   kCopyInterval,
                   &kPunkuSessions,
                   "copy_interval",
                   base::Minutes(5));

constexpr base::FilePath::CharType kDirectory[] =
    FILE_PATH_LITERAL("Punku Sessions");

// What the files of Chromium's session start with.
constexpr std::string_view kSessionSignature = "SNSS";

constexpr char kCopiesPref[] = "punku.sessions.copies";

bool IsBlank(const GURL& url) {
  return url.is_empty() || url.IsAboutBlank() ||
         url == chrome::kChromeUINewTabURL ||
         url == chrome::kChromeUINewTabPageURL;
}

// Returns whether there's something in the session to lose.
bool IsWorthSaving(const SavedSession& session) {
  return std::ranges::any_of(session.windows, [](const SavedWindow& window) {
    return std::ranges::any_of(window.tabs, [](const SavedTab& tab) {
      return !IsBlank(tab.pages[tab.page].url);
    });
  });
}

// Returns the only window of the profile if there's nothing in it.
BrowserWindowInterface* FindBlankWindow(Profile* profile) {
  std::vector<BrowserWindowInterface*> windows;
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&](BrowserWindowInterface* browser) {
        windows.push_back(browser);
        return true;
      });
  if (windows.size() != 1 ||
      windows[0]->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
    return nullptr;
  }
  // The pinned tabs are in every window, so they're not lost with this one.
  for (tabs::TabInterface* tab : *windows[0]->GetTabStripModel()) {
    if (!tab->IsPinned() && !IsBlank(tab->GetContents()->GetVisibleURL())) {
      return nullptr;
    }
  }
  return windows[0];
}

// The pages that were in a container that has since been deleted open without
// one, rather than in one that isn't in any list.
void LeaveMissingContainers(sessions::SessionWindow& window, Profile* profile) {
  const containers::ContainersService* const service =
      ContainersServiceFactory::GetForProfile(profile);
  std::set<std::string> containers;
  if (service) {
    for (const auto& container : service->GetContainers()) {
      containers.insert(container->id);
    }
  }
  for (const auto& tab : window.tabs) {
    for (sessions::SerializedNavigationEntry& page : tab->navigations) {
      const auto& container = page.storage_partition_key();
      if (!container || containers.contains(container->second)) {
        continue;
      }
      // The prefix is what tells the container when it's read again.
      page.set_virtual_url_prefix(std::string());
      base::Pickle pickle;
      page.WriteToPickle(std::numeric_limits<int>::max(), &pickle);
      base::PickleIterator iterator(pickle);
      sessions::SerializedNavigationEntry outside;
      if (outside.ReadFromPickle(&iterator)) {
        outside.set_index(page.index());
        page = std::move(outside);
      }
    }
  }
}

// Gives the groups and splits of `browser` the looks they had in `saved`, which
// SessionRestore only does for Chromium's own session. The groups have other
// ids, but come in the same order.
void RestoreLooks(const SavedWindow& saved, BrowserWindowInterface* browser) {
  TabStripModel* const model = browser->GetTabStripModel();
  std::vector<tab_groups::TabGroupId> saved_ids;
  for (const SavedTab& tab : saved.tabs) {
    if (tab.group && !std::ranges::contains(saved_ids, *tab.group)) {
      saved_ids.push_back(*tab.group);
    }
  }
  std::vector<tab_groups::TabGroupId> ids;
  for (tabs::TabInterface* tab : *model) {
    if (tab->GetGroup() && !std::ranges::contains(ids, *tab->GetGroup())) {
      ids.push_back(*tab->GetGroup());
    }
  }
  for (size_t i = 0; i < std::min(saved_ids.size(), ids.size()); ++i) {
    if (const auto group = saved.groups.find(saved_ids[i]);
        group != saved.groups.end()) {
      model->ChangeTabGroupVisuals(ids[i], group->second);
    }
  }

  for (const auto& [id, visual_data] : saved.splits) {
    if (model->ContainsSplit(id)) {
      model->UpdateSplitLayout(id, visual_data.split_layout());
      model->UpdateSplitRatio(id, visual_data.split_ratio());
    }
  }
}

// Returns whether there isn't any file with the session that Chromium had
// before this run, or what's in it isn't a session.
bool IsLastSessionLost(const base::FilePath& profile) {
  // Chromium is on its way from the first folder to the second one, and only
  // reads the second one in some stages. It falls back to the first one.
  std::vector<base::FilePath::StringViewType> directories = {
      sessions::kSessionsDirectory};
  switch (sessions::GetEncryptSessionStorageStage()) {
    case sessions::EncryptSessionStorageStage::kClearOnly:
    case sessions::EncryptSessionStorageStage::kWriteBothReadOnlyClear:
      break;
    case sessions::EncryptSessionStorageStage::kWriteBothReadPreferEncrypted:
    case sessions::EncryptSessionStorageStage::
        kWriteEncryptedReadPreferEncrypted:
      directories.push_back(sessions::kEncryptedSessionsDirectory);
      break;
  }

  const base::Time start = base::Process::Current().CreationTime();
  for (const base::FilePath::StringViewType directory : directories) {
    base::FileEnumerator files(
        profile.Append(directory), /*recursive=*/false,
        base::FileEnumerator::FILES,
        base::StrCat({sessions::kSessionFileNamePrefix,
                      sessions::kTimestampSeparator, FILE_PATH_LITERAL("*")}));
    for (base::FilePath path = files.Next(); !path.empty();
         path = files.Next()) {
      std::string signature;
      base::ReadFileToStringWithMaxSize(path, &signature,
                                        kSessionSignature.size());
      if (files.GetInfo().GetLastModifiedTime() < start &&
          signature == kSessionSignature) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

SessionsService::SessionsService(Profile* profile)
    : profile_(*profile),
      store_(base::ThreadPool::CreateSequencedTaskRunner(
                 {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
                  base::TaskShutdownBehavior::BLOCK_SHUTDOWN}),
             profile->GetPath().Append(kDirectory)),
      closing_subscription_(chrome::AddClosingAllBrowsersCallback(
          base::BindRepeating(&SessionsService::OnClosingAllBrowsers,
                              base::Unretained(this)))),
      restored_subscription_(SessionRestore::RegisterOnSessionRestoredCallback(
          base::BindRepeating(&SessionsService::OnSessionRestored,
                              base::Unretained(this)))) {
  ProfileBrowserCollection* const browsers =
      ProfileBrowserCollection::GetForProfile(profile);
  browsers->ForEach([this](BrowserWindowInterface* browser) {
    OnBrowserCreated(browser);
    return true;
  });
  browser_collection_observation_.Observe(browsers);
  if (history::HistoryService* const history =
          HistoryServiceFactory::GetForProfile(
              profile, ServiceAccessType::EXPLICIT_ACCESS)) {
    history_observation_.Observe(history);
  }
  copy_timer_.Start(FROM_HERE, kCopyInterval.Get(), this,
                    &SessionsService::SaveCopy);
  Refresh();
}

SessionsService::~SessionsService() = default;

bool SessionsService::AreCopiesOn() const {
  return profile_->GetPrefs()->GetBoolean(kCopiesPref);
}

void SessionsService::SetCopiesOn(bool on) {
  profile_->GetPrefs()->SetBoolean(kCopiesPref, on);
}

void SessionsService::Save(const std::u16string& name,
                           BrowserWindowInterface* window,
                           DoneCallback done) {
  SavedSession session = CaptureSession(&profile_.get(), window);
  session.name = name;
  store_.AsyncCall(&SessionStore::Save)
      .WithArgs(std::move(session))
      .Then(base::BindOnce(&SessionsService::OnWritten,
                           weak_factory_.GetWeakPtr(), std::move(done)));
}

void SessionsService::Replace(const base::FilePath& path, DoneCallback done) {
  store_.AsyncCall(&SessionStore::Replace)
      .WithArgs(path, CaptureSession(&profile_.get(), nullptr))
      .Then(base::BindOnce(&SessionsService::OnWritten,
                           weak_factory_.GetWeakPtr(), std::move(done)));
}

void SessionsService::Rename(const base::FilePath& path,
                             const std::u16string& name,
                             DoneCallback done) {
  store_.AsyncCall(&SessionStore::Rename)
      .WithArgs(path, name)
      .Then(base::BindOnce(&SessionsService::OnWritten,
                           weak_factory_.GetWeakPtr(), std::move(done)));
}

void SessionsService::Delete(const base::FilePath& path, DoneCallback done) {
  store_.AsyncCall(&SessionStore::Delete)
      .WithArgs(path)
      .Then(base::BindOnce(&SessionsService::OnWritten,
                           weak_factory_.GetWeakPtr(), std::move(done)));
}

void SessionsService::Export(const base::FilePath& path,
                             const base::FilePath& target,
                             DoneCallback done) {
  store_.AsyncCall(&SessionStore::Export)
      .WithArgs(path, target)
      .Then(std::move(done));
}

void SessionsService::Import(
    const base::FilePath& source,
    base::OnceCallback<void(std::optional<SessionInfo>)> done) {
  store_.AsyncCall(&SessionStore::Import)
      .WithArgs(source)
      .Then(std::move(done));
  Refresh();
}

void SessionsService::DeleteCopies() {
  store_.AsyncCall(&SessionStore::DeleteCopiesSince)
      .WithArgs(base::Time::Min());
  Refresh();
}

void SessionsService::Open(const base::FilePath& path, DoneCallback done) {
  store_.AsyncCall(&SessionStore::Read)
      .WithArgs(path)
      .Then(base::BindOnce(&SessionsService::OnRead, weak_factory_.GetWeakPtr(),
                           std::move(done)));
}

base::WeakPtr<SessionsService> SessionsService::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void SessionsService::Shutdown() {
  copy_timer_.Stop();
  closing_subscription_ = {};
  restored_subscription_ = {};
  browser_collection_observation_.Reset();
  history_observation_.Reset();
  weak_factory_.InvalidateWeakPtrs();
  store_.Reset();
}

void SessionsService::OnBrowserCreated(BrowserWindowInterface* browser) {
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
    closing_all_browsers_ = false;
    browser->GetTabStripModel()->AddObserver(this);
  }
}

void SessionsService::OnBrowserClosed(BrowserWindowInterface* browser) {
  if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL) {
    browser->GetTabStripModel()->RemoveObserver(this);
  }
}

void SessionsService::WillCloseAllTabs(TabStripModel* tab_strip_model) {
  if (!closing_all_browsers_) {
    SaveCopy();
  }
}

void SessionsService::OnHistoryDeletions(
    history::HistoryService* history_service,
    const history::DeletionInfo& deletion_info) {
  if (deletion_info.is_from_expiration() ||
      deletion_info.deletion_reason() ==
          history::DeletionInfo::Reason::kDeleteAllForeignVisits) {
    return;
  }
  const history::DeletionTimeRange& range = deletion_info.time_range();
  if (range.IsValid() && !deletion_info.restrict_urls()) {
    store_.AsyncCall(&SessionStore::DeleteCopiesSince).WithArgs(range.begin());
  } else {
    std::set<GURL> urls;
    for (const history::URLRow& row : deletion_info.deleted_rows()) {
      urls.insert(row.url());
    }
    store_.AsyncCall(&SessionStore::RemoveFromCopies).WithArgs(std::move(urls));
  }
  Refresh();
}

void SessionsService::OnClosingAllBrowsers(bool closing) {
  if (closing && !closing_all_browsers_) {
    SaveCopy();
  }
  closing_all_browsers_ = closing;
}

void SessionsService::SaveCopy() {
  if (!AreCopiesOn() || SessionRestore::IsRestoring(&profile_.get())) {
    return;
  }
  SavedSession session = CaptureSession(&profile_.get(), nullptr);
  if (IsWorthSaving(session)) {
    store_.AsyncCall(&SessionStore::SaveCopy).WithArgs(std::move(session));
    Refresh();
  }
}

void SessionsService::OnRead(DoneCallback done,
                             std::optional<SavedSession> session) {
  if (!session) {
    std::move(done).Run(false);
    return;
  }

  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(&profile_.get())) {
    spaces->AddMissing(session->spaces);
  }

  BrowserWindowInterface* const blank = FindBlankWindow(&profile_.get());
  std::vector<std::unique_ptr<sessions::SessionWindow>> owned_windows;
  std::vector<const sessions::SessionWindow*> windows;
  for (const SavedWindow& window : session->windows) {
    owned_windows.push_back(ToSessionWindow(window));
    LeaveMissingContainers(*owned_windows.back(), &profile_.get());
    windows.push_back(owned_windows.back().get());
  }
  std::vector<BrowserWindowInterface*> opened;
  SessionRestore::RestoreForeignSessionWindows(
      &profile_.get(), windows.cbegin(), windows.cend(),
      base::BindOnce(
          [](std::vector<BrowserWindowInterface*>* opened,
             std::vector<BrowserWindowInterface*> restored) {
            *opened = std::move(restored);
          },
          base::Unretained(&opened)));
  for (size_t i = 0; i < std::min(opened.size(), windows.size()); ++i) {
    RestoreLooks(session->windows[i], opened[i]);
  }
  if (blank && !opened.empty()) {
    blank->GetWindow()->Close();
  }
  std::move(done).Run(!opened.empty());
}

void SessionsService::OnWritten(DoneCallback done, bool success) {
  Refresh();
  std::move(done).Run(success);
}

void SessionsService::Refresh() {
  store_.AsyncCall(&SessionStore::List)
      .Then(base::BindOnce(&SessionsService::OnListed,
                           weak_factory_.GetWeakPtr()));
}

void SessionsService::OnListed(std::vector<SessionInfo> sessions) {
  sessions_ = std::move(sessions);
}

void SessionsService::OnSessionRestored(Profile* profile, int tabs) {
  if (profile == &profile_.get() && tabs == 0) {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&IsLastSessionLost, profile->GetPath()),
        base::BindOnce(&SessionsService::OnLastSessionChecked,
                       weak_factory_.GetWeakPtr()));
  }
}

void SessionsService::OnLastSessionChecked(bool is_lost) {
  const auto copy =
      std::ranges::find(sessions_, true, &SessionInfo::is_automatic);
  BrowserWindowInterface* const browser =
      ProfileBrowserCollection::GetForProfile(&profile_.get())
          ->FindTabbedBrowser();
  if (is_lost && copy != sessions_.end() && browser) {
    ShowSessionRecoveryBubble(
        browser, *copy,
        base::BindOnce(
            &SessionsService::Open, weak_factory_.GetWeakPtr(), copy->path,
            base::BindOnce(&ShowSessionErrorUnless, browser->GetWeakPtr(),
                           SessionError::kOpen)));
  }
}

// static
SessionsService* SessionsServiceFactory::GetForProfile(Profile* profile) {
  return static_cast<SessionsService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
SessionsServiceFactory* SessionsServiceFactory::GetInstance() {
  static base::NoDestructor<SessionsServiceFactory> instance;
  return instance.get();
}

SessionsServiceFactory::SessionsServiceFactory()
    : ProfileKeyedServiceFactory("PunkuSessionsService") {
  DependsOn(BrowserManagerServiceFactory::GetInstance());
  DependsOn(ContainersServiceFactory::GetInstance());
  DependsOn(HistoryServiceFactory::GetInstance());
  DependsOn(SpacesServiceFactory::GetInstance());
}

SessionsServiceFactory::~SessionsServiceFactory() = default;

std::unique_ptr<KeyedService>
SessionsServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  if (!base::FeatureList::IsEnabled(kPunkuSessions)) {
    return nullptr;
  }
  return std::make_unique<SessionsService>(
      Profile::FromBrowserContext(context));
}

void SessionsServiceFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterBooleanPref(kCopiesPref, true);
}

bool SessionsServiceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

bool SessionsServiceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace punku
