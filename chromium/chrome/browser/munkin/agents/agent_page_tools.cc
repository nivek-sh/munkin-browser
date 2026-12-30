// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_page_tools.h"

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>
#include <variant>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/third_party/icu/icu_utf.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/timed_callback.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "components/content_extraction/content/browser/inner_text.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kTimeToRead = base::Seconds(5);
constexpr base::TimeDelta kTimeBetweenLooks = base::Milliseconds(500);
constexpr int kDefaultSecondsToWait = 10;
constexpr int kDefaultMaxChars = 10'000;
// How much of a page comes when it opens.
constexpr size_t kMaxFirstChars = 3'000;

std::string GetString(const base::DictValue& arguments, std::string_view name) {
  const std::string* const value = arguments.FindString(name);
  return value ? *value : std::string();
}

PageError MakeTimeoutError() {
  return {"timeout", "The page isn't answering. Try again later."};
}

PageError MakeStaleError() {
  return {"stale_ref",
          "There's no element with this ref in the page anymore. Use "
          "page_snapshot to see what there is now."};
}

PageError MakeArgumentsError(std::string message) {
  return {"invalid_arguments", std::move(message)};
}

ScrollAction GetScroll(const base::DictValue& arguments) {
  using Direction = ScrollAction::Direction;
  ScrollAction scroll;
  const std::string direction = GetString(arguments, "direction");
  if (direction == "up") {
    scroll.direction = Direction::kUp;
  } else if (direction == "left") {
    scroll.direction = Direction::kLeft;
  } else if (direction == "right") {
    scroll.direction = Direction::kRight;
  }
  if (const std::optional<int> pixels = arguments.FindInt("pixels")) {
    scroll.amount = ScrollAction::Amount::kPixels;
    scroll.pixels = *pixels;
  } else if (GetString(arguments, "amount") == "end") {
    scroll.amount = ScrollAction::Amount::kEnd;
  }
  return scroll;
}

}  // namespace

struct AgentPageTools::Action {
  std::string page;
  // Empty if it has nothing to do with one.
  std::string ref;
  PageAction action;
};

struct AgentPageTools::Wait {
  std::string page;
  // Empty if it only waits.
  std::string text;
  // Whether it waits until it isn't there.
  bool is_until_gone = false;
  base::TimeTicks end;
};

AgentPageTools::AgentPageTools(
    AgentsService* service,
    AgentPages::GetPermissionsCallback get_permissions)
    : service_(*service),
      get_permissions_(get_permissions),
      pages_(service, get_permissions) {}

AgentPageTools::~AgentPageTools() = default;

void AgentPageTools::Call(const std::string& tool,
                          const base::DictValue& arguments,
                          ToolAnswer answer) {
  if (tool == "page_open") {
    Open(arguments, std::move(answer));
  } else if (tool == "page_close") {
    if (AgentPage* const page =
            FindPage(GetString(arguments, "page"), answer)) {
      base::DictValue about;
      about.Set("closed", page->id());
      pages_.ClosePage(page);
      answer.Succeed(about);
    }
  } else if (tool == "page_navigate") {
    Navigate(arguments, std::move(answer));
  } else if (tool == "page_snapshot") {
    Describe(arguments, std::move(answer));
  } else if (tool == "page_text") {
    ReadText(arguments, std::move(answer));
  } else if (tool == "page_screenshot") {
    TakePicture(arguments, std::move(answer));
  } else if (tool == "click") {
    Act(arguments,
        ClickAction{.is_right = GetString(arguments, "button") == "right",
                    .is_double = arguments.FindBool("double").value_or(false)},
        std::move(answer));
  } else if (tool == "type") {
    Act(arguments,
        TypeAction{.text = GetString(arguments, "text"),
                   .appends = GetString(arguments, "mode") == "append",
                   .submits = arguments.FindBool("submit").value_or(false)},
        std::move(answer));
  } else if (tool == "select_option") {
    const std::string* const value = arguments.FindString("value");
    const std::string* const label = arguments.FindString("label");
    if (!value == !label) {
      answer.Fail(MakeArgumentsError("Use either value or label."));
      return;
    }
    Act(arguments,
        SelectAction{.option = value ? *value : *label, .is_value = !!value},
        std::move(answer));
  } else if (tool == "press_key") {
    Act(arguments, KeyAction{.key = GetString(arguments, "key")},
        std::move(answer));
  } else if (tool == "scroll") {
    Act(arguments, GetScroll(arguments), std::move(answer));
  } else if (tool == "hover") {
    Act(arguments, HoverAction(), std::move(answer));
  } else if (tool == "wait_for") {
    WaitFor(arguments, std::move(answer));
  } else {
    answer.Fail("unknown_tool", "Munkin doesn't have this tool.");
  }
}

