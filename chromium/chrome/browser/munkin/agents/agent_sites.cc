// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_sites.h"

#include <algorithm>

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "components/url_formatter/url_formatter.h"
#include "net/base/ip_address.h"
#include "net/base/registry_controlled_domains/registry_controlled_domain.h"
#include "net/base/url_util.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

constexpr char kExact = '=';

std::string_view GetHost(std::string_view site) {
  return site.starts_with(kExact) ? site.substr(1) : site;
}

bool IsSuffix(const std::string& host) {
  return net::registry_controlled_domains::HostIsRegistryIdentifier(
      host, net::registry_controlled_domains::INCLUDE_PRIVATE_REGISTRIES);
}

}  // namespace

base::expected<std::string, AgentSiteError> ParseAgentSite(
    std::u16string_view text,
    bool is_allowed) {
  std::string typed = base::UTF16ToUTF8(
      base::TrimWhitespace(text, base::TrimPositions::TRIM_ALL));
  const bool is_exact = typed.starts_with(kExact);
  if (is_exact) {
    typed.erase(0, 1);
  } else if (typed.starts_with("*.")) {
    typed.erase(0, 2);
  }
  if (typed.find("://") == std::string::npos) {
    typed.insert(0, "https://");
  }
  const GURL url(typed);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
      url.has_password()) {
    return base::unexpected(AgentSiteError::kNotASite);
  }
  std::string host(url.host());
  if (host.ends_with('.')) {
    host.pop_back();
  }
  // What can't be in a host, like a space, is escaped.
  if (host.empty() || host.contains('%')) {
    return base::unexpected(AgentSiteError::kNotASite);
  }
  if (!url.HostIsIPAddress() && host != "localhost") {
    const bool is_suffix = IsSuffix(host);
    if (!is_suffix && !host.contains('.')) {
      return base::unexpected(AgentSiteError::kNotASite);
    }
    if (is_suffix && is_allowed && !is_exact) {
      return base::unexpected(AgentSiteError::kIsSuffix);
    }
  }
  if (url.path().size() > 1 || url.has_query() || url.has_ref() ||
      url.has_port()) {
    return base::unexpected(AgentSiteError::kHasPath);
  }
  // The one that people mean is the whole site.
  constexpr std::string_view kWww = "www.";
  if (!is_exact && host.starts_with(kWww) &&
      host.find('.', kWww.size()) != std::string::npos &&
      !IsSuffix(host.substr(kWww.size()))) {
    host.erase(0, kWww.size());
  }
  return is_exact ? base::StrCat({std::string(1, kExact), host}) : host;
}

bool IsAgentSite(std::string_view site, bool is_allowed) {
  const auto parsed = ParseAgentSite(base::UTF8ToUTF16(site), is_allowed);
  return parsed.has_value() && *parsed == site;
}

bool MatchesAgentSite(std::string_view site, const GURL& url) {
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
    return false;
  }
  const std::string_view host = GetHost(site);
  if (host.empty()) {
    return false;
  }
  if (site.starts_with(kExact) || url.HostIsIPAddress()) {
    std::string_view page = url.host();
    if (page.ends_with('.')) {
      page.remove_suffix(1);
    }
    return page == host;
  }
  return url.DomainIs(host);
}

bool MatchesAnyAgentSite(const std::vector<std::string>& sites,
                         const GURL& url) {
  return std::ranges::any_of(sites, [&](const std::string& site) {
    return MatchesAgentSite(site, url);
  });
}

std::string GetAgentSiteOf(const GURL& url) {
  const std::string host(url.host());
  const auto site =
      ParseAgentSite(base::UTF8ToUTF16(host), /*is_allowed=*/true);
  return site.has_value() ? *site
                          : base::StrCat({std::string(1, kExact), host});
}

bool IsLocalPlace(const GURL& url) {
  if (url.HostIsIPAddress()) {
    net::IPAddress address;
    return !address.AssignFromIPLiteral(url.HostNoBrackets()) ||
           !address.IsPubliclyRoutable();
  }
  std::string_view host = url.host();
  if (host.ends_with('.')) {
    host.remove_suffix(1);
  }
  // Only networks have names without a dot.
  return net::IsLocalhost(url) || host.find('.') == std::string_view::npos ||
         host.ends_with(".local") || host.ends_with(".lan") ||
         host.ends_with(".internal") || host.ends_with(".home.arpa");
}

std::u16string GetAgentSiteForDisplay(std::string_view site) {
  const std::u16string host =
      url_formatter::IDNToUnicode(std::string(GetHost(site)));
  return site.starts_with(kExact) ? base::StrCat({u"=", host}) : host;
}

}  // namespace munkin
