// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/sessions/saved_session.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/feature_list.h"
#include "base/i18n/time_formatting.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/pickle.h"
#include "base/strings/string_view_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/token.h"
#include "base/types/optional_util.h"
#include "base/values.h"
#include "brave/browser/containers/containers_service_factory.h"
#include "brave/components/containers/content/browser/session_utils.h"
#include "brave/components/containers/core/browser/containers_service.h"
#include "brave/components/containers/core/common/features.h"
#include "brave/components/containers/core/mojom/containers.mojom.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_common_utils.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/munkin/glance/glances.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/tabs/helium_pins_tab_controller.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/sessions/content/content_serialized_navigation_builder.h"
#include "components/sessions/core/serialized_navigation_entry.h"
#include "components/sessions/core/session_constants.h"
#include "components/sessions/core/session_types.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_group.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/security_principal.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/mojom/window_show_state.mojom.h"

namespace munkin {

namespace {

using NavigationBuilder = sessions::ContentSerializedNavigationBuilder;
using sessions::SerializedNavigationEntry;

// The version of the format, which is also what tells these files apart.
constexpr char kFormatKey[] = "munkin_session";
constexpr int kFormat = 1;

// As Chromium does with its own session, a page with more state than this is
// saved without it.
constexpr int kMaxPageSize = 63 * 1024;

// Tab groups and splits have an id in the file, and get another one each time
// it's read, since the same session can be opened more than once.
template <typename Id>
class NewIds {
 public:
  std::optional<Id> Get(const std::string* saved) {
    if (!saved || saved->empty()) {
      return std::nullopt;
    }
    return ids_.try_emplace(*saved, Id::GenerateNew()).first->second;
  }

