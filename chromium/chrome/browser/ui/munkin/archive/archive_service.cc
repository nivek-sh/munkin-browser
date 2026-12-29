// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/archive_service.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/feature_list.h"
#include "base/functional/bind.h"
#include "base/json/values_util.h"
#include "base/memory/raw_ptr.h"
#include "base/metrics/field_trial_params.h"
#include "base/strings/strcat.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/uuid.h"
#include "base/values.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "chrome/browser/performance_manager/policies/discard_eligibility_policy.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_restore.h"
#include "chrome/browser/ui/browser_manager_service_factory.h"
#include "chrome/browser/ui/browser_tabrestore.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/munkin/archive/archive_menu.h"
#include "chrome/browser/ui/munkin/archive/archive_prefs.h"
#include "chrome/browser/ui/munkin/archive/usage_gaps.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/tabs/split_tab_metrics.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model_delegate.h"
#include "chrome/common/webui_url_constants.h"
#include "components/favicon/content/content_favicon_driver.h"
#include "components/performance_manager/public/graph/page_node.h"
#include "components/performance_manager/public/performance_manager.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/sessions/core/serialized_user_agent_override.h"
#include "components/sessions/core/session_types.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/url_constants.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace munkin {

namespace {

// Turns the archive off with --disable-features=MunkinArchive. What's in it
// stays for when it's turned on again.
BASE_FEATURE(kMunkinArchive, base::FEATURE_ENABLED_BY_DEFAULT);
BASE_FEATURE_PARAM(base::TimeDelta,
                   kCheckInterval,
                   &kMunkinArchive,
                   "check_interval",
                   base::Minutes(5));
// For testing. It replaces the days that the preference says.
BASE_FEATURE_PARAM(base::TimeDelta,
                   kLimit,
                   &kMunkinArchive,
                   "limit",
                   base::TimeDelta());

constexpr base::FilePath::CharType kDirectory[] =
    FILE_PATH_LITERAL("Munkin Archive");

constexpr int kDefaultDays = 7;

// When the browser was last running, and the times when it wasn't, each one as
// a list with its start and its end.
constexpr char kLastRunPref[] = "munkin.archive.last_run";
constexpr char kGapsPref[] = "munkin.archive.gaps";

// Far more than what the session takes to write new tabs.
constexpr base::TimeDelta kDeleteDelay = base::Seconds(30);

std::vector<UsageGap> ReadGaps(const PrefService& prefs) {
  std::vector<UsageGap> gaps;
  for (const base::Value& value : prefs.GetList(kGapsPref)) {
    const base::ListValue* const gap = value.GetIfList();
    if (gap && gap->size() == 2) {
      const std::optional<base::Time> start = base::ValueToTime((*gap)[0]);
      const std::optional<base::Time> end = base::ValueToTime((*gap)[1]);
      if (start && end) {
        gaps.push_back({.start = *start, .end = *end});
      }
    }
  }
  return gaps;
}

// Returns whether the page would lose something, or stop doing something, like
// playing music or being in a call. It's what keeps Chromium from unloading a
// tab to save memory.
bool IsProtected(content::WebContents* contents) {
  using performance_manager::PerformanceManager;
  using performance_manager::policies::CannotDiscardReason;
  using performance_manager::policies::DiscardEligibilityPolicy;
  // A page that isn't loaded has nothing to lose.
  if (contents->WasDiscarded() || contents->GetController().NeedsReload()) {
    return false;
  }
  if (!PerformanceManager::IsAvailable()) {
    return true;
  }
  const auto* const policy =
      DiscardEligibilityPolicy::GetFromGraph(PerformanceManager::GetGraph());
  const base::WeakPtr<performance_manager::PageNode> page =
      PerformanceManager::GetPrimaryPageNodeForWebContents(contents);
  if (!policy || !page) {
    return true;
  }
  std::vector<CannotDiscardReason> reasons;
  policy->CanDiscard(page.get(),
                     DiscardEligibilityPolicy::DiscardReason::URGENT,
                     /*ignore_recent_visibility=*/true, &reasons);
  // Files and the pages of the extensions open again too.
  return std::ranges::any_of(reasons, [](CannotDiscardReason reason) {
    return reason != CannotDiscardReason::kNoMainFrame &&
           reason != CannotDiscardReason::kNotWebOrInternal;
  });
}

// Returns whether there's a page to go back to.
bool HasPage(const tabs::TabInterface* tab) {
  content::NavigationController& controller =
      tab->GetContents()->GetController();
  const content::NavigationEntry* const entry = controller.GetVisibleEntry();
  if (!entry || entry->IsInitialEntry()) {
    return false;
  }
  const GURL& url = entry->GetVirtualURL();
  return controller.GetEntryCount() > 1 ||
         !url.SchemeIs(content::kChromeUIScheme) ||
         (url.host() != chrome::kChromeUINewTabHost &&
          url.host() != chrome::kChromeUINewTabPageHost);
}

SkBitmap GetIcon(content::WebContents* contents) {
  const auto* const driver =
      favicon::ContentFaviconDriver::FromWebContents(contents);
  if (!driver || !driver->FaviconIsValid()) {
    return SkBitmap();
  }
  const gfx::Image icon = driver->GetFavicon();
  return icon.IsEmpty()
             ? SkBitmap()
             : icon.AsImageSkia().GetRepresentation(2.0f).GetBitmap();
}

// Returns `tabs` in groups of the ones that have to stay together. A group of
// tabs is only one of them if it's whole.
std::vector<std::vector<tabs::TabInterface*>> GetUnits(
    TabStripModel* model,
    const std::vector<tabs::TabInterface*>& tabs) {
  std::vector<std::vector<tabs::TabInterface*>> units;
  std::set<tabs::TabInterface*> done;
  for (tabs::TabInterface* const tab : tabs) {
    if (done.contains(tab)) {
      continue;
    }
    std::vector<tabs::TabInterface*> unit;
    const auto add_if = [&](auto matches) {
      std::ranges::copy_if(*model, std::back_inserter(unit), matches);
    };
    if (tab->GetGroup()) {
      add_if([&](const tabs::TabInterface* other) {
        return other->GetGroup() == tab->GetGroup();
      });
      if (!std::ranges::all_of(unit, [&](tabs::TabInterface* other) {
            return std::ranges::contains(tabs, other);
          })) {
        unit.clear();
      }
    }
    if (unit.empty() && tab->GetSplit()) {
      add_if([&](const tabs::TabInterface* other) {
        return other->GetSplit() == tab->GetSplit();
      });
    }
    if (unit.empty()) {
      unit.push_back(tab);
    }
    done.insert(unit.begin(), unit.end());
    units.push_back(std::move(unit));
  }
  return units;
}

}  // namespace

