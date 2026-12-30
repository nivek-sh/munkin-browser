// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_sites.h"

#include "base/strings/utf_string_conversions.h"
#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace munkin {
namespace {

std::string Parse(std::u16string_view text) {
  return ParseAgentSite(text, /*is_allowed=*/true).value_or("");
}

AgentSiteError GetError(std::u16string_view text) {
  const auto site = ParseAgentSite(text, /*is_allowed=*/true);
  EXPECT_FALSE(site.has_value()) << base::UTF16ToUTF8(text);
  return site.has_value() ? AgentSiteError() : site.error();
}

TEST(AgentSitesTest, Parses) {
  EXPECT_EQ(Parse(u"github.com"), "github.com");
  EXPECT_EQ(Parse(u"  GitHub.com. "), "github.com");
  EXPECT_EQ(Parse(u"https://www.github.com/"), "github.com");
  EXPECT_EQ(Parse(u"*.github.com"), "github.com");
  EXPECT_EQ(Parse(u"=docs.google.com"), "=docs.google.com");
  EXPECT_EQ(Parse(u"=www.google.com"), "=www.google.com");
  EXPECT_EQ(Parse(u"españa.es"), "xn--espaa-rta.es");
  EXPECT_EQ(Parse(u"localhost"), "localhost");
  EXPECT_EQ(Parse(u"192.168.1.1"), "192.168.1.1");
  EXPECT_EQ(Parse(u"www.com"), "www.com");
}

TEST(AgentSitesTest, RejectsWhatIsNotASite) {
  for (const char16_t* const text :
       {u"", u"=", u"two words.com", u"github", u"file:///c:/", u"a@b.com",
        u"munkin://settings", u"javascript:alert(1)", u"//"}) {
    EXPECT_EQ(GetError(text), AgentSiteError::kNotASite);
  }
}

TEST(AgentSitesTest, RejectsPaths) {
  for (const char16_t* const text :
       {u"github.com/munkin", u"https://github.com/?a", u"github.com#a",
        u"localhost:3000", u"=github.com/a"}) {
    EXPECT_EQ(GetError(text), AgentSiteError::kHasPath);
  }
}

TEST(AgentSitesTest, RejectsSuffixesWhereAgentsCanGo) {
  for (const char16_t* const text : {u"com", u"co.uk", u"github.io"}) {
    EXPECT_EQ(GetError(text), AgentSiteError::kIsSuffix);
    EXPECT_TRUE(ParseAgentSite(text, /*is_allowed=*/false).has_value());
  }
  EXPECT_EQ(Parse(u"munkin.github.io"), "munkin.github.io");
}

TEST(AgentSitesTest, KnowsHowItWritesThem) {
  EXPECT_TRUE(IsAgentSite("github.com", true));
  EXPECT_TRUE(IsAgentSite("=github.com", true));
  EXPECT_FALSE(IsAgentSite("GitHub.com", true));
  EXPECT_FALSE(IsAgentSite("github.com/", true));
  EXPECT_FALSE(IsAgentSite("com", true));
  EXPECT_TRUE(IsAgentSite("com", false));
}

TEST(AgentSitesTest, Matches) {
  EXPECT_TRUE(MatchesAgentSite("github.com", GURL("https://github.com/a?b")));
  EXPECT_TRUE(MatchesAgentSite("github.com", GURL("http://gist.github.com:8")));
  EXPECT_TRUE(MatchesAgentSite("github.com", GURL("https://github.com./")));
  EXPECT_FALSE(MatchesAgentSite("github.com", GURL("https://mygithub.com/")));
  EXPECT_FALSE(
      MatchesAgentSite("github.com", GURL("https://github.com.evil.net/")));
  EXPECT_FALSE(
      MatchesAgentSite("github.com", GURL("https://evil.net/github.com")));
  EXPECT_FALSE(
      MatchesAgentSite("github.com", GURL("https://github.com@evil.net/")));

  EXPECT_TRUE(MatchesAgentSite("=google.com", GURL("https://google.com/")));
  EXPECT_TRUE(MatchesAgentSite("=google.com", GURL("https://google.com./")));
  EXPECT_FALSE(
      MatchesAgentSite("=google.com", GURL("https://mail.google.com/")));

  EXPECT_TRUE(MatchesAgentSite("10.0.0.1", GURL("http://10.0.0.1/")));
  EXPECT_TRUE(MatchesAgentSite("10.0.0.1", GURL("http://0x0a.0.0.1/")));
}

TEST(AgentSitesTest, OnlyMatchesWebPages) {
  for (const char* const url :
       {"", "file:///github.com/a", "chrome://github.com/",
        "blob:https://github.com/1", "view-source:https://github.com/",
        "chrome-extension://github.com/", "about:blank"}) {
    EXPECT_FALSE(MatchesAgentSite("github.com", GURL(url))) << url;
  }
}

TEST(AgentSitesTest, ShowsOtherAlphabets) {
  EXPECT_EQ(GetAgentSiteForDisplay("=xn--espaa-rta.es"), u"=españa.es");
  EXPECT_EQ(GetAgentSiteForDisplay("github.com"), u"github.com");
}

}  // namespace
}  // namespace munkin
