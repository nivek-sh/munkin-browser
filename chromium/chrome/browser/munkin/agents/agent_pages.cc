// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_pages.h"

#include <algorithm>
#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/sensitive_actions.h"
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace munkin {

AgentPages::AgentPages(AgentsService* service,
                       AgentQuestions* questions,
                       GetPermissionsCallback get_permissions)
    : service_(*service),
      questions_(*questions),
      get_permissions_(std::move(get_permissions)) {}

AgentPages::~AgentPages() {
  ReturnAllTabs(MakeTakenBackError());
}

AgentPage* AgentPages::Find(std::string_view id) {
  const auto page = std::ranges::find(pages_, id, &AgentPage::id);
  return page == pages_.end() ? nullptr : page->get();
}

AgentPage* AgentPages::Find(const PageGuard& guard) {
  const auto page = std::ranges::find_if(pages_, [&](const auto& each) {
    return PageGuard::FromWebContents(each->web_contents()) == &guard;
  });
  return page == pages_.end() ? nullptr : page->get();
}

std::optional<PageError> AgentPages::CheckSpace(const std::string& space) {
  const SpacePermissions* const permissions = GetPermissions(space);
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(service_->profile());
  const std::optional<size_t> index =
      spaces ? spaces->GetIndex(space) : std::nullopt;
  if (!permissions || !index) {
    // The same for the ones that it can't know about.
    return PageError{
        "unknown_space",
        "There's no space with this id. Use spaces_list to see the "
        "ones that you can use."};
  }
  if (permissions->access != SpaceAccess::kAct) {
    return PageError{
        "space_not_allowed",
        "The person only lets you read in this space. Use tabs_list to see the "
        "tabs that they have open there."};
  }
  if (permissions->requires_container &&
      !HasOwnContainer(service_->profile(), spaces->spaces(),
                       spaces->spaces()[*index])) {
    return PageError{
        "space_not_allowed",
        "The person only lets you open pages in this space if it has a "
        "container of its own, and it doesn't. They can choose one for it, or "
        "change your agent profile in the settings of Munkin."};
  }
  return std::nullopt;
}

std::optional<PageError> AgentPages::CheckUrl(const std::string& space,
                                              const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return PageError{"blocked_url",
                     "You can only go to addresses that start with https:// or "
                     "http://."};
  }
  return Decide(space, url, /*page=*/nullptr) == SiteDecision::kBlocked
             ? std::make_optional(MakeSiteError(url.host()))
             : std::nullopt;
}

base::expected<AgentPage*, PageError> AgentPages::Open(
    const std::string& space) {
  if (std::optional<PageError> error = CheckSpace(space)) {
    return base::unexpected(*std::move(error));
  }
  if (!CanAddPage()) {
    return base::unexpected(MakeTooManyPagesError());
  }
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(service_->profile());
  return Add(space, AgentPage::CreateContents(
                        this, service_->profile(),
                        spaces->spaces()[*spaces->GetIndex(space)]));
}

void AgentPages::CloseNotAllowed() {
  std::vector<AgentPage*> closed;
  for (const std::unique_ptr<AgentPage>& page : pages_) {
    const GURL& url = page->web_contents()->GetLastCommittedURL();
    if (page->helper()) {
      continue;
    }
    if (CheckSpace(page->space()) ||
        (url.SchemeIsHTTPOrHTTPS() &&
         Decide(page->space(), url, page.get()) != SiteDecision::kAllowed)) {
      closed.push_back(page.get());
    }
  }
  for (AgentPage* const page : closed) {
    ClosePage(page);
  }
}

void AgentPages::CloseAll(const PageError& error) {
  while (!pages_.empty()) {
    AgentPage* const page = pages_.back().get();
    page->driver().Interrupt(error);
    ClosePage(page);
  }
}

void AgentPages::OnProgramGone() {
  allowed_sites_.clear();
  ReturnAllTabs(MakeTakenBackError());
}

void AgentPages::GiveToPerson(AgentPage& page, AgentPage::Helper* helper) {
  const AgentQuestion* const question = questions_->pending();
  // What they are going to do is what it asked for.
  if (!question || question->kind != AgentQuestion::Kind::kHelp) {
    questions_->ForgetPage(page.id());
  }
  page.GiveToPerson(helper);
  service_->OnActivity();
}

void AgentPages::OnPageChanged() {
  service_->OnActivity();
}

void AgentPages::TakeBack() {
  for (const std::unique_ptr<AgentPage>& page : pages_) {
    if (page->helper()) {
      page->TakeBack();
    }
  }
  service_->OnActivity();
}

