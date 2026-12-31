// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/browser_actions.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/archive/tab_archive.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_enums.h"
#include "chrome/browser/ui/tabs/tab_group_model.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "components/bookmarks/browser/bookmark_model.h"
#include "components/bookmarks/browser/bookmark_node.h"
#include "components/bookmarks/browser/bookmark_utils.h"
#include "components/content_extraction/content/browser/inner_text.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "components/tabs/public/tab_group.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "url/gurl.h"
#include "url/url_constants.h"

#if BUILDFLAG(IS_WIN)
#include "chrome/browser/munkin/agents/given_tab_mark.h"
#endif

namespace munkin {

namespace {

constexpr size_t kMaxPageSize = 100 * 1024;
constexpr size_t kMaxSelectionSize = 40 * 1024;
constexpr base::TimeDelta kMaxTimeToRead = base::Seconds(5);

using ReadCallback = base::RefCountedData<base::OnceCallback<void(SharedPage)>>;

void RunOnce(const scoped_refptr<ReadCallback>& callback, SharedPage page) {
  if (callback->data) {
    std::move(callback->data).Run(std::move(page));
  }
}

std::string Cut(std::string text, size_t size) {
  return text.size() <= size
             ? std::move(text)
             : std::string(base::TruncateUTF8ToByteSize(text, size));
}

// Returns the ones that are still in `browser`, in the order of its strip.
std::vector<tabs::TabInterface*> GetTabs(BrowserWindowInterface* browser,
                                         const std::vector<int>& ids) {
  const TabStripModel* const model = browser->GetTabStripModel();
  std::vector<tabs::TabInterface*> found;
  for (int i = 0; i < model->count(); ++i) {
    tabs::TabInterface* const tab = model->GetTabAtIndex(i);
    if (std::ranges::contains(ids, tab->GetHandle().raw_value())) {
      found.push_back(tab);
    }
  }
  return found;
}

const bookmarks::BookmarkNode* GetFolder(bookmarks::BookmarkModel* model,
                                         const std::u16string& name) {
  const bookmarks::BookmarkNode* const parent =
      bookmarks::GetParentForNewNodes(model);
  if (name.empty()) {
    return parent;
  }
  for (const auto& child : parent->children()) {
    if (child->is_folder() && child->GetTitle() == name) {
      return child.get();
    }
  }
  return model->AddFolder(parent, parent->children().size(), name);
}

void AddBookmarks(BrowserWindowInterface* browser,
                  const std::vector<tabs::TabInterface*>& tabs,
                  const std::string& folder) {
  bookmarks::BookmarkModel* const model =
      BookmarkModelFactory::GetForBrowserContext(browser->GetProfile());
  if (!model || !model->loaded() || tabs.empty()) {
    return;
  }
  const bookmarks::BookmarkNode* const parent =
      GetFolder(model, base::UTF8ToUTF16(folder));
  for (tabs::TabInterface* const tab : tabs) {
    content::WebContents* const contents = tab->GetContents();
    const GURL& url = contents->GetLastCommittedURL();
    const bool is_there =
        std::ranges::any_of(parent->children(), [&](const auto& child) {
          return child->is_url() && child->url() == url;
        });
    if (!is_there) {
      model->AddURL(parent, parent->children().size(), contents->GetTitle(),
                    url);
    }
  }
}

void AddGroup(TabStripModel* model,
              const std::vector<tabs::TabInterface*>& tabs,
              const std::string& name) {
  std::vector<int> indices;
  for (int i = 0; i < model->count(); ++i) {
    tabs::TabInterface* const tab = model->GetTabAtIndex(i);
    // Both halves of a split view go together.
    const bool is_included =
        std::ranges::any_of(tabs, [&](const tabs::TabInterface* other) {
          return other == tab ||
                 (tab->GetSplit() && other->GetSplit() == tab->GetSplit());
        });
    if (is_included && !tab->IsPinned()) {
      indices.push_back(i);
    }
  }
  if (indices.empty() || !model->SupportsTabGroups()) {
    return;
  }
  const tab_groups::TabGroupId group = model->AddToNewGroup(indices);
  if (const TabGroup* const created =
          model->group_model()->GetTabGroup(group)) {
    model->ChangeTabGroupVisuals(
        group, tab_groups::TabGroupVisualData(base::UTF8ToUTF16(name),
                                              created->visual_data()->color()));
  }
}

}  // namespace

bool CanSharePage(const GURL& url) {
  return url.SchemeIsHTTPOrHTTPS() || url.SchemeIsFile();
}

bool CanShareTab(tabs::TabInterface* tab) {
  content::WebContents* const contents = tab->GetContents();
#if BUILDFLAG(IS_WIN)
  if (!GetGivenTabHolder(contents).empty()) {
    return false;
  }
#endif
  return CanSharePage(contents->GetLastCommittedURL());
}

std::vector<tabs::TabInterface*> GetTabsToShare(
    BrowserWindowInterface* browser) {
  const TabStripModel* const model = browser->GetTabStripModel();
  std::vector<tabs::TabInterface*> tabs;
  for (int i = 0; i < model->count(); ++i) {
    tabs::TabInterface* const tab = model->GetTabAtIndex(i);
    if (!TabSpaces::IsTabHidden(tab) && CanShareTab(tab)) {
      tabs.push_back(tab);
    }
  }
  return tabs;
}

void ReadPage(tabs::TabInterface* tab,
              base::OnceCallback<void(SharedPage)> callback) {
  content::WebContents* const contents = tab->GetContents();
  SharedPage page{.tab = tab->GetHandle().raw_value(),
                  .title = base::UTF16ToUTF8(contents->GetTitle()),
                  .url = contents->GetLastCommittedURL().spec()};
  content::RenderFrameHost* const frame = contents->GetPrimaryMainFrame();
  if (!frame || !frame->IsRenderFrameLive()) {
    std::move(callback).Run(std::move(page));
    return;
  }
  // The page may be stuck.
  const auto on_read = base::BindRepeating(
      &RunOnce, base::MakeRefCounted<ReadCallback>(std::move(callback)));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE, base::BindOnce(on_read, page), kMaxTimeToRead);
  content_extraction::GetInnerText(
      *frame, /*node_id=*/std::nullopt,
      base::BindOnce(
          [](SharedPage page, base::OnceCallback<void(SharedPage)> callback,
             std::unique_ptr<content_extraction::InnerTextResult> result) {
            if (result) {
              page.is_cut = result->inner_text.size() > kMaxPageSize;
              page.text = Cut(std::move(result->inner_text), kMaxPageSize);
            }
            std::move(callback).Run(std::move(page));
          },
          std::move(page), on_read));
}