std::optional<AgentPageTools::View> AgentPageTools::FindView(
    const std::string& id,
    ToolAnswer& answer) {
  if (id.starts_with('t')) {
    return FindTab(id, answer);
  }
  AgentPage* const page = FindPage(id, answer);
  if (!page) {
    return std::nullopt;
  }
  if (!page->web_contents()->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    answer.Fail("page_gone",
                "The page has failed. Use page_navigate to load it again.");
    return std::nullopt;
  }
  return View{.id = id,
              .space = page->space(),
              .contents = page->web_contents(),
              .driver = &page->driver(),
              .page = page};
}

AgentPage* AgentPageTools::FindPage(const std::string& id, ToolAnswer& answer) {
  if (id.starts_with('t')) {
    answer.Fail("page_not_allowed",
                "This is a tab of the person, and you can only read them. Use "
                "page_open to have a page of your own at the same address.");
    return nullptr;
  }
  AgentPage* const page = pages_.Find(id);
  if (!page) {
    answer.Fail("page_gone",
                "There's no page with this id. Use tabs_list to see the ones "
                "that there are.");
    return nullptr;
  }
  answer.SetPlace(page->space(), page->web_contents()->GetLastCommittedURL());
  return page;
}

std::optional<AgentPageTools::View> AgentPageTools::FindTab(
    const std::string& id,
    ToolAnswer& answer) {
  int handle = 0;
  const AgentProfile* const permissions = get_permissions_.Run();
  std::optional<AgentTab> tab;
  if (permissions &&
      base::StringToInt(std::string_view(id).substr(1), &handle)) {
    tab = FindAgentTab(service_->profile(), *permissions,
                       service_->settings().blocked_sites(), handle);
  }
  if (!tab) {
    // The same for the ones that it can't know about.
    answer.Fail("page_gone",
                "There's no tab with this id. Use tabs_list to see the ones "
                "that are open.");
    return std::nullopt;
  }
  answer.SetPlace(tab->space, tab->url);
  if (tab->decision != SiteDecision::kAllowed) {
    answer.Fail("site_not_allowed",
                "The person doesn't let you read this site. They can add it to "
                "your agent profile in the settings of Munkin.");
    return std::nullopt;
  }
  content::WebContents* const contents = tab->tab->GetContents();
  if (!contents->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    answer.Fail("page_asleep",
                "The tab is asleep to save memory. The person has to open it "
                "before you can read it.");
    return std::nullopt;
  }
  return View{.id = id,
              .space = tab->space,
              .contents = contents,
              .driver = GetTabDriver(contents),
              .page = nullptr};
}

PageDriver* AgentPageTools::GetTabDriver(content::WebContents* contents) {
  std::erase_if(tabs_,
                [](const auto& tab) { return !tab.second->web_contents(); });
  std::unique_ptr<PageDriver>& driver = tabs_[contents];
  if (!driver) {
    // The frames of a tab follow the rules of its space.
    driver = std::make_unique<PageDriver>(
        contents,
        base::BindRepeating(
            [](AgentPageTools* tools, content::WebContents* contents,
               const GURL& url) {
              const AgentProfile* const permissions =
                  tools->get_permissions_.Run();
              tabs::TabInterface* const tab =
                  tabs::TabInterface::MaybeGetFromContents(contents);
              return permissions && tab &&
                     DecideTab(url, TabSpaces::GetSpace(tab), *permissions,
                               tools->service_->settings().blocked_sites()) ==
                         SiteDecision::kAllowed;
            },
            // The driver doesn't use them after either of them is gone.
            base::Unretained(this), base::Unretained(contents)));
  }
  return driver.get();
}

base::DictValue AgentPageTools::GetAbout(const View& view) {
  base::DictValue about =
      base::DictValue()
          .Set("page", view.id)
          .Set("title",
               CleanPageText(base::UTF16ToUTF8(view.contents->GetTitle())))
          .Set("url", view.contents->GetLastCommittedURL().spec());
  if (view.page) {
    base::ListValue events = view.page->TakeEvents();
    if (!events.empty()) {
      about.Set("events", std::move(events));
    }
  }
  return about;
}

