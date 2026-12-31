// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_page_tools.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <utility>
#include <variant>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/i18n/time_formatting.h"
#include "base/numerics/safe_conversions.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/third_party/icu/icu_utf.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/agent_files.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_tabs.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_guard.h"
#include "chrome/browser/munkin/agents/sensitive_actions.h"
#include "chrome/browser/munkin/agents/timed_callback.h"
#include "chrome/browser/ui/munkin/spaces/tab_spaces.h"
#include "components/content_extraction/content/browser/inner_text.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace munkin {

namespace {

constexpr auto kReadingTools = std::to_array<std::string_view>(
    {"page_snapshot", "page_text", "page_screenshot", "wait_for"});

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

PageError MakeNoFilesError() {
  return {"file_not_allowed",
          "The person doesn't let you upload files. Leave it for them, and say "
          "so."};
}

PageError MakeStaleError() {
  return {"stale_ref",
          "There's no element with this ref in the page anymore. Use "
          "page_snapshot to see what there is now."};
}

PageError MakePendingError() {
  return {
      "pending_approval",
      "The person hasn't answered yet, and they have ten minutes. Go on "
      "with something else in the meantime, or call the tool again with the "
      "same arguments to wait for them."};
}

// Returns why the agent can't do what it has asked with `question`.
PageError GetRefusal(const AgentQuestion& question, const AgentAnswer& answer) {
  using Kind = AgentQuestion::Kind;
  using State = AgentAnswer::State;
  switch (answer.state) {
    case State::kWaiting:
      return MakePendingError();
    case State::kBusy:
      return {"pending_approval",
              "The person has another question of yours to answer first. Try "
              "again once they have."};
    case State::kPaused:
      return {"paused", std::string(kPausedMessage)};
    case State::kExpired:
      return {"pending_approval",
              "Nobody has answered, and the question is gone."};
    case State::kAnswered:
      break;
  }
  switch (question.kind) {
    case Kind::kVisit:
    case Kind::kFrame:
    case Kind::kRead:
      return MakeSiteError(question.url.host());
    case Kind::kUpload:
      return {"file_not_allowed",
              "The person has said no. Don't ask for it again."};
    case Kind::kHelp:
      return {"action_not_allowed",
              "The person isn't going to do it. Go on without it, or say that "
              "you can't."};
    default:
      return {"action_not_allowed",
              "The person has said no. Don't look for another way to do it."};
  }
}

// Whether `action` is one of the ones that the person has to allow. `element`
// is the one that it's on, or null.
bool IsSensitive(const PageTree& tree,
                 const PageElement* element,
                 const PageAction& action) {
  const auto is_submit = [&] {
    // Without an element, the agent can't know where it is.
    return element ? IsSensitiveToSubmit(tree, *element) : tree.has_card();
  };
  if (const auto* const click = std::get_if<ClickAction>(&action)) {
    return !click->is_right && element && IsSensitiveToClick(tree, *element);
  }
  if (const auto* const type = std::get_if<TypeAction>(&action)) {
    return (type->submits ||
            type->text.find_first_of("\r\n") != std::string::npos) &&
           is_submit();
  }
  if (const auto* const key = std::get_if<KeyAction>(&action)) {
    return key->key == "Enter" ||
                   (key->key == "Space" &&
                    !(element && element->use == PageElement::Use::kField))
               ? is_submit()
               : false;
  }
  return false;
}

// What an agent asks to upload.
struct FoundFile {
  AgentFile file;
  // Whether the person lets it go without asking.
  bool is_listed = false;
};

// `text` is a name from ListAgentFiles(), or a path.
std::optional<FoundFile> FindFile(const std::string& text,
                                  const std::vector<base::FilePath>& listed) {
  const base::FilePath path = ParseAgentPath(text);
  if (!path.empty()) {
    std::optional<AgentFile> file = FindAgentFile(path);
    if (!file || !CanListPath(file->path)) {
      return std::nullopt;
    }
    const bool is_listed = IsFileAllowed(*file, listed);
    return FoundFile{.file = *std::move(file), .is_listed = is_listed};
  }
  const base::FilePath name =
      base::FilePath::FromUTF8Unsafe(text).NormalizePathSeparators();
  for (AgentFile& file : ListAgentFiles(listed, base::FilePath())) {
    if (base::FilePath::CompareEqualIgnoreCase(file.name.value(),
                                               name.value())) {
      return FoundFile{.file = std::move(file), .is_listed = true};
    }
  }
  return std::nullopt;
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
  // What the agent says that it does, if it thinks that the person has to know.
  std::string reason;
  // The label of the element that the person has allowed to use. It's empty if
  // there's none, and there's no value if nobody has allowed anything.
  std::optional<std::string> allowed;
  bool is_upload = false;
  std::optional<FoundFile> found;
  // The one to upload.
  base::FilePath file;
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
    AgentQuestions* questions,
    AgentPages::GetPermissionsCallback get_permissions)
    : service_(*service),
      questions_(*questions),
      get_permissions_(get_permissions),
      pages_(service, questions, get_permissions) {}

AgentPageTools::~AgentPageTools() = default;

SiteDecision AgentPageTools::DecideToRead(const std::string& tab,
                                          const std::string& space,
                                          const GURL& url) const {
  const AgentProfile* const permissions = get_permissions_.Run();
  const SiteDecision decision =
      permissions ? DecideTab(url, space, *permissions,
                              service_->settings().blocked_sites())
                        .value_or(SiteDecision::kBlocked)
                  : SiteDecision::kBlocked;
  if (decision != SiteDecision::kAsk) {
    return decision;
  }
  const auto sites = readable_sites_.find(space);
  return (sites != readable_sites_.end() &&
          MatchesAnyAgentSite(sites->second, url)) ||
                 readable_tabs_.contains({tab, GetAgentSiteOf(url)})
             ? SiteDecision::kAllowed
             : SiteDecision::kAsk;
}

void AgentPageTools::OnProgramGone() {
  readable_sites_.clear();
  readable_tabs_.clear();
  pages_.OnProgramGone();
}

void AgentPageTools::AllowToRead(const std::string& space,
                                 const std::string& site) {
  readable_sites_[space].push_back(site);
}

void AgentPageTools::Call(const std::string& tool,
                          const base::DictValue& arguments,
                          ToolAnswer answer) {
  const std::string id = GetString(arguments, "page");
  AgentPage* const page = pages_.Find(id);
  if (page && page->GetReasonToWait() &&
      (page->helper() || tool != "page_close")) {
    page->WaitUntilFree(base::BindOnce(&AgentPageTools::CallIfFree,
                                       weak_factory_.GetWeakPtr(), tool,
                                       arguments.Clone(), std::move(answer)));
    return;
  }
  const AgentProfile* const permissions = get_permissions_.Run();
  int handle = 0;
  if (!page && permissions && id.starts_with('t') &&
      std::ranges::contains(kReadingTools, tool) &&
      base::StringToInt(std::string_view(id).substr(1), &handle)) {
    const std::optional<AgentTab> tab =
        FindAgentTab(service_->profile(), *permissions,
                     service_->settings().blocked_sites(), handle);
    if (tab && DecideToRead(id, tab->space, tab->url) == SiteDecision::kAsk) {
      answer.SetPlace(tab->space, tab->url);
      AgentQuestion question(AgentQuestion::Kind::kRead);
      question.space = tab->space;
      question.page = id;
      question.url = tab->url;
      question.text =
          CleanPageText(base::UTF16ToUTF8(tab->tab->GetContents()->GetTitle()));
      Ask(std::move(question), std::move(answer),
          base::BindOnce(
              [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
                 const std::string& site, const std::string& tool,
                 const base::DictValue& arguments, const AgentAnswer& reply,
                 ToolAnswer answer) {
                if (tools) {
                  if (reply.reply == AgentReply::kOnce) {
                    tools->readable_tabs_.emplace(id, site);
                  }
                  tools->CallNow(tool, arguments, std::move(answer));
                }
              },
              weak_factory_.GetWeakPtr(), id, GetAgentSiteOf(tab->url), tool,
              arguments.Clone()));
      return;
    }
  }
  CallNow(tool, arguments, std::move(answer));
}

void AgentPageTools::CallIfFree(const std::string& tool,
                                const base::DictValue& arguments,
                                ToolAnswer answer) {
  const AgentPage* const page = pages_.Find(GetString(arguments, "page"));
  const std::optional<PageError> reason =
      page ? page->GetReasonToWait() : std::nullopt;
  if (reason) {
    answer.Fail(*reason);
    return;
  }
  CallNow(tool, arguments, std::move(answer));
}

void AgentPageTools::Ask(AgentQuestion question,
                         ToolAnswer answer,
                         AllowedCallback callback) {
  AgentQuestion asked = question;
  questions_->Ask(
      std::move(question), AgentQuestions::kTimeToWait,
      base::BindOnce(
          [](const AgentQuestion& question, ToolAnswer answer,
             AllowedCallback callback, AgentAnswer reply) {
            if (reply.IsAllowed()) {
              std::move(callback).Run(reply, std::move(answer));
            } else {
              answer.Fail(GetRefusal(question, reply));
            }
          },
          std::move(asked), std::move(answer), std::move(callback)));
}

bool AgentPageTools::AskToStay(AgentPage* page,
                               const std::string& tool,
                               const base::DictValue& arguments,
                               ToolAnswer& answer) {
  const GURL& url = page->web_contents()->GetLastCommittedURL();
  if (page->helper() || !url.SchemeIsHTTPOrHTTPS() || tool == "page_close" ||
      (tool == "page_navigate" && arguments.contains("url"))) {
    return false;
  }
  const SiteDecision decision = pages_.Decide(page->space(), url, page);
  if (decision == SiteDecision::kAllowed) {
    return false;
  }
  answer.SetPlace(page->space(), url);
  if (decision == SiteDecision::kBlocked) {
    PageError error = MakeSiteError(url.host());
    error.message +=
        " The person has left the page there. Use page_navigate with url to go "
        "somewhere else.";
    answer.Fail(error);
    return true;
  }
  AgentQuestion question(AgentQuestion::Kind::kVisit);
  question.space = page->space();
  question.page = page->id();
  question.url = url;
  Ask(std::move(question), std::move(answer),
      base::BindOnce(
          [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
             const std::string& site, const std::string& tool,
             const base::DictValue& arguments, const AgentAnswer& reply,
             ToolAnswer answer) {
            AgentPage* const page = tools ? tools->pages_.Find(id) : nullptr;
            if (page && reply.reply == AgentReply::kOnce) {
              PageGuard::FromWebContents(page->web_contents())->AllowSite(site);
            }
            if (tools) {
              tools->CallNow(tool, arguments, std::move(answer));
            }
          },
          weak_factory_.GetWeakPtr(), page->id(), GetAgentSiteOf(url), tool,
          arguments.Clone()));
  return true;
}

void AgentPageTools::CallNow(const std::string& tool,
                             const base::DictValue& arguments,
                             ToolAnswer answer) {
  AgentPage* const used = pages_.Find(GetString(arguments, "page"));
  if (used && AskToStay(used, tool, arguments, answer)) {
    return;
  }
  if (tool == "page_open") {
    Open(arguments, std::move(answer));
  } else if (tool == "page_close") {
    if (AgentPage* const page =
            FindPage(GetString(arguments, "page"), answer)) {
      base::DictValue about;
      if (pages_.GetTab(*page)) {
        about.Set("given_back", page->id());
        answer.SetDetail(std::string(kBackInTab));
      } else {
        about.Set("closed", page->id());
      }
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
    answer.SetCharacters(static_cast<int>(
        base::UTF8ToUTF16(GetString(arguments, "text")).size()));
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
    answer.SetDetail(GetString(arguments, "key"));
    Act(arguments, KeyAction{.key = GetString(arguments, "key")},
        std::move(answer));
  } else if (tool == "scroll") {
    Act(arguments, GetScroll(arguments), std::move(answer));
  } else if (tool == "hover") {
    Act(arguments, HoverAction(), std::move(answer));
  } else if (tool == "wait_for") {
    WaitFor(arguments, std::move(answer));
  } else if (tool == "files_list") {
    ListFiles(arguments, std::move(answer));
  } else if (tool == "upload_file") {
    Upload(arguments, std::move(answer));
  } else if (tool == "user_help") {
    AskForHelp(arguments, std::move(answer));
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
  if (page->helper()) {
    answer.Fail(MakeInControlError());
    return nullptr;
  }
  page->Use();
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
  if (DecideToRead(id, tab->space, tab->url) != SiteDecision::kAllowed) {
    answer.Fail(MakeSiteError(tab->url.host()));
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
              tabs::TabInterface* const tab =
                  tabs::TabInterface::MaybeGetFromContents(contents);
              // There's no way to ask for a frame of a tab.
              return tab && tools->DecideToRead(
                                FormatTabId(tab->GetHandle().raw_value()),
                                TabSpaces::GetSpace(tab),
                                url) == SiteDecision::kAllowed
                         ? SiteDecision::kAllowed
                         : SiteDecision::kBlocked;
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
  if (!error && !pages_.CanAddPage()) {
    error = MakeTooManyPagesError();
  }
  if (error) {
    answer.Fail(*error);
    return;
  }
  if (pages_.Decide(space, url, /*page=*/nullptr) == SiteDecision::kAllowed) {
    OpenNow(space, url, /*is_allowed_once=*/false, std::move(answer));
    return;
  }
  AgentQuestion question(AgentQuestion::Kind::kVisit);
  question.space = space;
  question.url = url;
  question.reason = CleanPageText(GetString(arguments, "reason"));
  Ask(std::move(question), std::move(answer),
      base::BindOnce(
          [](base::WeakPtr<AgentPageTools> tools, const std::string& space,
             const GURL& url, const AgentAnswer& reply, ToolAnswer answer) {
            if (tools) {
              tools->OpenNow(
                  space, url,
                  /*is_allowed_once=*/reply.reply == AgentReply::kOnce,
                  std::move(answer));
            }
          },
          weak_factory_.GetWeakPtr(), space, url));
}

void AgentPageTools::OpenNow(const std::string& space,
                             const GURL& url,
                             bool is_allowed_once,
                             ToolAnswer answer) {
  const base::expected<AgentPage*, PageError> page = pages_.Open(space);
  if (!page.has_value()) {
    answer.Fail(page.error());
    return;
  }
  if (is_allowed_once) {
    PageGuard::FromWebContents(page.value()->web_contents())
        ->AllowSite(GetAgentSiteOf(url));
  }
  answer.SetPage(page.value()->id());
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
  if (!address) {
    NavigateNow(page->id(), GURL(),
                action == "back"      ? -1
                : action == "forward" ? 1
                                      : 0,
                std::move(answer));
    return;
  }
  const GURL url(*address);
  if (const std::optional<PageError> error =
          pages_.CheckUrl(page->space(), url)) {
    answer.Fail(*error);
    return;
  }
  if (pages_.Decide(page->space(), url, page) == SiteDecision::kAllowed) {
    NavigateNow(page->id(), url, /*offset=*/0, std::move(answer));
    return;
  }
  AgentQuestion question(AgentQuestion::Kind::kVisit);
  question.space = page->space();
  question.page = page->id();
  question.url = url;
  question.reason = CleanPageText(GetString(arguments, "reason"));
  Ask(std::move(question), std::move(answer),
      base::BindOnce(
          [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
             const GURL& url, const AgentAnswer& reply, ToolAnswer answer) {
            AgentPage* const page = tools ? tools->pages_.Find(id) : nullptr;
            if (page && reply.reply == AgentReply::kOnce) {
              PageGuard::FromWebContents(page->web_contents())
                  ->AllowSite(GetAgentSiteOf(url));
            }
            if (tools) {
              tools->NavigateNow(id, url, /*offset=*/0, std::move(answer));
            }
          },
          weak_factory_.GetWeakPtr(), page->id(), url));
}

void AgentPageTools::NavigateNow(const std::string& id,
                                 const GURL& url,
                                 int offset,
                                 ToolAnswer answer) {
  AgentPage* const page = FindPage(id, answer);
  if (!page) {
    return;
  }
  page->driver().Enqueue(base::BindOnce(
      [](AgentPage* page, const GURL& url, int offset,
         base::OnceCallback<void(base::ScopedClosureRunner,
                                 std::optional<PageError>)> on_navigated,
         base::ScopedClosureRunner done) {
        page->StartWatching();
        PageDriver::DoneCallback callback =
            base::BindOnce(std::move(on_navigated), std::move(done));
        if (!url.is_empty()) {
          page->driver().Navigate(url, std::move(callback));
        } else {
          page->driver().Navigate(offset, std::move(callback));
        }
      },
      // It owns the driver, which is the one that runs it.
      base::Unretained(page), url, offset,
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
  const bool was_interrupted = error && error->code == MakeHeldError().code;
  if (page->GetReasonToWait() && !was_interrupted) {
    // If it's still waiting after this, it's the same as if it had been
    // interrupted.
    page->WaitUntilFree(base::BindOnce(
        [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
           bool is_new, ToolAnswer answer, base::ScopedClosureRunner done,
           std::optional<PageError> error) {
          const AgentPage* const page =
              tools ? tools->pages_.Find(id) : nullptr;
          if (page && page->GetReasonToWait()) {
            error = page->GetReasonToWait();
          }
          if (tools) {
            tools->OnNavigated(id, is_new, std::move(answer), std::move(done),
                               std::move(error));
          }
        },
        weak_factory_.GetWeakPtr(), id, is_new, std::move(answer),
        std::move(done), std::move(error)));
    return;
  }
  if (!error) {
    DescribeNow(id, {.max_chars = kMaxFirstChars}, std::move(answer),
                std::move(done));
    return;
  }
  const GURL blocked = page->blocked_url();
  if (error->code == "not_loaded" && !blocked.is_empty()) {
    // The page has sent it there.
    answer.SetPlace(page->space(), blocked);
    const std::optional<PageError> not_allowed =
        pages_.CheckUrl(page->space(), blocked);
    error = not_allowed ? *not_allowed : MakeSiteError(blocked.host());
  } else if (error->code == "not_loaded" && page->has_downloaded()) {
    // There's nothing else to load. What has happened with it is in the events.
    answer.Succeed(GetAbout({.id = id,
                             .space = page->space(),
                             .contents = page->web_contents(),
                             .driver = &page->driver(),
                             .page = page}));
    return;
  }
  // With these, there may be something to see anyway.
  if (is_new && error->code != "timeout" && !was_interrupted) {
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
  base::DictValue about = GetAbout(*view);
  if (tree->has_captcha() && view->page) {
    about.Set("needs_person",
              "The page checks that there's a person. Don't try to do it: use "
              "user_help.");
  }
  answer.Succeed(about, std::move(text));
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
  DescribeToAct(
      Action{.page = page->id(),
             .ref = std::move(ref),
             .action = std::move(page_action),
             .reason = CleanPageText(GetString(arguments, "sensitive"))},
      std::move(answer));
}

void AgentPageTools::DescribeToAct(Action action, ToolAnswer answer) {
  AgentPage* const page = FindPage(action.page, answer);
  if (!page) {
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
                     weak_factory_.GetWeakPtr(), std::move(action),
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
  // The one that it's on. A key goes to the one with the focus.
  const PageElement* used = std::holds_alternative<KeyAction>(action.action)
                                ? tree->FindFocused()
                                : nullptr;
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
    if (!element->site.empty()) {
      AskForFrame(action, *element, std::move(answer));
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
    used = element;
    answer.SetElement(element->name, *ref,
                      view->driver->ToView(element->bounds));
  }

  const std::string label = used ? used->label : std::string();
  if (!action.allowed) {
    const GURL site = used ? view->driver->GetSite(used->node.document)
                           : view->contents->GetLastCommittedURL();
    if (std::optional<AgentQuestion> question =
            GetQuestion(action, *tree, used, site)) {
      if (used && used->is_disabled) {
        // There's nothing to ask, because it can't be done.
        answer.Fail("not_actionable", "The element is disabled.");
        return;
      }
      if (question->kind == AgentQuestion::Kind::kUse) {
        const AgentProfile* const permissions = get_permissions_.Run();
        if (!permissions || !permissions->asks_to_send_forms) {
          answer.Fail("action_not_allowed",
                      "The person doesn't let you buy, send, publish or delete "
                      "anything. Leave it for them, and say so.");
          return;
        }
      }
      // The rest of the calls for this page can go on.
      done.RunAndReset();
      Ask(*std::move(question), std::move(answer),
          base::BindOnce(
              [](base::WeakPtr<AgentPageTools> tools, Action action,
                 std::string label, const AgentAnswer& reply,
                 ToolAnswer answer) {
                if (tools) {
                  action.allowed = std::move(label);
                  if (!reply.file.empty()) {
                    action.file = reply.file;
                  }
                  tools->DescribeToAct(std::move(action), std::move(answer));
                }
              },
              weak_factory_.GetWeakPtr(), std::move(action), label));
      return;
    }
  } else if (*action.allowed != label) {
    answer.Fail(
        "stale_ref",
        "The page has changed since the person allowed it, and it "
        "hasn't been done. Use page_snapshot to see what there is now.");
    return;
  } else {
    view->page->SetApproved();
  }

  if (action.is_upload) {
    if (action.file.empty()) {
      answer.Fail("file_not_allowed", "The person hasn't chosen a file.");
      return;
    }
    answer.SetDetail(action.file.BaseName().AsUTF8Unsafe());
    view->page->ExpectFileChooser(action.file);
  }
  view->driver->Act(
      node ? &*node : nullptr, action.action,
      base::BindOnce(&AgentPageTools::OnActed, weak_factory_.GetWeakPtr(),
                     action.page, action.is_upload, *std::move(tree),
                     std::move(answer), std::move(done)));
}

void AgentPageTools::AskForFrame(const Action& action,
                                 const PageElement& frame,
                                 ToolAnswer answer) {
  if (!std::holds_alternative<ClickAction>(action.action) || action.is_upload) {
    answer.Fail("site_not_allowed",
                base::StrCat({"This part of the page is from ", frame.site,
                              ". Click it first, to ask the person."}));
    return;
  }
  AgentQuestion question(AgentQuestion::Kind::kFrame);
  question.space = pages_.Find(action.page)->space();
  question.page = action.page;
  question.url = GURL(base::StrCat({"https://", frame.site}));
  question.reason = action.reason;
  const std::string site = GetAgentSiteOf(question.url);
  Ask(std::move(question), std::move(answer),
      base::BindOnce(
          [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
             const std::string& site, const AgentAnswer& reply,
             ToolAnswer answer) {
            AgentPage* const page = tools ? tools->pages_.Find(id) : nullptr;
            if (page && reply.reply == AgentReply::kOnce) {
              PageGuard::FromWebContents(page->web_contents())->AllowSite(site);
            }
            if (tools) {
              // Now it can see what the frame has.
              tools->Describe(base::DictValue().Set("page", id),
                              std::move(answer));
            }
          },
          weak_factory_.GetWeakPtr(), action.page, site));
}

std::optional<AgentQuestion> AgentPageTools::GetQuestion(
    Action& action,
    const PageTree& tree,
    const PageElement* element,
    const GURL& site) {
  AgentPage* const page = pages_.Find(action.page);
  AgentQuestion question(AgentQuestion::Kind::kUse);
  if (action.is_upload) {
    if (action.found) {
      action.file = action.found->file.path;
    }
    // What the agent chooses on its own only goes where the person has said
    // beforehand.
    const AgentProfile* const permissions = get_permissions_.Run();
    if (action.found && action.found->is_listed && permissions &&
        permissions->uploads == FileAccess::kListed) {
      const auto space = permissions->spaces.find(page->space());
      const auto is_chosen = [&](const GURL& url) {
        return DecideSite(url, space->second,
                          service_->settings().blocked_sites()) ==
               SiteDecision::kAllowed;
      };
      if (space != permissions->spaces.end() && is_chosen(site) &&
          is_chosen(page->web_contents()->GetLastCommittedURL())) {
        return std::nullopt;
      }
    }
    question.kind = AgentQuestion::Kind::kUpload;
    if (action.found) {
      question.file = action.found->file.path;
      question.size = action.found->file.size;
      question.needs_person =
          !action.found->is_listed && IsPrivateFile(question.file);
    }
  } else if (action.reason.empty() &&
             !IsSensitive(tree, element, action.action)) {
    return std::nullopt;
  } else {
    question.text = element ? element->name : std::string();
    question.is_click = std::holds_alternative<ClickAction>(action.action);
    question.needs_person = IsAboutMoney(tree, element);
  }
  question.space = page->space();
  question.page = page->id();
  question.url = site;
  question.reason = action.reason;
  return question;
}

void AgentPageTools::OnActed(const std::string& id,
                             bool is_upload,
                             PageTree before,
                             ToolAnswer answer,
                             base::ScopedClosureRunner done,
                             std::optional<PageError> error) {
  AgentPage* const page = pages_.Find(id);
  if (page && is_upload && !page->StopExpectingFileChooser() && !error) {
    error = PageError{"not_actionable",
                      "This element hasn't asked for a file, so nothing has "
                      "been uploaded. Use the one that does."};
  }
  if (error) {
    answer.Fail(*error);
    return;
  }
  if (page && page->GetReasonToWait()) {
    page->WaitUntilFree(base::BindOnce(
        [](base::WeakPtr<AgentPageTools> tools, const std::string& id,
           PageTree before, ToolAnswer answer, base::ScopedClosureRunner done) {
          const AgentPage* const page =
              tools ? tools->pages_.Find(id) : nullptr;
          if (page && page->GetReasonToWait()) {
            answer.Fail(*page->GetReasonToWait());
          } else if (tools) {
            tools->OnActed(id, /*is_upload=*/false, std::move(before),
                           std::move(answer), std::move(done), std::nullopt);
          }
        },
        weak_factory_.GetWeakPtr(), id, std::move(before), std::move(answer),
        std::move(done)));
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

void AgentPageTools::ListFiles(const base::DictValue& arguments,
                               ToolAnswer answer) {
  const AgentProfile* const permissions = get_permissions_.Run();
  if (!permissions || permissions->uploads == FileAccess::kNone) {
    answer.Fail(MakeNoFilesError());
    return;
  }
  if (permissions->uploads == FileAccess::kAsk) {
    answer.Succeed(
        base::DictValue()
            .Set("files", base::ListValue())
            .Set("note",
                 "The person chooses the file each time. Use upload_file, with "
                 "file only if you know its path."));
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(
          &ListAgentFiles, permissions->files,
          base::FilePath::FromUTF8Unsafe(GetString(arguments, "folder"))
              .NormalizePathSeparators()
              .StripTrailingSeparators()),
      base::BindOnce(
          [](ToolAnswer answer, std::vector<AgentFile> files) {
            base::ListValue list;
            for (const AgentFile& file : files) {
              list.Append(
                  base::DictValue()
                      .Set("file", file.name.AsUTF8Unsafe())
                      .Set("bytes", base::saturated_cast<int>(file.size))
                      .Set("modified",
                           base::TimeFormatAsIso8601(file.modified)));
            }
            answer.Succeed(base::DictValue().Set("files", std::move(list)));
          },
          std::move(answer)));
}

void AgentPageTools::Upload(const base::DictValue& arguments,
                            ToolAnswer answer) {
  AgentPage* const page = FindPage(GetString(arguments, "page"), answer);
  if (!page) {
    return;
  }
  const AgentProfile* const permissions = get_permissions_.Run();
  if (!permissions || permissions->uploads == FileAccess::kNone) {
    answer.Fail(MakeNoFilesError());
    return;
  }
  Action action{.page = page->id(),
                .ref = GetString(arguments, "ref"),
                .action = ClickAction(),
                .reason = CleanPageText(GetString(arguments, "reason")),
                .is_upload = true};
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&FindFile, GetString(arguments, "file"),
                     permissions->uploads == FileAccess::kListed
                         ? permissions->files
                         : std::vector<base::FilePath>()),
      base::BindOnce(
          [](base::WeakPtr<AgentPageTools> tools, Action action,
             ToolAnswer answer, std::optional<FoundFile> found) {
            if (tools) {
              if (tools->questions_->mode() == AgentMode::kFull &&
                  (!found ||
                   (!found->is_listed && IsPrivateFile(found->file.path)))) {
                // The person has said that they don't want to be asked.
                answer.Fail("file_not_allowed",
                            "There's no file there that you can upload. Say "
                            "its whole path.");
                return;
              }
              // If there's none, the person chooses another one. It isn't for
              // the agent to know.
              action.found = std::move(found);
              tools->DescribeToAct(std::move(action), std::move(answer));
            }
          },
          weak_factory_.GetWeakPtr(), std::move(action), std::move(answer)));
}

void AgentPageTools::AskForHelp(const base::DictValue& arguments,
                                ToolAnswer answer) {
  AgentQuestion question(AgentQuestion::Kind::kHelp);
  question.reason = CleanPageText(GetString(arguments, "reason"));
  if (arguments.contains("page")) {
    const AgentPage* const page =
        FindPage(GetString(arguments, "page"), answer);
    if (!page) {
      return;
    }
    question.space = page->space();
    question.page = page->id();
    question.url = page->web_contents()->GetLastCommittedURL();
  }
  Ask(std::move(question), std::move(answer),
      base::BindOnce([](const AgentAnswer& reply, ToolAnswer answer) {
        answer.Succeed(base::DictValue().Set("answer", "done"));
      }));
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