// Waits for a tab to close, which its page can prevent.
class ArchiveService::ClosingTab : public content::WebContentsObserver {
 public:
  using DoneCallback = base::OnceCallback<void(ClosingTab*, bool kept)>;

  ClosingTab(content::WebContents* contents, DoneCallback done)
      : content::WebContentsObserver(contents), done_(std::move(done)) {}

  // content::WebContentsObserver:
  void BeforeUnloadDialogCancelled() override {
    std::move(done_).Run(this, /*kept=*/true);
  }
  void WebContentsDestroyed() override {
    std::move(done_).Run(this, /*kept=*/false);
  }

 private:
  DoneCallback done_;
};

ArchiveService::ArchiveService(Profile* profile)
    : profile_(*profile),
      store_(base::ThreadPool::CreateSequencedTaskRunner(
                 {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
                  base::TaskShutdownBehavior::BLOCK_SHUTDOWN}),
             profile->GetPath().Append(kDirectory)) {
  Attach(profile);
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(profile)) {
    space_subscription_ = spaces->RegisterRemoved(base::BindRepeating(
        &ArchiveService::OnSpaceRemoved, base::Unretained(this)));
  }
  store_.AsyncCall(&ArchiveStore::List)
      .Then(base::BindOnce(&ArchiveService::OnListed,
                           weak_factory_.GetWeakPtr()));
  NoteUse();
  check_timer_.Start(FROM_HERE, kCheckInterval.Get(), this,
                     &ArchiveService::ArchiveUnused);
}

ArchiveService::~ArchiveService() = default;

std::vector<const ArchivedItem*> ArchiveService::GetItems(
    const std::string& space) const {
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(&profile_.get());
  std::vector<const ArchivedItem*> found;
  for (const ArchivedItem& item : items_) {
    // The first space has the ones that aren't from any, so that they can be
    // found.
    if (space.empty() || !spaces || item.space == space ||
        (!spaces->GetIndex(item.space) && spaces->GetIndex(space) == 0u)) {
      found.push_back(&item);
    }
  }
  return found;
}