std::string GetSelection(tabs::TabInterface* tab) {
  content::RenderWidgetHostView* const view =
      tab && CanShareTab(tab) ? tab->GetContents()->GetRenderWidgetHostView()
                              : nullptr;
  return view ? Cut(base::UTF16ToUTF8(view->GetSelectedText()),
                    kMaxSelectionSize)
              : std::string();
}

base::DictValue DescribeAction(BrowserWindowInterface* browser,
                               const ProposedAction& action,
                               const std::vector<std::string>& spaces) {
  base::ListValue items;
  for (tabs::TabInterface* const tab : GetTabs(browser, action.tabs)) {
    content::WebContents* const contents = tab->GetContents();
    items.Append(base::DictValue()
                     .Set("title", contents->GetTitle())
                     .Set("url", contents->GetLastCommittedURL().spec()));
  }
  for (const GURL& url : action.urls) {
    items.Append(base::DictValue().Set("title", "").Set("url", url.spec()));
  }

  std::string_view type;
  std::string name = action.name;
  switch (action.type) {
    case ProposedAction::Type::kGroup:
      type = "group";
      break;
    case ProposedAction::Type::kMove: {
      type = "move";
      const SpacesService* const service =
          SpacesServiceFactory::GetForProfile(browser->GetProfile());
      const std::optional<size_t> index =
          service ? service->GetIndex(spaces[action.space]) : std::nullopt;
      name = index ? base::UTF16ToUTF8(service->GetDisplayName(*index))
                   : std::string();
      break;
    }
    case ProposedAction::Type::kArchive:
      type = "archive";
      break;
    case ProposedAction::Type::kClose:
      type = "close";
      break;
    case ProposedAction::Type::kOpen:
      type = "open";
      break;
    case ProposedAction::Type::kBookmark:
      type = "bookmark";
      break;
  }
  return base::DictValue()
      .Set("type", type)
      .Set("name", name)
      .Set("items", std::move(items));
}

void RunAction(BrowserWindowInterface* browser,
               const ProposedAction& action,
               const std::vector<std::string>& spaces) {
  TabStripModel* const model = browser->GetTabStripModel();
  const std::vector<tabs::TabInterface*> tabs = GetTabs(browser, action.tabs);
  switch (action.type) {
    case ProposedAction::Type::kGroup:
      AddGroup(model, tabs, action.name);
      break;
    case ProposedAction::Type::kMove: {
      SpacesService* const service =
          SpacesServiceFactory::GetForProfile(browser->GetProfile());
      WindowSpaces* const window =
          service ? service->GetOrCreate(browser) : nullptr;
      if (window && !tabs.empty() &&
          service->GetIndex(spaces[action.space]).has_value()) {
        std::vector<tabs::TabHandle> handles;
        for (const tabs::TabInterface* const tab : tabs) {
          handles.push_back(tab->GetHandle());
        }
        window->MoveTabsTo(spaces[action.space], handles);
      }
      break;
    }
    case ProposedAction::Type::kArchive: {
      std::vector<tabs::TabHandle> handles;
      for (const tabs::TabInterface* const tab : tabs) {
        if (!tab->IsPinned()) {
          handles.push_back(tab->GetHandle());
        }
      }
      TabArchive::Archive(handles);
      break;
    }
    case ProposedAction::Type::kClose:
      for (tabs::TabInterface* const tab : tabs) {
        // Closing one of them may close others.
        const int index = model->GetIndexOfTab(tab);
        if (index != TabStripModel::kNoTab) {
          model->CloseWebContentsAt(index,
                                    TabCloseTypes::CLOSE_CREATE_HISTORICAL_TAB);
        }
      }
      break;
    case ProposedAction::Type::kOpen:
      for (const GURL& url : action.urls) {
        NavigateParams params(browser, url, ui::PAGE_TRANSITION_LINK);
        params.disposition = WindowOpenDisposition::kNewBackgroundTab;
        Navigate(&params);
      }
      break;
    case ProposedAction::Type::kBookmark:
      AddBookmarks(browser, tabs, action.name);
      break;
  }
}

}  // namespace munkin