 private:
  std::map<std::string, Id> ids_;
};

bool IsSaved(content::NavigationEntry* entry) {
  return entry && !entry->IsInitialEntry() &&
         ShouldTrackURLForRestore(entry->GetVirtualURL());
}

SavedPage ToSavedPage(const SerializedNavigationEntry& entry) {
  base::Pickle state;
  entry.WriteToPickle(kMaxPageSize, &state);
  return {.url = entry.virtual_url(),
          .title = entry.title(),
          .state = std::string(base::as_string_view(state.AsBytes()))};
}

// Returns the first page of a tab while it's still loading, which doesn't have
// all its state yet and would be killed if it were opened with it. It doesn't
// know its container either, only the tab does.
SavedPage CaptureLoadingPage(content::NavigationEntry* entry,
                             content::WebContents* contents) {
  SerializedNavigationEntry page = NavigationBuilder::FromNavigationEntry(
      0, entry, NavigationBuilder::EXCLUDE_PAGE_STATE);
  if (base::FeatureList::IsEnabled(containers::features::kContainers)) {
    const content::StoragePartitionConfig& config =
        contents->GetSiteInstance()
            ->GetSecurityPrincipal()
            .GetStoragePartitionConfig();
    std::pair<std::string, std::string> container(config.partition_domain(),
                                                  config.partition_name());
    if (std::optional<std::string> prefix =
            containers::StoragePartitionKeyToUrlPrefix(container)) {
      page.set_virtual_url_prefix(*std::move(prefix));
      page.set_storage_partition_key(std::move(container));
    }
  }
  return ToSavedPage(page);
}

std::optional<SavedTab> CaptureTab(tabs::TabInterface* tab) {
  content::WebContents* const contents = tab->GetContents();
  content::NavigationController& controller = contents->GetController();
  SavedTab saved;

  const int current = controller.GetCurrentEntryIndex();
  const int first = std::max(current - sessions::gMaxPersistNavigationCount, 0);
  const int last = std::min(current + sessions::gMaxPersistNavigationCount,
                            controller.GetEntryCount());
  for (int i = first; i < last; ++i) {
    content::NavigationEntry* const entry =
        i == controller.GetPendingEntryIndex() ? controller.GetPendingEntry()
                                               : controller.GetEntryAtIndex(i);
    if (!IsSaved(entry)) {
      continue;
    }
    if (i <= current) {
      saved.page = saved.pages.size();
    }
    saved.pages.push_back(ToSavedPage(NavigationBuilder::FromNavigationEntry(
        static_cast<int>(saved.pages.size()), entry)));
  }
  if (saved.pages.empty()) {
    if (!IsSaved(controller.GetPendingEntry())) {
      return std::nullopt;
    }
    saved.pages.push_back(
        CaptureLoadingPage(controller.GetPendingEntry(), contents));
  }

  saved.pinned = tab->IsPinned();
  saved.group = tab->GetGroup();
  saved.split = tab->GetSplit();
  saved.extra_data = TabSpaces::GetSessionData(contents);
  if (saved.pinned) {
    saved.extra_data.merge(
        helium_pins::HeliumPinsTabController::GetSessionExtraData(contents));
  }
  return saved;
}

// Captures the tabs of `browser` for which `is_wanted` is true.
template <typename IsWanted>
SavedWindow CaptureWindow(BrowserWindowInterface* browser, IsWanted is_wanted) {
  SavedWindow saved;
  saved.bounds = browser->GetWindow()->GetRestoredBounds();
  saved.maximized = browser->GetWindow()->GetRestoredState() ==
                    ui::mojom::WindowShowState::kMaximized;

  TabStripModel* const model = browser->GetTabStripModel();
  for (tabs::TabInterface* tab : *model) {
    std::optional<SavedTab> saved_tab =
        is_wanted(tab) ? CaptureTab(tab) : std::nullopt;
    if (saved_tab) {
      if (tab == Glances::GetListedTab(model->GetActiveTab())) {
        saved.active_tab = saved.tabs.size();
      }
      saved.tabs.push_back(*std::move(saved_tab));
    }
  }

  if (model->group_model()) {
    for (const tab_groups::TabGroupId& id :
         model->group_model()->ListTabGroups()) {
      if (std::ranges::contains(saved.tabs, id, &SavedTab::group)) {
        saved.groups.emplace(
            id, *model->group_model()->GetTabGroup(id)->visual_data());
      }
    }
  }
  for (const split_tabs::SplitTabId& id : model->ListSplits()) {
    if (std::ranges::contains(saved.tabs, id, &SavedTab::split)) {
      saved.splits.emplace(id, *model->GetSplitData(id)->visual_data());
    }
  }
  return saved;
}

SerializedNavigationEntry ToEntry(const SavedPage& page) {
  SerializedNavigationEntry entry;
  if (!page.state.empty()) {
    const base::Pickle pickle =
        base::Pickle::WithUnownedBuffer(base::as_byte_span(page.state));
    base::PickleIterator iterator(pickle);
    if (entry.ReadFromPickle(&iterator) && entry.virtual_url().is_valid()) {
      return entry;
    }
    entry = SerializedNavigationEntry();
  }
  entry.set_virtual_url(page.url);
  entry.set_original_request_url(page.url);
  entry.set_title(page.title);
  entry.set_timestamp(base::Time::Now());
  entry.set_is_restored(true);
  return entry;
}

base::DictValue PageToValue(const SavedPage& page, SessionFileUse use) {
  auto value =
      base::DictValue().Set("url", page.url.spec()).Set("title", page.title);
  if (use == SessionFileUse::kProfile) {
    value.Set("state", base::Base64Encode(page.state));
  }
  return value;
}

std::optional<SavedPage> PageFromValue(const base::DictValue& value,
                                       SessionFileUse use) {
  const std::string* const spec = value.FindString("url");
  SavedPage page = {.url = GURL(spec ? *spec : std::string())};
  if (!page.url.is_valid() ||
      (use == SessionFileUse::kOutside && !page.url.SchemeIsHTTPOrHTTPS())) {
    return std::nullopt;
  }
  if (const std::string* const title = value.FindString("title")) {
    page.title = base::UTF8ToUTF16(*title);
  }
  const std::string* const state = value.FindString("state");
  if (state && use == SessionFileUse::kProfile &&
      !base::Base64Decode(*state, &page.state)) {
    page.state.clear();
  }
  return page;
}

base::DictValue TabToValue(const SavedTab& tab, SessionFileUse use) {
  base::ListValue pages;
  for (const SavedPage& page : tab.pages) {
    pages.Append(PageToValue(page, use));
  }
  auto value = base::DictValue()
                   .Set("pages", std::move(pages))
                   .Set("page", static_cast<int>(tab.page));
  if (tab.pinned) {
    value.Set("pinned", true);
  }
  if (tab.group) {
    value.Set("group", tab.group->ToString());
  }
  if (tab.split) {
    value.Set("split", tab.split->ToString());
  }

  base::DictValue extra;
  for (const auto& [key, data] : tab.extra_data) {
    if (key == TabSpaces::kSpaceKey) {
      value.Set("space", data);
    } else if (key == TabSpaces::kPinnedInSpaceKey) {
      value.Set("pinned_in_space", !data.empty());
    } else if (use == SessionFileUse::kProfile) {
      extra.Set(key, data);
    }
  }
  if (!extra.empty()) {
    value.Set("extra", std::move(extra));
  }
  return value;
}

std::optional<SavedTab> TabFromValue(const base::DictValue& value,
                                     SessionFileUse use,
                                     NewIds<tab_groups::TabGroupId>& groups,
                                     NewIds<split_tabs::SplitTabId>& splits) {
  const base::ListValue* const pages = value.FindList("pages");
  if (!pages) {
    return std::nullopt;
  }
  SavedTab tab;
  const int current = value.FindInt("page").value_or(0);
  for (int i = 0; const base::Value& page_value : *pages) {
    const base::DictValue* const dict = page_value.GetIfDict();
    std::optional<SavedPage> page =
        dict ? PageFromValue(*dict, use) : std::nullopt;
    if (page) {
      if (i <= current) {
        tab.page = tab.pages.size();
      }
      tab.pages.push_back(*std::move(page));
    }
    ++i;
  }
  if (tab.pages.empty()) {
    return std::nullopt;
  }

  tab.pinned = value.FindBool("pinned").value_or(false);
  tab.group = groups.Get(value.FindString("group"));
  tab.split = splits.Get(value.FindString("split"));
  if (const std::string* const space = value.FindString("space")) {
    tab.extra_data[TabSpaces::kSpaceKey] = *space;
    if (value.FindBool("pinned_in_space").value_or(false)) {
      tab.extra_data[TabSpaces::kPinnedInSpaceKey] = "1";
    }
  }
  if (const base::DictValue* const extra = value.FindDict("extra");
      extra && use == SessionFileUse::kProfile) {
    for (const auto [key, data] : *extra) {
      if (data.is_string()) {
        tab.extra_data[key] = data.GetString();
      }
    }
  }
  return tab;
}

}  // namespace

SavedTab::SavedTab() = default;
SavedTab::SavedTab(SavedTab&&) = default;
SavedTab& SavedTab::operator=(SavedTab&&) = default;
SavedTab::~SavedTab() = default;

SavedWindow::SavedWindow() = default;
SavedWindow::SavedWindow(SavedWindow&&) = default;
SavedWindow& SavedWindow::operator=(SavedWindow&&) = default;
SavedWindow::~SavedWindow() = default;

SavedSession::SavedSession() = default;
SavedSession::SavedSession(SavedSession&&) = default;
SavedSession& SavedSession::operator=(SavedSession&&) = default;
SavedSession::~SavedSession() = default;

int SavedSession::GetTabCount() const {
  size_t count = 0;
  for (const SavedWindow& window : windows) {
    count += window.tabs.size();
  }
  return static_cast<int>(count);
}

SavedWindow CaptureTabs(BrowserWindowInterface* browser,
                        const std::vector<tabs::TabInterface*>& tabs) {
  return CaptureWindow(browser, [&](const tabs::TabInterface* tab) {
    return std::ranges::contains(tabs, tab);
  });
}

SavedSession CaptureSession(Profile* profile, BrowserWindowInterface* window) {
  SavedSession session;
  ProfileBrowserCollection::GetForProfile(profile)->ForEach(
      [&](BrowserWindowInterface* browser) {
        if (browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL &&
            !browser->IsDeleteScheduled() && browser->GetWindow() &&
            (!window || browser == window)) {
          SavedWindow saved =
              CaptureWindow(browser, [](const tabs::TabInterface* tab) {
                return !Glances::GetBase(tab);
              });
          if (!saved.tabs.empty()) {
            session.windows.push_back(std::move(saved));
          }
        }
        return true;
      },
      BrowserCollection::Order::kActivation);
  std::ranges::reverse(session.windows);

  if (const SpacesService* const spaces =
          SpacesServiceFactory::GetForProfile(profile)) {
    std::set<std::string> used;
    for (const SavedWindow& saved : session.windows) {
      for (const SavedTab& tab : saved.tabs) {
        if (const auto space = tab.extra_data.find(TabSpaces::kSpaceKey);
            space != tab.extra_data.end()) {
          used.insert(space->second);
        }
      }
    }
    std::ranges::copy_if(
        spaces->spaces(), std::back_inserter(session.spaces),
        [&](const Space& space) { return used.contains(space.id); });
  }
  return session;
}

std::unique_ptr<sessions::SessionWindow> ToSessionWindow(
    const SavedWindow& window) {
  auto result = std::make_unique<sessions::SessionWindow>();
  result->type = sessions::SessionWindow::TYPE_NORMAL;
  result->selected_tab_index = static_cast<int>(window.active_tab);
  result->bounds = window.bounds;
  result->show_state = window.maximized ? ui::mojom::WindowShowState::kMaximized
                                        : ui::mojom::WindowShowState::kNormal;
  for (const SavedTab& tab : window.tabs) {
    auto result_tab = std::make_unique<sessions::SessionTab>();
    for (const SavedPage& page : tab.pages) {
      SerializedNavigationEntry entry = ToEntry(page);
      entry.set_index(static_cast<int>(result_tab->navigations.size()));
      result_tab->navigations.push_back(std::move(entry));
    }
    result_tab->current_navigation_index = static_cast<int>(tab.page);
    result_tab->pinned = tab.pinned;
    result_tab->group = tab.group;
    result_tab->split_id = tab.split;
    result_tab->last_active_time = base::Time::Now();
    result_tab->extra_data = tab.extra_data;
    result->tabs.push_back(std::move(result_tab));
  }
  return result;
}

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

base::DictValue WindowToValue(const SavedWindow& window, SessionFileUse use) {
  base::ListValue tabs;
  for (const SavedTab& tab : window.tabs) {
    tabs.Append(TabToValue(tab, use));
  }
  auto value = base::DictValue()
                   .Set("tabs", std::move(tabs))
                   .Set("tab", static_cast<int>(window.active_tab))
                   .Set("bounds", base::ListValue()
                                      .Append(window.bounds.x())
                                      .Append(window.bounds.y())
                                      .Append(window.bounds.width())
                                      .Append(window.bounds.height()));
  if (window.maximized) {
    value.Set("maximized", true);
  }

  base::ListValue groups;
  for (const auto& [id, visual_data] : window.groups) {
    groups.Append(base::DictValue()
                      .Set("id", id.ToString())
                      .Set("title", visual_data.title())
                      .Set("color", static_cast<int>(visual_data.color()))
                      .Set("collapsed", visual_data.is_collapsed()));
  }
  if (!groups.empty()) {
    value.Set("groups", std::move(groups));
  }
  base::ListValue splits;
  for (const auto& [id, visual_data] : window.splits) {
    splits.Append(base::DictValue()
                      .Set("id", id.ToString())
                      .Set("stacked", visual_data.split_layout() ==
                                          split_tabs::SplitTabLayout::kStacked)
                      .Set("ratio", visual_data.split_ratio()));
  }
  if (!splits.empty()) {
    value.Set("splits", std::move(splits));
  }
  return value;
}

std::optional<SavedWindow> WindowFromValue(const base::DictValue& value,
                                           SessionFileUse use) {
  NewIds<tab_groups::TabGroupId> group_ids;
  NewIds<split_tabs::SplitTabId> split_ids;
  SavedWindow window;

  const base::ListValue* const tabs = value.FindList("tabs");
  const int active = value.FindInt("tab").value_or(0);
  for (int i = 0; tabs && i < static_cast<int>(tabs->size()); ++i) {
    const base::DictValue* const dict = (*tabs)[i].GetIfDict();
    std::optional<SavedTab> tab =
        dict ? TabFromValue(*dict, use, group_ids, split_ids) : std::nullopt;
    if (tab) {
      if (i <= active) {
        window.active_tab = window.tabs.size();
      }
      window.tabs.push_back(*std::move(tab));
    }
  }
  if (window.tabs.empty()) {
    return std::nullopt;
  }

  window.maximized = value.FindBool("maximized").value_or(false);
  if (const base::ListValue* const bounds = value.FindList("bounds");
      bounds && bounds->size() == 4 &&
      std::ranges::all_of(*bounds, &base::Value::is_int)) {
    window.bounds = gfx::Rect((*bounds)[0].GetInt(), (*bounds)[1].GetInt(),
                              std::max(0, (*bounds)[2].GetInt()),
                              std::max(0, (*bounds)[3].GetInt()));
  }

  if (const base::ListValue* const groups = value.FindList("groups")) {
    for (const base::Value& group : *groups) {
      const base::DictValue* const dict = group.GetIfDict();
      const auto id =
          dict ? group_ids.Get(dict->FindString("id")) : std::nullopt;
      if (id) {
        const std::string* const title = dict->FindString("title");
        // An unknown color becomes the first one.
        window.groups.insert_or_assign(
            *id, tab_groups::TabGroupVisualData(
                     title ? base::UTF8ToUTF16(*title) : std::u16string(),
                     static_cast<uint32_t>(dict->FindInt("color").value_or(0)),
                     dict->FindBool("collapsed").value_or(false)));
      }
    }
  }
  if (const base::ListValue* const splits = value.FindList("splits")) {
    for (const base::Value& split : *splits) {
      const base::DictValue* const dict = split.GetIfDict();
      const auto id =
          dict ? split_ids.Get(dict->FindString("id")) : std::nullopt;
      if (id) {
        window.splits.insert_or_assign(
            *id,
            split_tabs::SplitTabVisualData(
                dict->FindBool("stacked").value_or(false)
                    ? split_tabs::SplitTabLayout::kStacked
                    : split_tabs::SplitTabLayout::kSideBySide,
                std::clamp(dict->FindDouble("ratio").value_or(0.5), 0.1, 0.9)));
      }
    }
  }
  return window;
}

std::string SessionToJson(const SavedSession& session, SessionFileUse use) {
  auto value = base::DictValue().Set(kFormatKey, kFormat);
  if (!session.name.empty()) {
    value.Set("name", session.name);
  }
  if (!session.time.is_null()) {
    value.Set("time", base::TimeFormatAsIso8601(session.time));
  }

  base::ListValue spaces;
  for (const Space& space : session.spaces) {
    auto space_value = base::DictValue()
                           .Set("id", space.id)
                           .Set("name", space.name)
                           .Set("icon", space.icon);
    if (space.container && use == SessionFileUse::kProfile) {
      space_value.Set("container", *space.container);
    }
    if (space.theme) {
      space_value.Set("theme", space.theme->ToValue());
    }
    spaces.Append(std::move(space_value));
  }
  value.Set("spaces", std::move(spaces));

  base::ListValue windows;
  for (const SavedWindow& window : session.windows) {
    windows.Append(WindowToValue(window, use));
  }
  value.Set("windows", std::move(windows));

  return base::WriteJsonWithOptions(value,
                                    use == SessionFileUse::kOutside
                                        ? base::JSONWriter::OPTIONS_PRETTY_PRINT
                                        : 0)
      .value_or(std::string());
}

std::optional<SavedSession> SessionFromJson(std::string_view json,
                                            SessionFileUse use) {
  const std::optional<base::DictValue> value =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!value || value->FindInt(kFormatKey) != kFormat) {
    return std::nullopt;
  }