void ArchiveService::Open(const std::string& id,
                          BrowserWindowInterface* browser,
                          Show show) {
  const auto item = std::ranges::find(items_, id, &ArchivedItem::id);
  if (item == items_.end()) {
    return;
  }
  ArchivedItem opened = std::move(*item);
  items_.erase(item);
  store_.AsyncCall(&ArchiveStore::Read)
      .WithArgs(opened.id)
      .Then(base::BindOnce(&ArchiveService::OnRead, weak_factory_.GetWeakPtr(),
                           browser->GetWeakPtr(), std::move(opened), show));
  changed_callbacks_.Notify();
}

void ArchiveService::Delete(const std::string& id) {
  if (std::erase_if(items_,
                    [&](const ArchivedItem& item) { return item.id == id; })) {
    store_.AsyncCall(&ArchiveStore::Delete).WithArgs(id);
    changed_callbacks_.Notify();
  }
}

void ArchiveService::DeleteAll(const std::string& space) {
  std::set<std::string> ids;
  for (const ArchivedItem* const item : GetItems(space)) {
    ids.insert(item->id);
    store_.AsyncCall(&ArchiveStore::Delete).WithArgs(item->id);
  }
  std::erase_if(
      items_, [&](const ArchivedItem& item) { return ids.contains(item.id); });
  changed_callbacks_.Notify();
}

base::CallbackListSubscription ArchiveService::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

base::WeakPtr<ArchiveService> ArchiveService::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void ArchiveService::Shutdown() {
  NoteUse();
  check_timer_.Stop();
  delete_timer_.Stop();
  DeleteOpened();
  Detach(&profile_.get());
  space_subscription_ = {};
  weak_factory_.InvalidateWeakPtrs();
  closing_.clear();
  store_.Reset();
}

bool ArchiveService::CanPut(const std::vector<tabs::TabHandle>& tabs) const {
  return std::ranges::all_of(tabs,
                             [](tabs::TabHandle handle) {
                               const tabs::TabInterface* const tab =
                                   handle.Get();
                               return tab && !tab->IsPinned();
                             }) &&
         std::ranges::any_of(tabs, [](tabs::TabHandle handle) {
           return HasPage(handle.Get());
         });
}

void ArchiveService::Put(const std::vector<tabs::TabHandle>& tabs) {
  if (!CanPut(tabs)) {
    return;
  }
  BrowserWindowInterface* const browser =
      tabs.front().Get()->GetBrowserWindowInterface();
  std::vector<tabs::TabInterface*> found;
  for (const tabs::TabHandle handle : tabs) {
    if (handle.Get()->GetBrowserWindowInterface() == browser) {
      found.push_back(handle.Get());
    }
  }
  for (const Unit& unit : GetUnits(browser->GetTabStripModel(), found)) {
    PutUnit(browser, unit, Reason::kAsked);
  }
}

std::unique_ptr<ui::SimpleMenuModel> ArchiveService::CreateMenuFor(
    BrowserWindowInterface* browser,
    const std::string& space) {
  return GetItems(space).empty()
             ? nullptr
             : std::make_unique<ArchiveMenu>(browser, this, space,
                                             ArchiveMenu::Items::kShown);
}

base::TimeDelta ArchiveService::GetLimit() const {
  const base::TimeDelta limit = kLimit.Get();
  return limit.is_zero()
             ? base::Days(profile_->GetPrefs()->GetInteger(kArchiveAfterPref))
             : limit;
}

void ArchiveService::ArchiveUnused() {
  if (SessionRestore::IsRestoring(&profile_.get())) {
    return;
  }
  NoteUse();
  const base::TimeDelta limit = GetLimit();
  if (limit.is_positive()) {
    ProfileBrowserCollection::GetForProfile(&profile_.get())
        ->ForEach([&](BrowserWindowInterface* browser) {
          TabStripModel* const model = browser->GetTabStripModel();
          if (browser->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL ||
              browser->IsDeleteScheduled() ||
              !model->delegate()->IsTabStripEditable()) {
            return true;
          }
          const std::vector<tabs::TabInterface*> tabs(model->begin(),
                                                      model->end());
          for (const Unit& unit : GetUnits(model, tabs)) {
            if (std::ranges::all_of(unit, [&](tabs::TabInterface* tab) {
                  return IsUnused(tab, limit);
                })) {
              PutUnit(browser, unit, Reason::kUnused);
            }
          }
          return true;
        });
  }
  changed_callbacks_.Notify();
}

