// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/site_rules.h"

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "components/url_formatter/url_formatter.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace munkin {

namespace {

constexpr std::string_view kWww = "www.";

GURL ToUrl(std::string_view site) {
  return GURL(base::StrCat({url::kHttpsScheme, "://", site}));
}

// Returns the host and the port, if the address has one of its own.
std::string GetHostAndPort(const GURL& url) {
  std::string host(url.host());
  if (host.ends_with('.')) {
    host.pop_back();
  }
  // "www.com" is a site too.
  if (host.starts_with(kWww) &&
      host.find('.', kWww.size()) != std::string::npos) {
    host.erase(0, kWww.size());
  }
  return url.has_port() ? base::StrCat({host, ":", url.port()}) : host;
}

}  // namespace

std::optional<std::string> ParseSite(std::u16string_view text) {
  std::string typed = base::UTF16ToUTF8(
      base::TrimWhitespace(text, base::TrimPositions::TRIM_ALL));
  if (typed.find("://") == std::string::npos) {
    if (typed.starts_with("*.")) {
      typed.erase(0, 2);
    }
    typed.insert(0, "https://");
  }
  const GURL url(typed);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || url.has_username() ||
      url.has_password()) {
    return std::nullopt;
  }
  const std::string host = GetHostAndPort(url);
  // What can't be in a host, like a space, is escaped.
  if (host.empty() || host.find('%') != std::string::npos) {
    return std::nullopt;
  }
  return base::StrCat(
      {host, base::TrimString(url.path(), "/", base::TRIM_TRAILING)});
}

std::string GetSite(const GURL& url) {
  return url.is_valid() && url.SchemeIsHTTPOrHTTPS() ? GetHostAndPort(url)
                                                     : std::string();
}

std::optional<SiteMatch> MatchSite(std::string_view site, const GURL& url) {
  const GURL site_url = ToUrl(site);
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || !site_url.is_valid() ||
      !url.DomainIs(site_url.host())) {
    return std::nullopt;
  }
  if (site_url.has_port() && site_url.port() != url.port()) {
    return std::nullopt;
  }
  const std::string_view path =
      base::TrimString(site_url.path(), "/", base::TRIM_TRAILING);
  const std::string_view page = url.path();
  // "/munkin" is the start of "/munkin/browser", but not of "/munkins".
  if (!base::StartsWith(page, path, base::CompareCase::INSENSITIVE_ASCII) ||
      (page.size() > path.size() && page[path.size()] != '/')) {
    return std::nullopt;
  }
  return SiteMatch{.host_length = site_url.host().size(),
                   .has_port = site_url.has_port(),
                   .path_length = path.size()};
}

std::u16string GetSiteForDisplay(std::string_view site) {
  return url_formatter::FormatUrl(ToUrl(site),
                                  url_formatter::kFormatUrlOmitDefaults |
                                      url_formatter::kFormatUrlOmitHTTPS,
                                  base::UnescapeRule::SPACES, nullptr, nullptr,
                                  nullptr);
}

}  // namespace munkin
