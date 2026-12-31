// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SITES_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SITES_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/types/expected.h"

class GURL;

namespace munkin {

// A site for an agent is text like "github.com", which includes its
// subdomains, or "=docs.google.com", which is only that host. It has no path or
// port: the pages of a host share its sessions, so a rule for only some of them
// wouldn't protect anything.

// What happens when an agent tries to be in a site, from the least strict one.
enum class SiteDecision { kAllowed, kAsk, kBlocked };

enum class AgentSiteError {
  kNotASite,
  // It's only right without what goes after the host.
  kHasPath,
  // It's a suffix like "co.uk" or "github.io", with sites of many people.
  kIsSuffix,
};

// Returns the site for what someone has typed or pasted. `is_allowed` is for
// the sites where agents can go, which can't be too wide.
base::expected<std::string, AgentSiteError> ParseAgentSite(
    std::u16string_view text,
    bool is_allowed);

// Whether `site` is written as ParseAgentSite() does.
bool IsAgentSite(std::string_view site, bool is_allowed);

bool MatchesAgentSite(std::string_view site, const GURL& url);
bool MatchesAnyAgentSite(const std::vector<std::string>& sites,
                         const GURL& url);

// Returns the site to allow or block when someone answers about the page at
// `url`.
std::string GetAgentSiteOf(const GURL& url);

// Whether `url` is of this computer, or of the network that it's in.
bool IsLocalPlace(const GURL& url);

// Returns `site` as it's shown to people, with the letters of other alphabets.
std::u16string GetAgentSiteForDisplay(std::string_view site);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_SITES_H_
