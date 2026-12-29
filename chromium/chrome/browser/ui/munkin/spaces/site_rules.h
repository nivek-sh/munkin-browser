// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_RULES_H_
#define CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_RULES_H_

#include <compare>
#include <optional>
#include <string>
#include <string_view>

class GURL;

namespace munkin {

// A site that always opens in the same space is text like "github.com" or
// "github.com/munkin": a host, which includes its subdomains, and maybe a port
// and the start of a path.

// Returns the site for what someone has typed or pasted, which can be a whole
// address, or no value if it isn't one.
std::optional<std::string> ParseSite(std::u16string_view text);

// Returns the site of the page at `url`, without its path, or an empty string
// if it isn't a web page.
std::string GetSite(const GURL& url);

// How closely a site matches a page, to choose one when several do.
struct SiteMatch {
  size_t host_length = 0;
  bool has_port = false;
  size_t path_length = 0;

  auto operator<=>(const SiteMatch&) const = default;
};
std::optional<SiteMatch> MatchSite(std::string_view site, const GURL& url);

// Returns `site` as it's shown to people, with the letters of other alphabets.
std::u16string GetSiteForDisplay(std::string_view site);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SPACES_SITE_RULES_H_