  SavedSession session;
  if (const std::string* const name = value->FindString("name")) {
    session.name = base::UTF8ToUTF16(*name);
  }
  if (const std::string* const time = value->FindString("time")) {
    std::ignore = base::Time::FromUTCString(time->c_str(), &session.time);
  }
  if (const base::ListValue* const spaces = value->FindList("spaces")) {
    for (const base::Value& space_value : *spaces) {
      const base::DictValue* const dict = space_value.GetIfDict();
      const std::string* const id = dict ? dict->FindString("id") : nullptr;
      if (!id || id->empty()) {
        continue;
      }
      const std::string* const name = dict->FindString("name");
      const std::string* const icon = dict->FindString("icon");
      const base::DictValue* const theme = dict->FindDict("theme");
      session.spaces.push_back(
          {.id = *id,
           .name = name ? base::UTF8ToUTF16(*name) : std::u16string(),
           .icon = icon ? *icon : std::string(),
           .container =
               use == SessionFileUse::kProfile
                   ? base::OptionalFromPtr(dict->FindString("container"))
                   : std::nullopt,
           .theme = theme ? Theme::FromValue(*theme) : std::nullopt});
    }
  }
  if (const base::ListValue* const windows = value->FindList("windows")) {
    for (const base::Value& window_value : *windows) {
      if (const base::DictValue* const dict = window_value.GetIfDict()) {
        if (auto window = WindowFromValue(*dict, use)) {
          session.windows.push_back(*std::move(window));
        }
      }
    }
  }
  return session;
}

}  // namespace munkin