bool ArchiveService::IsUnused(tabs::TabInterface* tab,
                              base::TimeDelta limit) const {
  const TabStripModel* const model =
      tab->GetBrowserWindowInterface()->GetTabStripModel();
  // The ones in folders are kept there on purpose.
  return !tab->IsPinned() && !tab->GetGroup() && !Glances::GetBase(tab) &&
         !Glances::GetGlance(tab) &&
         !model->IsTabInForeground(model->GetIndexOfTab(tab)) && HasPage(tab) &&
         GetUnusedTime(ReadGaps(*profile_->GetPrefs()), GetLastUsed(tab),
                       base::Time::Now()) >= limit &&
         !IsProtected(tab->GetContents());
}

base::Time ArchiveService::GetLastUsed(tabs::TabInterface* tab) const {
  // Chromium only knows when it was last brought to the front, but it may have
  // been there for days.
  const base::Time shown = tab->GetContents()->GetLastActiveTime();
  const auto seen = last_seen_.find(tab->GetHandle());
  return seen == last_seen_.end() ? shown : std::max(shown, seen->second);
}

void ArchiveService::NoteUse() {
  const base::Time now = base::Time::Now();
  PrefService& prefs = *profile_->GetPrefs();
  std::vector<UsageGap> gaps = ReadGaps(prefs);
  AddUsageGap(gaps, prefs.GetTime(kLastRunPref), now);
  base::ListValue list;
  for (const UsageGap& gap : gaps) {
    list.Append(base::ListValue()
                    .Append(base::TimeToValue(gap.start))
                    .Append(base::TimeToValue(gap.end)));
  }
  prefs.SetList(kGapsPref, std::move(list));
  prefs.SetTime(kLastRunPref, now);

  std::erase_if(last_seen_, [](const auto& seen) { return !seen.first.Get(); });
  ProfileBrowserCollection::GetForProfile(&profile_.get())
      ->ForEach([&](BrowserWindowInterface* browser) {
        const TabStripModel* const model = browser->GetTabStripModel();
        for (int i = 0; i < model->count(); ++i) {
          if (model->IsTabInForeground(i)) {
            last_seen_[model->GetTabAtIndex(i)->GetHandle()] = now;
          }
        }
        return true;
      });
}

void ArchiveService::PutUnit(BrowserWindowInterface* browser,
                             const Unit& unit,
                             Reason reason) {
  std::vector<tabs::TabHandle> tabs;
  for (const tabs::TabInterface* const tab : unit) {
    tabs.push_back(tab->GetHandle());
  }
  SavedWindow window = CaptureTabs(browser, unit);
  if (window.tabs.empty() ||
      std::ranges::any_of(tabs, [this](tabs::TabHandle tab) {
        return pending_.contains(tab);
      })) {
    return;
  }

  ArchivedItem item;
  item.id = base::Uuid::GenerateRandomV4().AsLowercaseString();
  item.archived = base::Time::Now();
  item.tabs = static_cast<int>(window.tabs.size());
  const SavedTab& first = window.tabs.front();
  item.url = first.pages[first.page].url;
  item.title = first.pages[first.page].title;
  item.icon = GetIcon(unit.front()->GetContents());
  if (const auto space = first.extra_data.find(TabSpaces::kSpaceKey);
      space != first.extra_data.end()) {
    item.space = space->second;
  }
  for (tabs::TabInterface* const tab : unit) {
    item.last_used = std::max(item.last_used, GetLastUsed(tab));
  }

  const TabStripModel* const model = browser->GetTabStripModel();
  const std::optional<tab_groups::TabGroupId> group = unit.front()->GetGroup();
  if (group && model->group_model()->GetTabGroup(*group)->tab_count() ==
                   static_cast<int>(unit.size())) {
    item.type = ArchivedItem::Type::kGroup;
    item.title = window.groups.at(*group).title();
  } else {
    // The rest of the group stays.
    window.groups.clear();
    for (SavedTab& tab : window.tabs) {
      tab.group.reset();
    }
    if (window.tabs.size() > 1) {
      item.type = ArchivedItem::Type::kSplit;
      const SavedTab& second = window.tabs[1];
      item.title =
          base::StrCat({item.title, u" | ", second.pages[second.page].title});
    }
  }

  pending_.insert(tabs.begin(), tabs.end());
  store_.AsyncCall(&ArchiveStore::Write)
      .WithArgs(item, std::move(window))
      .Then(base::BindOnce(&ArchiveService::OnWritten,
                           weak_factory_.GetWeakPtr(), item, std::move(tabs),
                           reason));
}