void AgentPageTools::Open(const base::DictValue& arguments, ToolAnswer answer) {
  const std::string space = GetString(arguments, "space");
  const GURL url(GetString(arguments, "url"));
  answer.SetPlace(space, url);
  std::optional<PageError> error = pages_.CheckSpace(space);
  if (!error) {
    error = pages_.CheckUrl(space, url);
  }
  if (error) {
    answer.Fail(*error);
    return;
  }
  const base::expected<AgentPage*, PageError> page = pages_.Open(space);
  if (!page.has_value()) {
    answer.Fail(page.error());
    return;
  }
  PageDriver& driver = page.value()->driver();
  driver.Enqueue(base::BindOnce(
      [](PageDriver* driver, const GURL& url,
         base::OnceCallback<void(base::ScopedClosureRunner,
                                 std::optional<PageError>)> on_navigated,
         base::ScopedClosureRunner done) {
        driver->Navigate(
            url, base::BindOnce(std::move(on_navigated), std::move(done)));
      },
      // It's the one that runs it.
      base::Unretained(&driver), url,
      base::BindOnce(&AgentPageTools::OnNavigated, weak_factory_.GetWeakPtr(),
                     page.value()->id(), /*is_new=*/true, std::move(answer))));
}

void AgentPageTools::Navigate(const base::DictValue& arguments,
                              ToolAnswer answer) {
  AgentPage* const page = FindPage(GetString(arguments, "page"), answer);
  if (!page) {
    return;
  }
  const std::string* const address = arguments.FindString("url");
  const std::string action = GetString(arguments, "action");
  if (!address == action.empty()) {
    answer.Fail(MakeArgumentsError("Use either url or action."));
    return;
  }
  const GURL url(address ? *address : std::string());
  if (address) {
    if (const std::optional<PageError> error =
            pages_.CheckUrl(page->space(), url)) {
      answer.Fail(*error);
      return;
    }
  }
  const int offset = action == "back" ? -1 : action == "forward" ? 1 : 0;
  page->driver().Enqueue(base::BindOnce(
      [](AgentPage* page, bool has_url, const GURL& url, int offset,
         base::OnceCallback<void(base::ScopedClosureRunner,
                                 std::optional<PageError>)> on_navigated,
         base::ScopedClosureRunner done) {
        page->ForgetBlockedUrl();
        PageDriver::DoneCallback callback =
            base::BindOnce(std::move(on_navigated), std::move(done));
        if (has_url) {
          page->driver().Navigate(url, std::move(callback));
        } else {
          page->driver().Navigate(offset, std::move(callback));
        }
      },
      // It owns the driver, which is the one that runs it.
      base::Unretained(page), !!address, url, offset,
      base::BindOnce(&AgentPageTools::OnNavigated, weak_factory_.GetWeakPtr(),
                     page->id(), /*is_new=*/false, std::move(answer))));
}

void AgentPageTools::OnNavigated(const std::string& id,
                                 bool is_new,
                                 ToolAnswer answer,
                                 base::ScopedClosureRunner done,
                                 std::optional<PageError> error) {
  AgentPage* const page = FindPage(id, answer);
  if (!page) {
    return;
  }
  if (!error) {
    DescribeNow(id, {.max_chars = kMaxFirstChars}, std::move(answer),
                std::move(done));
    return;
  }
  const GURL blocked = page->blocked_url();
  if (error->code == "not_loaded" && !blocked.is_empty()) {
    answer.SetPlace(page->space(), blocked);
    // The page has sent it there. The person may have just allowed it.
    if (std::optional<PageError> not_allowed =
            pages_.CheckUrl(page->space(), blocked)) {
      error = std::move(not_allowed);
    }
  }
  // With a timeout, there may be something to see anyway.
  if (is_new && error->code != "timeout") {
    pages_.ClosePage(page);
  } else if (is_new) {
    error->message += base::StrCat({" The page is ", id, "."});
  }
  answer.Fail(*error);
}

