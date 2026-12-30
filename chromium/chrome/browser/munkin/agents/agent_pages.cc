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
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "content/public/browser/web_contents.h"
#include "url/gurl.h"

namespace munkin {

AgentPages::AgentPages(AgentsService* service,
                       GetPermissionsCallback get_permissions)
    : service_(*service), get_permissions_(std::move(get_permissions)) {}

AgentPages::~AgentPages() = default;

AgentPage* AgentPages::Find(std::string_view id) {
  const auto page = std::ranges::find(pages_, id, &AgentPage::id);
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
  return CanVisit(space, url) ? std::nullopt
                              : std::make_optional(MakeSiteError(url.host()));
}

base::expected<AgentPage*, PageError> AgentPages::Open(
    const std::string& space) {
  if (std::optional<PageError> error = CheckSpace(space)) {
    return base::unexpected(*std::move(error));
  }
  if (!CanAddPage()) {
    return base::unexpected(PageError{
        "too_many_pages",
        "You can't have more pages open. Close one with page_close first."});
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
    if (CheckSpace(page->space()) ||
        (url.SchemeIsHTTPOrHTTPS() && !CanVisit(page->space(), url))) {
      closed.push_back(page.get());
    }
  }
  for (AgentPage* const page : closed) {
    ClosePage(page);
  }
}

bool AgentPages::CanVisit(const std::string& space, const GURL& url) {
  const SpacePermissions* const permissions = GetPermissions(space);
  // There's no way to ask the person yet.
  return permissions && permissions->access == SpaceAccess::kAct &&
         DecideSite(url, *permissions, service_->settings().blocked_sites()) ==
             SiteDecision::kAllowed;
}

bool AgentPages::CanAddPage() {
  const AgentProfile* const permissions = get_permissions_.Run();
  return permissions &&
         pages_.size() < static_cast<size_t>(permissions->max_pages);
}

std::string AgentPages::AddOpenedPage(
    const AgentPage& opener,
    std::unique_ptr<content::WebContents> contents) {
  return Add(opener.space(), std::move(contents))->id();
}

void AgentPages::ClosePage(AgentPage* page) {
  const auto it =
      std::ranges::find(pages_, page, &std::unique_ptr<AgentPage>::get);
  if (it != pages_.end()) {
    // What was waiting for it can look for it when it goes.
    const std::unique_ptr<AgentPage> closed = std::move(*it);
    pages_.erase(it);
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

AgentPage* AgentPages::Add(const std::string& space,
                           std::unique_ptr<content::WebContents> contents) {
  // No other one takes its id later, so that the agent doesn't confuse them.
  pages_.push_back(std::make_unique<AgentPage>(
      this, base::StrCat({"p", base::NumberToString(++last_id_)}), space,
      std::move(contents)));
  return pages_.back().get();
}

PageError MakeSiteError(std::string_view site) {
  return {"site_not_allowed",
          base::StrCat({"The person doesn't let you use ", site,
                        ". They can add it to your agent profile in the "
                        "settings of Munkin."})};
}

}  // namespace munkin