std::unique_ptr<content::WebContents> AgentPages::GiveAway(AgentPage& page) {
  page.driver().Interrupt({"page_gone", "The person has kept this page."});
  std::unique_ptr<content::WebContents> contents = page.ReleaseContents();
  ClosePage(&page);
  return contents;
}

std::optional<NoTab> AgentPages::CheckTab(tabs::TabInterface* tab) {
  const AgentProfile* const profile = get_permissions_.Run();
  if (!profile) {
    return NoTab::kProfile;
  }
  if (const std::optional<NoTab> reason =
          CheckTabToGive(service_->profile(), *profile,
                         service_->settings().blocked_sites(), tab)) {
    return reason;
  }
  // It may need a container of its own.
  if (CheckSpace(GetSpaceToUse(service_->profile(), tab))) {
    return NoTab::kSpace;
  }
  return CanAddPage() ? std::nullopt : std::make_optional(NoTab::kTooMany);
}

AgentPage& AgentPages::TakeTab(tabs::TabInterface* tab,
                               const std::u16string& name) {
  const std::string space = GetSpaceToUse(service_->profile(), tab);
  auto given = std::make_unique<GivenTab>(this, GetNextId());
  std::unique_ptr<content::WebContents> contents = given->Take(tab, name);
  AgentPage::PrepareTaken(this, space, contents.get());
  // Giving it there is allowing it.
  PageGuard::FromWebContents(contents.get())
      ->AllowSite(GetAgentSiteOf(contents->GetLastCommittedURL()));
  AgentPage* const page = Add(space, std::move(contents));
  given_tabs_[page->id()] = std::move(given);
  if (page->web_contents()->WasDiscarded()) {
    page->web_contents()->GetController().SetNeedsReload();
  }
  page->web_contents()->GetController().LoadIfNecessary();
  return *page;
}

tabs::TabInterface* AgentPages::GetTab(const AgentPage& page) const {
  const auto given = given_tabs_.find(page.id());
  return given == given_tabs_.end() ? nullptr : given->second->tab();
}

void AgentPages::ReturnTab(AgentPage& page, const PageError& error) {
  const auto given = given_tabs_.extract(page.id());
  if (!given) {
    return;
  }
  page.driver().Interrupt(error);
  std::unique_ptr<content::WebContents> contents = page.ReleaseContents();
  ClosePage(&page);
  given.mapped()->Return(std::move(contents));
}

void AgentPages::ReturnAllTabs(const PageError& error) {
  while (!given_tabs_.empty()) {
    ReturnTab(*Find(given_tabs_.begin()->first), error);
  }
}

void AgentPages::OnTabClosed(const std::string& id, bool with_window) {
  AgentPage* const page = Find(id);
  given_tabs_.erase(id);
  // Closing a window doesn't stop what the agents do.
  if (page && !with_window) {
    page->driver().Interrupt(
        {"page_gone", "The person has closed the tab of this page."});
    ClosePage(page);
  }
}

void AgentPages::OnTabNavigated(const std::string& id, const GURL& url) {
  AgentPage* const page = Find(id);
  tabs::TabInterface* const tab = page ? GetTab(*page) : nullptr;
  if (tab) {
    ReturnTab(*page, MakeTakenBackError());
    tab->GetContents()->GetController().LoadURLWithParams(
        content::NavigationController::LoadURLParams(url));
  }
}

SiteDecision AgentPages::Decide(const std::string& space,
                                const GURL& url,
                                const AgentPage* page) const {
  return Decide(
      space, url,
      page ? PageGuard::FromWebContents(page->web_contents())->allowed_sites()
           : std::vector<std::string>());
}

SiteDecision AgentPages::Decide(
    const std::string& space,
    const GURL& url,
    const std::vector<std::string>& allowed_once) const {
  const SpacePermissions* const permissions = GetPermissions(space);
  if (!permissions || permissions->access != SpaceAccess::kAct) {
    return SiteDecision::kBlocked;
  }
  const SiteDecision decision =
      DecideSite(url, *permissions, service_->settings().blocked_sites());
  if (decision != SiteDecision::kAsk) {
    return decision;
  }
  const auto allowed = allowed_sites_.find(space);
  return MatchesAnyAgentSite(allowed_once, url) ||
                 (allowed != allowed_sites_.end() &&
                  MatchesAnyAgentSite(allowed->second, url))
             ? SiteDecision::kAllowed
             : SiteDecision::kAsk;
}

