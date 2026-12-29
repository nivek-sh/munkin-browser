// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/window_provider.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/string_search.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/escape.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/accelerator_table.h"
#include "chrome/browser/ui/browser_commands.h"
#include "chrome/browser/ui/browser_shortcuts/browser_shortcut_metadata.h"
#include "chrome/browser/ui/browser_window.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/browser/ui/munkin/archive/archive_menu.h"
#include "chrome/browser/ui/munkin/archive/archive_service.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/grit/generated_resources.h"
#include "components/omnibox/browser/actions/omnibox_action.h"
#include "components/omnibox/browser/autocomplete_input.h"
#include "components/omnibox/browser/autocomplete_match.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/text_utils.h"
#include "ui/gfx/vector_icon_types.h"

namespace munkin {

namespace {

// Between the pages that are visited often and the rest.
constexpr int kTabRelevance = 1250;
constexpr int kArchivedRelevance = 1245;
constexpr int kSpaceRelevance = 1240;
constexpr int kCommandRelevance = 1230;

constexpr size_t kMaxTabs = 3;
constexpr size_t kMaxArchived = 3;
constexpr size_t kMaxSpaces = 2;
constexpr size_t kMaxCommands = 2;

// With fewer letters almost every action would match.
constexpr size_t kMinCommandLength = 3;

class WindowAction : public OmniboxAction {
 public:
  WindowAction(const std::u16string& hint,
               const gfx::VectorIcon& icon,
               base::RepeatingClosure on_chosen,
               base::RepeatingClosure callback)
      : OmniboxAction(LabelStrings(hint, hint, std::u16string(), hint), GURL()),
        icon_(icon),
        on_chosen_(std::move(on_chosen)),
        callback_(std::move(callback)) {}

  // OmniboxAction:
  void Execute(ExecutionContext& context) const override {
    on_chosen_.Run();
    // The search still has to finish and close.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                             callback_);
  }
#if defined(SUPPORT_PEDALS_VECTOR_ICONS)
  const gfx::VectorIcon& GetVectorIcon() const override { return *icon_; }
#endif

 private:
  ~WindowAction() override = default;