void AgentPageTools::Describe(const base::DictValue& arguments,
                              ToolAnswer answer) {
  PageTextOptions options;
  options.is_full = GetString(arguments, "mode") == "full";
  options.max_chars = arguments.FindInt("max_chars").value_or(kDefaultMaxChars);
  if (const std::string* const start = arguments.FindString("start")) {
    options.start = ParsePageRef(*start);
    if (!options.start) {
      answer.Fail(MakeStaleError());
      return;
    }
  }
  const std::optional<View> view =
      FindView(GetString(arguments, "page"), answer);
  if (!view) {
    return;
  }
  PageDriver::Task describe =
      base::BindOnce(&AgentPageTools::DescribeNow, weak_factory_.GetWeakPtr(),
                     view->id, options, std::move(answer));
  if (!view->page) {
    view->driver->Enqueue(std::move(describe));
    return;
  }
  view->driver->Enqueue(base::BindOnce(
      [](PageDriver* driver, PageDriver::Task describe,
         base::ScopedClosureRunner done) {
        driver->WaitIfLoading(
            base::BindOnce(std::move(describe), std::move(done)));
      },
      // It's the one that runs it.
      base::Unretained(view->driver), std::move(describe)));
}

void AgentPageTools::DescribeNow(const std::string& id,
                                 const PageTextOptions& options,
                                 ToolAnswer answer,
                                 base::ScopedClosureRunner done) {
  if (const std::optional<View> view = FindView(id, answer)) {
    view->driver->Describe(
        base::BindOnce(&AgentPageTools::OnDescribed, weak_factory_.GetWeakPtr(),
                       id, options, std::move(answer), std::move(done)));
  }
}

void AgentPageTools::OnDescribed(const std::string& id,
                                 const PageTextOptions& options,
                                 ToolAnswer answer,
                                 base::ScopedClosureRunner done,
                                 std::optional<PageTree> tree) {
  const std::optional<View> view = FindView(id, answer);
  if (!view) {
    return;
  }
  if (!tree) {
    answer.Fail(MakeTimeoutError());
    return;
  }
  std::optional<std::string> text =
      tree->Describe(options, view->driver->refs());
  if (!text) {
    answer.Fail(MakeStaleError());
    return;
  }
  answer.Succeed(GetAbout(*view), std::move(text));
}

void AgentPageTools::ReadText(const base::DictValue& arguments,
                              ToolAnswer answer) {
  const std::optional<View> view =
      FindView(GetString(arguments, "page"), answer);
  if (!view) {
    return;
  }
  const auto on_read = AnswerBefore(
      kTimeToRead,
      base::BindOnce(
          &AgentPageTools::OnTextRead, weak_factory_.GetWeakPtr(), view->id,
          std::max(arguments.FindInt("offset").value_or(0), 0),
          std::max(arguments.FindInt("max_chars").value_or(kDefaultMaxChars),
                   1),
          std::move(answer)));
  content_extraction::GetInnerText(
      *view->contents->GetPrimaryMainFrame(), /*node_id=*/std::nullopt,
      base::BindOnce([](std::unique_ptr<content_extraction::InnerTextResult>
                            result) {
        return result ? std::make_optional(std::move(result->inner_text))
                      : std::nullopt;
      }).Then(on_read));
}

void AgentPageTools::OnTextRead(const std::string& id,
                                int offset,
                                int max_chars,
                                ToolAnswer answer,
                                std::optional<std::string> text) {
  // It may be in another page now, or the person may have changed what the
  // agent can read.
  const std::optional<View> view = FindView(id, answer);
  if (!view) {
    return;
  }
  if (!text) {
    answer.Fail(MakeTimeoutError());
    return;
  }
  const std::u16string all = base::UTF8ToUTF16(*text);
  const auto to_boundary = [&](size_t position) {
    position = std::min(position, all.size());
    return position > 0 && position < all.size() &&
                   CBU16_IS_TRAIL(all[position])
               ? position - 1
               : position;
  };
  const size_t start = to_boundary(offset);
  size_t end = to_boundary(start + max_chars);
  if (end == start) {
    end = std::min(start + 2, all.size());
  }
  base::DictValue about = GetAbout(*view);
  about.Set("total_chars", static_cast<int>(all.size()));
  about.Set("offset", static_cast<int>(start));
  about.Set("next_offset", end < all.size() ? base::Value(static_cast<int>(end))
                                            : base::Value());
  answer.Succeed(about, base::UTF16ToUTF8(all.substr(start, end - start)));
}