void ArchiveService::OnWritten(ArchivedItem item,
                               const std::vector<tabs::TabHandle>& tabs,
                               Reason reason,
                               bool success) {
  for (const tabs::TabHandle tab : tabs) {
    pending_.erase(tab);
  }
  // Someone may have come back to them, or closed them, meanwhile.
  const bool is_still_unused =
      std::ranges::all_of(tabs, [&](tabs::TabHandle handle) {
        tabs::TabInterface* const tab = handle.Get();
        return tab && tab->GetBrowserWindowInterface() &&
               (reason == Reason::kAsked || IsUnused(tab, GetLimit()));
      });
  if (!success || !is_still_unused) {
    store_.AsyncCall(&ArchiveStore::Delete).WithArgs(item.id);
    return;
  }
  const std::string id = item.id;
  AddItem(std::move(item));
  CloseTabs(id, tabs, reason);
}

void ArchiveService::CloseTabs(const std::string& id,
                               const std::vector<tabs::TabHandle>& tabs,
                               Reason reason) {
  // The window would close with its last tab.
  TabStripModel* const strip =
      tabs.front().Get()->GetBrowserWindowInterface()->GetTabStripModel();
  if (std::ranges::all_of(*strip, [&](const tabs::TabInterface* tab) {
        return std::ranges::contains(tabs, tab->GetHandle());
      })) {
    strip->delegate()->AddTabAt(GURL(), -1, /*foreground=*/true);
  }
  for (const tabs::TabHandle handle : tabs) {
    tabs::TabInterface* const tab = handle.Get();
    BrowserWindowInterface* const browser =
        tab ? tab->GetBrowserWindowInterface() : nullptr;
    if (!browser) {
      continue;
    }
    TabStripModel* const model = browser->GetTabStripModel();
    const int index = model->GetIndexOfTab(tab);
    if (reason == Reason::kUnused) {
      // IsProtected() has already looked for something to lose, and nobody is
      // waiting for a question.
      model->DetachAndDeleteWebContentsAt(index);
      continue;
    }
    closing_.push_back(std::make_unique<ClosingTab>(
        tab->GetContents(),
        base::BindOnce(
            [](base::WeakPtr<ArchiveService> service, const std::string& id,
               ClosingTab* tab, bool kept) {
              if (service) {
                service->OnTabClosed(tab, id, kept);
              }
            },
            weak_factory_.GetWeakPtr(), id)));
    // It's not in the list of closed tabs, because it's in the archive.
    model->CloseWebContentsAt(index, TabCloseTypes::CLOSE_USER_GESTURE);
  }
}

void ArchiveService::OnTabClosed(ClosingTab* tab,
                                 const std::string& id,
                                 bool kept) {
  const auto item = std::ranges::find(items_, id, &ArchivedItem::id);
  // If the others have closed, they're only in the archive.
  if (kept && item != items_.end() && item->tabs == 1) {
    Delete(id);
  }
  std::erase_if(closing_,
                [tab](const auto& closing) { return closing.get() == tab; });
}

void ArchiveService::OnRead(base::WeakPtr<BrowserWindowInterface> browser,
                            ArchivedItem item,
                            Show show,
                            std::optional<SavedWindow> window) {
  if (!browser || browser->IsDeleteScheduled()) {
    AddItem(std::move(item));
    return;
  }
  if (!window) {
    // The address is still known.
    SavedTab tab;
    tab.pages.push_back({.url = item.url, .title = item.title});
    window.emplace();
    window->tabs.push_back(std::move(tab));
  }
  OpenTabs(browser.get(), item, *window, show);
  opened_.push_back(item.id);
  delete_timer_.Start(FROM_HERE, kDeleteDelay, this,
                      &ArchiveService::DeleteOpened);
}