  const raw_ref<const gfx::VectorIcon> icon_;
  const base::RepeatingClosure on_chosen_;
  const base::RepeatingClosure callback_;
};

bool Matches(const std::vector<std::u16string>& words, std::u16string_view in) {
  return std::ranges::all_of(words, [in](const std::u16string& word) {
    return base::i18n::StringSearchIgnoringCaseAndAccents(word, in, nullptr,
                                                          nullptr);
  });
}

// Returns `url` without what says little about it.
std::u16string GetAddress(const GURL& url) {
  return url_formatter::FormatUrl(
      url,
      url_formatter::kFormatUrlOmitDefaults |
          url_formatter::kFormatUrlOmitHTTPS |
          url_formatter::kFormatUrlOmitTrivialSubdomains,
      base::UnescapeRule::SPACES, nullptr, nullptr, nullptr);
}

void ActivateTab(tabs::TabHandle handle) {
  tabs::TabInterface* const tab = handle.Get();
  if (!tab) {
    return;
  }
  BrowserWindowInterface* const browser = tab->GetBrowserWindowInterface();
  TabStripModel* const model = browser->GetTabStripModel();
  model->ActivateTabAt(model->GetIndexOfTab(tab));
  browser->GetWindow()->Activate();
}

void OpenArchived(base::WeakPtr<BrowserWindowInterface> browser,
                  base::WeakPtr<ArchiveService> archive,
                  const std::string& item) {
  if (browser && archive) {
    archive->Open(item, browser.get(), ArchiveService::Show::kNow);
  }
}

void ShowSpace(base::WeakPtr<BrowserWindowInterface> browser,
               const std::string& space) {
  if (!browser) {
    return;
  }
  auto* const service =
      SpacesServiceFactory::GetForProfile(browser->GetProfile());
  if (service && service->GetIndex(space)) {
    service->GetOrCreate(browser.get())->SwitchTo(space);
  }
}

void RunCommand(base::WeakPtr<BrowserWindowInterface> browser, int command) {
  if (browser) {
    chrome::ExecuteCommand(browser.get(), command);
  }
}

}  // namespace

WindowProvider::WindowProvider(BrowserWindowInterface* browser,
                               base::RepeatingClosure on_chosen)
    : AutocompleteProvider(AutocompleteProvider::Type::kBuiltin),
      browser_(*browser),
      on_chosen_(std::move(on_chosen)) {}

WindowProvider::~WindowProvider() = default;

void WindowProvider::Start(const AutocompleteInput& input,
                           bool minimal_changes) {
  matches_.clear();
  if (input.IsZeroSuggest() || input.in_keyword_mode()) {
    return;
  }
  const Words words =
      base::SplitString(input.text(), base::kWhitespaceUTF16,
                        base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  if (words.empty()) {
    return;
  }
  AddTabs(words);
  AddArchived(words);
  AddSpaces(words);
  if (input.text().size() >= kMinCommandLength) {
    AddCommands(words);
  }
}

void WindowProvider::AddTabs(const Words& words) {
  size_t count = 0;
  std::set<GURL> addresses;
  const tabs::TabInterface* const active =
      browser_->GetTabStripModel()->GetActiveTab();
  for (BrowserWindowInterface* const window : GetAllBrowserWindowInterfaces()) {
    if (window->GetProfile() != browser_->GetProfile() ||
        window->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
      continue;
    }
    for (tabs::TabInterface* const tab : *window->GetTabStripModel()) {
      content::WebContents* const page = tab->GetContents();
      if (tab == active || !page) {
        continue;
      }
      const std::u16string address = GetAddress(page->GetVisibleURL());
      const std::u16string& title =
          page->GetTitle().empty() ? address : page->GetTitle();
      if (!Matches(words, title + u" " + address)) {
        continue;
      }
      // Not `kOpenTab`, which would also win over what Enter opens when both
      // are the same page.
      AutocompleteMatch match = CreateMatch(
          omnibox::AutocompleteMatchType::kHistoryTitle, kTabRelevance - count,
          title, title == address ? std::u16string() : address,
          base::MakeRefCounted<WindowAction>(
              title, vector_icons::kSearchIcon, on_chosen_,
              base::BindRepeating(&ActivateTab, tab->GetHandle())));
      // For its icon, and to join it with the suggestion to visit the same
      // page. More tabs with that page stay apart, as each can be in its own
      // space.
      match.destination_url = page->GetVisibleURL();
      if (addresses.insert(match.destination_url).second) {
        match.stripped_destination_url = GURL();
      }
      matches_.push_back(std::move(match));
      if (++count == kMaxTabs) {
        return;
      }
    }
  }
}

void WindowProvider::AddArchived(const Words& words) {
  ArchiveService* const archive =
      ArchiveServiceFactory::GetForProfile(browser_->GetProfile());
  if (!archive) {
    return;
  }
  size_t count = 0;
  for (const ArchivedItem* const item :
       archive->GetItems(/*space=*/std::string())) {
    const std::u16string name = GetArchivedItemName(*item);
    const std::u16string address = GetAddress(item->url);
    if (!Matches(words, name + u" " + address)) {
      continue;
    }
    AutocompleteMatch match = CreateMatch(
        omnibox::AutocompleteMatchType::kHistoryTitle,
        kArchivedRelevance - count, name,
        l10n_util::GetStringFUTF16(IDS_MUNKIN_SEARCH_ARCHIVED, address),
        base::MakeRefCounted<WindowAction>(
            name, vector_icons::kSearchIcon, on_chosen_,
            base::BindRepeating(&OpenArchived, browser_->GetWeakPtr(),
                                archive->GetWeakPtr(), item->id)));
    // For its icon.
    match.destination_url = item->url;
    if (item->type == ArchivedItem::Type::kTab) {
      // To join it with the suggestion to visit the same page.
      match.stripped_destination_url = GURL();
    }
    matches_.push_back(std::move(match));
    if (++count == kMaxArchived) {
      return;
    }
  }
}

void WindowProvider::AddSpaces(const Words& words) {
  auto* const service =
      SpacesServiceFactory::GetForProfile(browser_->GetProfile());
  const WindowSpaces* const window =
      service ? service->GetOrCreate(&browser_.get()) : nullptr;
  if (!window) {
    return;
  }
  size_t count = 0;
  for (size_t i = 0; i < service->spaces().size() && count < kMaxSpaces; ++i) {
    const Space& space = service->spaces()[i];
    const std::u16string name = service->GetDisplayName(i);
    if (space.id == window->active_space() || !Matches(words, name)) {
      continue;
    }
    matches_.push_back(CreateMatch(
        omnibox::AutocompleteMatchType::kPedal, kSpaceRelevance - count++, name,
        l10n_util::GetStringUTF16(IDS_MUNKIN_SEARCH_SPACE),
        base::MakeRefCounted<WindowAction>(
            name, *GetSpaceIcon(space.icon).icon, on_chosen_,
            base::BindRepeating(&ShowSpace, browser_->GetWeakPtr(),
                                space.id))));
  }
}

void WindowProvider::AddCommands(const Words& words) {
  const PrefService* const prefs = browser_->GetProfile()->GetPrefs();
  std::vector<int> commands =
      browser_shortcuts::GetBrowserShortcutCommandsWithoutDefault(prefs);
  for (const AcceleratorMapping& mapping : GetAcceleratorList()) {
    commands.push_back(mapping.command_id);
  }

  size_t count = 0;
  std::set<std::u16string> seen;
  for (const int command : commands) {
    const std::optional<browser_shortcuts::BrowserShortcutCommandLabel> label =
        browser_shortcuts::GetBrowserShortcutCommandLabel(command, prefs);
    if (!label || !chrome::IsCommandEnabled(&browser_.get(), command)) {
      continue;
    }
    const std::u16string name = gfx::RemoveAccelerator(
        label->replacement
            ? l10n_util::GetStringFUTF16(label->message_id, *label->replacement)
            : l10n_util::GetStringUTF16(label->message_id));
    if (!Matches(words, name) || !seen.insert(name).second) {
      continue;
    }
    ui::Accelerator keys;
    const bool has_keys = BrowserView::GetBrowserViewForBrowser(&browser_.get())
                              ->GetAcceleratorForCommandId(command, &keys);
    matches_.push_back(CreateMatch(
        omnibox::AutocompleteMatchType::kPedal, kCommandRelevance - count++,
        name, has_keys ? keys.GetShortcutText() : std::u16string(),
        base::MakeRefCounted<WindowAction>(
            name, vector_icons::kSettingsIcon, on_chosen_,
            base::BindRepeating(&RunCommand, browser_->GetWeakPtr(),
                                command))));
    if (count == kMaxCommands) {
      return;
    }
  }
}

AutocompleteMatch WindowProvider::CreateMatch(
    omnibox::AutocompleteMatchType type,
    int relevance,
    const std::u16string& title,
    const std::u16string& detail,
    scoped_refptr<OmniboxAction> action) {
  AutocompleteMatch match(this, relevance, /*deletable=*/false, type);
  match.contents = AutocompleteMatch::SanitizeString(title);
  match.contents_class = {{0, ACMatchClassification::NONE}};
  match.fill_into_edit = match.contents;
  if (!detail.empty()) {
    // As in the pages, the title is the description, and they swap when shown.
    match.description = std::exchange(
        match.contents, AutocompleteMatch::SanitizeString(detail));
    match.description_class = {{0, ACMatchClassification::NONE}};
  }
  match.transition = ui::PAGE_TRANSITION_GENERATED;
  match.takeover_action = std::move(action);
  // So that it isn't taken for a duplicate of another suggestion.
  match.stripped_destination_url =
      GURL("munkin://suggestion/" + base::NumberToString(relevance));
  return match;
}

}  // namespace munkin