void AgentPageTools::TakePicture(const base::DictValue& arguments,
                                 ToolAnswer answer) {
  const std::optional<View> view =
      FindView(GetString(arguments, "page"), answer);
  if (!view) {
    return;
  }
  const std::string* const ref = arguments.FindString("ref");
  view->driver->Enqueue(base::BindOnce(
      [](PageDriver* driver,
         base::OnceCallback<void(base::ScopedClosureRunner,
                                 std::optional<PageTree>)> on_described,
         base::ScopedClosureRunner done) {
        driver->Describe(
            base::BindOnce(std::move(on_described), std::move(done)));
      },
      // It's the one that runs it.
      base::Unretained(view->driver),
      base::BindOnce(&AgentPageTools::OnDescribedForPicture,
                     weak_factory_.GetWeakPtr(), view->id,
                     ref ? std::make_optional(*ref) : std::nullopt,
                     std::move(answer))));
}

void AgentPageTools::OnDescribedForPicture(const std::string& id,
                                           std::optional<std::string> ref,
                                           ToolAnswer answer,
                                           base::ScopedClosureRunner done,
                                           std::optional<PageTree> tree) {
  const std::optional<View> view = FindView(id, answer);
  if (!view) {
    return;
  }
  if (!tree) {
    // Without it, there's no way to know what the picture can't have.
    answer.Fail(MakeTimeoutError());
    return;
  }
  std::optional<gfx::Rect> bounds;
  if (ref) {
    const std::optional<int> number = ParsePageRef(*ref);
    const PageElement* const element = number ? tree->Find(*number) : nullptr;
    if (!element) {
      answer.Fail(MakeStaleError());
      return;
    }
    if (element->bounds.IsEmpty()) {
      answer.Fail("not_actionable",
                  "The element isn't in view. Use scroll to get to it, or take "
                  "a picture of the whole view.");
      return;
    }
    bounds = element->bounds;
  }
  view->driver->TakePicture(bounds, tree->hidden_bounds(),
                            base::BindOnce(&AgentPageTools::OnPictureTaken,
                                           weak_factory_.GetWeakPtr(), id,
                                           std::move(answer), std::move(done)));
}

void AgentPageTools::OnPictureTaken(
    const std::string& id,
    ToolAnswer answer,
    base::ScopedClosureRunner done,
    std::optional<std::vector<uint8_t>> picture) {
  const std::optional<View> view = FindView(id, answer);
  if (!view) {
    return;
  }
  if (!picture) {
    answer.Fail("timeout",
                "It hasn't been possible to take the picture. Try again later, "
                "or use page_snapshot.");
    return;
  }
  answer.Succeed(GetAbout(*view), std::nullopt, std::move(picture));
}

void AgentPageTools::Act(const base::DictValue& arguments,
                         PageAction page_action,
                         ToolAnswer answer) {
  AgentPage* const page = FindPage(GetString(arguments, "page"), answer);
  if (!page) {
    return;
  }
  std::string ref = GetString(arguments, "ref");
  if (ref.empty() && !std::holds_alternative<KeyAction>(page_action) &&
      !std::holds_alternative<ScrollAction>(page_action)) {
    answer.Fail(MakeArgumentsError("It needs ref."));
    return;
  }
  page->driver().Enqueue(base::BindOnce(
      [](PageDriver* driver,
         base::OnceCallback<void(base::ScopedClosureRunner,
                                 std::optional<PageTree>)> on_described,
         base::ScopedClosureRunner done) {
        driver->Describe(
            base::BindOnce(std::move(on_described), std::move(done)));
      },
      // It's the one that runs it.
      base::Unretained(&page->driver()),
      base::BindOnce(&AgentPageTools::OnDescribedToAct,
                     weak_factory_.GetWeakPtr(),
                     Action{.page = page->id(),
                            .ref = std::move(ref),
                            .action = std::move(page_action)},
                     std::move(answer))));
}

void AgentPageTools::OnDescribedToAct(Action action,
                                      ToolAnswer answer,
                                      base::ScopedClosureRunner done,
                                      std::optional<PageTree> tree) {
  const std::optional<View> view = FindView(action.page, answer);
  if (!view) {
    return;
  }
  if (!tree) {
    answer.Fail(MakeTimeoutError());
    return;
  }
  std::optional<PageNode> node;
  if (!action.ref.empty()) {
    const std::optional<int> ref = ParsePageRef(action.ref);
    const PageElement* const element = ref ? tree->Find(*ref) : nullptr;
    PageRefs& refs = view->driver->refs();
    if (!element || refs.GetLabel(*ref).empty()) {
      answer.Fail(MakeStaleError());
      return;
    }
    if (element->label != refs.GetLabel(*ref)) {
      // The page uses the same element for something else. It has to decide
      // again, knowing it.
      refs.SetLabel(*ref, element->label);
      answer.Fail(
          "stale_ref",
          base::StrCat({"The page has changed, and ", action.ref,
                        " is now: ", element->label,
                        ". If it's still what you want, do it again."}));
      return;
    }
    if (element->is_secret &&
        !std::holds_alternative<ScrollAction>(action.action)) {
      answer.Fail("password_field",
                  "You can't use the fields for passwords, cards and codes. "
                  "Ask the person to do it.");
      return;
    }
    node = element->node;
  }
  view->driver->Act(
      node ? &*node : nullptr, action.action,
      base::BindOnce(&AgentPageTools::OnActed, weak_factory_.GetWeakPtr(),
                     action.page, *std::move(tree), std::move(answer),
                     std::move(done)));
}