void ArchiveService::OpenTabs(BrowserWindowInterface* browser,
                              const ArchivedItem& item,
                              const SavedWindow& window,
                              Show show) {
  const std::unique_ptr<sessions::SessionWindow> session =
      ToSessionWindow(window);
  LeaveMissingContainers(*session, &profile_.get());

  std::string space = item.space;
  if (SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(&profile_.get());
      spaces && !spaces->GetIndex(space)) {
    const WindowSpaces* const shown = spaces->GetOrCreate(browser);
    space = shown ? shown->active_space() : std::string();
  }

  TabStripModel* const model = browser->GetTabStripModel();
  std::vector<tabs::TabHandle> tabs;
  for (const auto& tab : session->tabs) {
    if (!space.empty()) {
      tab->extra_data[TabSpaces::kSpaceKey] = space;
    }
    const bool is_shown = show == Show::kNow && tabs.empty();
    content::WebContents* const contents = chrome::AddRestoredTab(
        browser, tab->navigations, model->count(),
        tab->current_navigation_index, /*extension_app_id=*/std::string(),
        /*group=*/std::nullopt, /*select=*/is_shown, /*pin=*/false,
        base::TimeTicks::Now(), base::Time::Now(),
        /*storage_namespace=*/nullptr, tab->user_agent_override,
        tab->extra_data, /*from_session_restore=*/false,
        /*is_active_browser=*/std::nullopt,
        is_shown ? chrome::RestoredTabLoadPolicy::kLoadIfVisible
                 : chrome::RestoredTabLoadPolicy::kDeferUntilActivation);
    tabs.push_back(tabs::TabInterface::GetFromContents(contents)->GetHandle());
  }

  const auto get_indices = [&](auto matches) {
    std::vector<int> indices;
    for (size_t i = 0; i < tabs.size(); ++i) {
      if (matches(window.tabs[i])) {
        indices.push_back(model->GetIndexOfTab(tabs[i].Get()));
      }
    }
    std::ranges::sort(indices);
    return indices;
  };
  for (const auto& [id, visual_data] : window.splits) {
    const std::vector<int> indices =
        get_indices([&](const SavedTab& tab) { return tab.split == id; });
    if (indices.size() > 1) {
      model->AddToNewSplit(indices, visual_data,
                           split_tabs::SplitTabCreatedSource::kTabContextMenu);
    }
  }
  if (model->SupportsTabGroups()) {
    for (const auto& [id, visual_data] : window.groups) {
      const std::vector<int> indices =
          get_indices([&](const SavedTab& tab) { return tab.group == id; });
      if (!indices.empty()) {
        model->ChangeTabGroupVisuals(
            model->AddToNewGroup(indices),
            tab_groups::TabGroupVisualData(visual_data.title(),
                                           visual_data.color()));
      }
    }
  }
}

void ArchiveService::DeleteOpened() {
  for (const std::string& id : std::exchange(opened_, {})) {
    store_.AsyncCall(&ArchiveStore::Delete).WithArgs(id);
  }
}

void ArchiveService::OnListed(std::vector<ArchivedItem> items) {
  items_ = std::move(items);
  changed_callbacks_.Notify();
}

void ArchiveService::OnSpaceRemoved(const std::string& space,
                                    const std::string& heir) {
  for (ArchivedItem& item : items_) {
    if (item.space == space) {
      item.space = heir;
      store_.AsyncCall(&ArchiveStore::SetSpace).WithArgs(item.id, heir);
    }
  }
  changed_callbacks_.Notify();
}

void ArchiveService::AddItem(ArchivedItem item) {
  items_.insert(
      std::ranges::lower_bound(items_, item.archived, std::ranges::greater(),
                               &ArchivedItem::archived),
      std::move(item));
  changed_callbacks_.Notify();
}

// static
ArchiveService* ArchiveServiceFactory::GetForProfile(Profile* profile) {
  return static_cast<ArchiveService*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
ArchiveServiceFactory* ArchiveServiceFactory::GetInstance() {
  static base::NoDestructor<ArchiveServiceFactory> instance;
  return instance.get();
}

ArchiveServiceFactory::ArchiveServiceFactory()
    : ProfileKeyedServiceFactory("MunkinArchiveService") {
  DependsOn(BrowserManagerServiceFactory::GetInstance());
  DependsOn(ContainersServiceFactory::GetInstance());
  DependsOn(SpacesServiceFactory::GetInstance());
}

ArchiveServiceFactory::~ArchiveServiceFactory() = default;

std::unique_ptr<KeyedService>
ArchiveServiceFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  if (!base::FeatureList::IsEnabled(kMunkinArchive)) {
    return nullptr;
  }
  return std::make_unique<ArchiveService>(Profile::FromBrowserContext(context));
}

void ArchiveServiceFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterIntegerPref(kArchiveAfterPref, kDefaultDays);
  registry->RegisterTimePref(kLastRunPref, base::Time());
  registry->RegisterListPref(kGapsPref);
}

bool ArchiveServiceFactory::ServiceIsCreatedWithBrowserContext() const {
  return true;
}

bool ArchiveServiceFactory::ServiceIsNULLWhileTesting() const {
  return true;
}

}  // namespace munkin