void AgentPages::AllowSite(const std::string& space, const std::string& site) {
  allowed_sites_[space].push_back(site);
}

SiteDecision AgentPages::DecideVisit(const PageGuard& page, const GURL& url) {
  return Decide(page.space(), url, page.allowed_sites());
}

SiteDecision AgentPages::DecideForm(const PageGuard& page, const GURL& url) {
  const AgentProfile* const profile = get_permissions_.Run();
  if (!profile || !profile->asks_to_send_forms) {
    return SiteDecision::kBlocked;
  }
  // The person allowed the site only once, and maybe not for this.
  const AgentPage* const sender = Find(page);
  return MatchesAnyAgentSite(page.allowed_sites(), url) &&
                 Decide(page.space(), url, /*page=*/nullptr) !=
                     SiteDecision::kAllowed &&
                 !(sender && sender->IsApproved())
             ? SiteDecision::kAsk
             : SiteDecision::kAllowed;
}

void AgentPages::Ask(AgentPage* page,
                     AgentQuestion question,
                     base::OnceCallback<void(const AgentAnswer&)> callback) {
  if (!page) {
    std::move(callback).Run(AgentAnswer());
    return;
  }
  question.space = page->space();
  question.page = page->id();
  questions_->Ask(std::move(question), AgentQuestions::kTimeToAnswer,
                  base::BindOnce(
                      [](base::OnceCallback<void(const AgentAnswer&)> callback,
                         base::ScopedClosureRunner hold, AgentAnswer answer) {
                        std::move(callback).Run(answer);
                      },
                      std::move(callback), page->Hold()));
}

void AgentPages::AskToVisit(PageGuard& page,
                            const GURL& url,
                            bool sends_form,
                            AnswerCallback callback) {
  AgentPage* const visitor = Find(page);
  AgentQuestion question(AgentQuestion::Kind::kVisit);
  question.url = url;
  question.sends_form = sends_form;
  Ask(visitor, std::move(question),
      base::BindOnce(
          [](base::WeakPtr<AgentPages> pages, const std::string& id,
             const GURL& url, AnswerCallback callback,
             const AgentAnswer& answer) {
            AgentPage* const page = pages ? pages->Find(id) : nullptr;
            if (page && answer.IsAllowed()) {
              if (answer.reply == AgentReply::kOnce) {
                PageGuard::FromWebContents(page->web_contents())
                    ->AllowSite(GetAgentSiteOf(url));
              }
              page->SetApproved();
            } else if (page) {
              page->OnBlocked(url, /*is_form=*/false);
            }
            std::move(callback).Run(answer.IsAllowed());
          },
          weak_factory_.GetWeakPtr(), visitor ? visitor->id() : std::string(),
          url, std::move(callback)));
}

void AgentPages::AskToSendForm(PageGuard& page,
                               const GURL& url,
                               AnswerCallback callback) {
  AgentPage* const sender = Find(page);
  AgentQuestion question(AgentQuestion::Kind::kSend);
  question.url = url;
  Ask(sender, std::move(question),
      base::BindOnce(
          [](base::WeakPtr<AgentPages> pages, const std::string& id,
             const GURL& url, AnswerCallback callback,
             const AgentAnswer& answer) {
            AgentPage* const page = pages ? pages->Find(id) : nullptr;
            if (page && answer.IsAllowed()) {
              page->SetApproved();
            } else if (page) {
              page->OnBlocked(url, /*is_form=*/true);
            }
            std::move(callback).Run(answer.IsAllowed());
          },
          weak_factory_.GetWeakPtr(), sender ? sender->id() : std::string(),
          url, std::move(callback)));
}

void AgentPages::AskToDownload(PageGuard& page,
                               const GURL& url,
                               const base::FilePath& name,
                               int64_t size,
                               AnswerCallback callback) {
  AgentPage* const starter = Find(page);
  if (!CanAskToDownload()) {
    if (starter) {
      starter->OnDownload(url, name, "not_allowed");
    }
    std::move(callback).Run(false);
    return;
  }
  AgentQuestion question(AgentQuestion::Kind::kDownload);
  question.url = url;
  question.text = name.AsUTF8Unsafe();
  if (size >= 0) {
    question.size = size;
  }
  Ask(starter, std::move(question),
      base::BindOnce(
          [](base::WeakPtr<AgentPages> pages, const std::string& id,
             const GURL& url, const base::FilePath& name,
             AnswerCallback callback, const AgentAnswer& answer) {
            if (AgentPage* const page = pages ? pages->Find(id) : nullptr) {
              page->OnDownload(url, name,
                               answer.IsAllowed() ? "started" : "refused");
            }
            std::move(callback).Run(answer.IsAllowed());
          },
          weak_factory_.GetWeakPtr(), starter ? starter->id() : std::string(),
          url, name, std::move(callback)));
}