void AgentPageTools::OnActed(const std::string& id,
                             PageTree before,
                             ToolAnswer answer,
                             base::ScopedClosureRunner done,
                             std::optional<PageError> error) {
  if (error) {
    answer.Fail(*error);
    return;
  }
  if (const std::optional<View> view = FindView(id, answer)) {
    view->driver->Describe(base::BindOnce(
        &AgentPageTools::OnDescribedAfter, weak_factory_.GetWeakPtr(), id,
        std::move(before), std::move(answer), std::move(done)));
  }
}

void AgentPageTools::OnDescribedAfter(const std::string& id,
                                      PageTree before,
                                      ToolAnswer answer,
                                      base::ScopedClosureRunner done,
                                      std::optional<PageTree> after) {
  const std::optional<View> view = FindView(id, answer);
  if (!view) {
    return;
  }
  base::DictValue about = GetAbout(*view);
  if (after) {
    // So that it knows whether to look at it again.
    about.Set("changed_lines", after->CountChanges(before));
  }
  answer.Succeed(about);
}

void AgentPageTools::WaitFor(const base::DictValue& arguments,
                             ToolAnswer answer) {
  const std::string* const text = arguments.FindString("text");
  const std::string* const text_gone = arguments.FindString("text_gone");
  const std::optional<int> seconds = arguments.FindInt("seconds");
  if ((text && text_gone) || (!text && !text_gone && !seconds)) {
    answer.Fail(
        MakeArgumentsError("Use one of text and text_gone, or only seconds."));
    return;
  }
  Wait wait{.page = GetString(arguments, "page"),
            .text = text        ? *text
                    : text_gone ? *text_gone
                                : std::string(),
            .is_until_gone = !!text_gone,
            .end = base::TimeTicks::Now() +
                   base::Seconds(seconds.value_or(kDefaultSecondsToWait))};
  if ((text || text_gone) && wait.text.empty()) {
    answer.Fail(MakeArgumentsError("The text can't be empty."));
    return;
  }
  // It doesn't take turns with the rest: something else can be what makes the
  // text appear.
  CheckWait(std::move(wait), std::move(answer));
}

void AgentPageTools::CheckWait(Wait wait, ToolAnswer answer) {
  const std::optional<View> view = FindView(wait.page, answer);
  if (!view) {
    return;
  }
  if (!wait.text.empty()) {
    view->driver->Describe(base::BindOnce(&AgentPageTools::OnDescribedToWait,
                                          weak_factory_.GetWeakPtr(),
                                          std::move(wait), std::move(answer)));
    return;
  }
  const base::TimeDelta left = wait.end - base::TimeTicks::Now();
  if (!left.is_positive()) {
    answer.Succeed(GetAbout(*view));
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AgentPageTools::CheckWait, weak_factory_.GetWeakPtr(),
                     std::move(wait), std::move(answer)),
      left);
}

void AgentPageTools::OnDescribedToWait(Wait wait,
                                       ToolAnswer answer,
                                       std::optional<PageTree> tree) {
  const std::optional<View> view = FindView(wait.page, answer);
  if (!view) {
    return;
  }
  if (tree && tree->HasText(wait.text) != wait.is_until_gone) {
    answer.Succeed(GetAbout(*view));
    return;
  }
  if (base::TimeTicks::Now() >= wait.end) {
    answer.Fail("timeout", wait.is_until_gone ? "The text is still there."
                                              : "The text hasn't appeared.");
    return;
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AgentPageTools::CheckWait, weak_factory_.GetWeakPtr(),
                     std::move(wait), std::move(answer)),
      kTimeBetweenLooks);
}

std::string FormatTabId(int handle) {
  return base::StrCat({"t", base::NumberToString(handle)});
}

}  // namespace munkin