void AgentPages::OnBlocked(PageGuard& page, const GURL& url, bool is_form) {
  if (AgentPage* const blocked = Find(page)) {
    blocked->OnBlocked(url, is_form);
  }
}

bool AgentPages::CanAskToDownload() {
  const AgentProfile* const profile = get_permissions_.Run();
  return profile && profile->asks_to_download;
}

void AgentPages::AskAboutDialog(AgentPage& page,
                                const std::string& text,
                                AnswerCallback callback) {
  const AgentProfile* const profile = get_permissions_.Run();
  if (!profile || !profile->asks_to_send_forms) {
    std::move(callback).Run(false);
    return;
  }
  AgentQuestion question(AgentQuestion::Kind::kDialog);
  question.url = page.web_contents()->GetLastCommittedURL();
  question.text = text;
  question.needs_person = SoundsLikeMoney(text);
  Ask(&page, std::move(question),
      base::BindOnce(
          [](AnswerCallback callback, const AgentAnswer& answer) {
            std::move(callback).Run(answer.IsAllowed());
          },
          std::move(callback)));
}

bool AgentPages::IsAskingInProgram() {
  return questions_->is_in_program();
}

void AgentPages::ForgetQuestions(const AgentPage& page) {
  questions_->ForgetPage(page.id());
}

bool AgentPages::IsWatched() {
  return is_watched_;
}

bool AgentPages::CanAddPage() {
  const AgentProfile* const permissions = get_permissions_.Run();
  return permissions &&
         pages_.size() < static_cast<size_t>(permissions->max_pages);
}

std::string AgentPages::AddOpenedPage(
    const AgentPage& opener,
    std::unique_ptr<content::WebContents> contents) {
  AgentPage* const page = Add(opener.space(), std::move(contents));
  if (opener.helper()) {
    page->GiveToPerson(opener.helper());
  }
  return page->id();
}

void AgentPages::OnPageDone(AgentPage* page) {
  tabs::TabInterface* const tab = GetTab(*page);
  ClosePage(page);
  if (tab) {
    tab->Close();
  }
}

void AgentPages::OnPageAsleep(AgentPage* page) {
  ReturnTab(*page, MakeTakenBackError());
}

void AgentPages::ClosePage(AgentPage* page) {
  if (given_tabs_.contains(page->id())) {
    ReturnTab(*page, MakeTakenBackError());
    return;
  }
  const auto it =
      std::ranges::find(pages_, page, &std::unique_ptr<AgentPage>::get);
  if (it != pages_.end()) {
    // What was waiting for it can look for it when it goes.
    const std::unique_ptr<AgentPage> closed = std::move(*it);
    pages_.erase(it);
    questions_->ForgetPage(closed->id());
    service_->OnActivity();
  }
}

const SpacePermissions* AgentPages::GetPermissions(
    const std::string& space) const {
  const AgentProfile* const profile = get_permissions_.Run();
  if (!profile) {
    return nullptr;
  }
  const auto permissions = profile->spaces.find(space);
  return permissions == profile->spaces.end() ||
                 permissions->second.access == SpaceAccess::kNone
             ? nullptr
             : &permissions->second;
}

std::string AgentPages::GetNextId() const {
  return base::StrCat({"p", base::NumberToString(last_id_ + 1)});
}

AgentPage* AgentPages::Add(const std::string& space,
                           std::unique_ptr<content::WebContents> contents) {
  pages_.push_back(std::make_unique<AgentPage>(this, GetNextId(), space,
                                               std::move(contents)));
  // No other one takes its id later, so that the agent doesn't confuse them.
  ++last_id_;
  service_->OnActivity();
  return pages_.back().get();
}

PageError MakeTooManyPagesError() {
  return {"too_many_pages",
          "You can't have more pages open. Close one with page_close first."};
}

PageError MakeTakenBackError() {
  return {"page_gone",
          "This page was in a tab of the person, and it's back there. You "
          "can't use it anymore. If you hadn't finished, tell them."};
}

PageError MakeSiteError(std::string_view site) {
  return {"site_not_allowed",
          base::StrCat({"The person doesn't let you use ", site,
                        ". Don't look for a way around it."})};
}

}  // namespace munkin
