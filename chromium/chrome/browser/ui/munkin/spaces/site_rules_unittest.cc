// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/site_rules.h"

#include "testing/gtest/include/gtest/gtest.h"
#include "url/gurl.h"

namespace munkin {

TEST(SiteRulesTest, ParsesWhatPeopleWrite) {
  EXPECT_EQ("github.com", ParseSite(u"github.com"));
  EXPECT_EQ("github.com", ParseSite(u"  GitHub.com/ "));
  EXPECT_EQ("github.com", ParseSite(u"https://www.github.com/?tab=1#top"));
  EXPECT_EQ("github.com", ParseSite(u"*.github.com"));
  EXPECT_EQ("mail.google.com", ParseSite(u"http://mail.google.com"));
  EXPECT_EQ("github.com/munkin", ParseSite(u"github.com/munkin/"));
  EXPECT_EQ("localhost:3000", ParseSite(u"localhost:3000"));
  EXPECT_EQ("www.com", ParseSite(u"www.com"));
  EXPECT_EQ("xn--espaa-rta.es", ParseSite(u"españa.es"));
}

TEST(SiteRulesTest, RejectsWhatIsNotASite) {
  EXPECT_FALSE(ParseSite(u""));
  EXPECT_FALSE(ParseSite(u"   "));
  EXPECT_FALSE(ParseSite(u"my site"));
  EXPECT_FALSE(ParseSite(u"munkin://settings"));
  EXPECT_FALSE(ParseSite(u"file:///C:/page.html"));
  EXPECT_FALSE(ParseSite(u"someone@example.com"));
}

TEST(SiteRulesTest, GetsTheSiteOfAPage) {
  EXPECT_EQ("github.com", GetSite(GURL("https://www.github.com/munkin?a=b")));
  EXPECT_EQ("localhost:3000", GetSite(GURL("http://localhost:3000/a")));
  EXPECT_EQ("", GetSite(GURL("chrome://settings")));
  EXPECT_EQ("", GetSite(GURL()));
}

TEST(SiteRulesTest, MatchesSubdomains) {
  EXPECT_TRUE(MatchSite("github.com", GURL("https://github.com/")));
  EXPECT_TRUE(MatchSite("github.com", GURL("http://gist.github.com/a")));
  EXPECT_FALSE(MatchSite("github.com", GURL("https://notgithub.com/")));
  EXPECT_FALSE(MatchSite("gist.github.com", GURL("https://github.com/")));
  EXPECT_FALSE(MatchSite("github.com", GURL("chrome://settings")));
  EXPECT_FALSE(MatchSite("", GURL("https://github.com/")));
}

TEST(SiteRulesTest, MatchesWholePartsOfThePath) {
  EXPECT_TRUE(
      MatchSite("github.com/munkin", GURL("https://github.com/munkin")));
  EXPECT_TRUE(MatchSite("github.com/munkin",
                        GURL("https://github.com/Munkin/browser")));
  EXPECT_FALSE(
      MatchSite("github.com/munkin", GURL("https://github.com/munkins")));
  EXPECT_FALSE(MatchSite("github.com/munkin", GURL("https://github.com/")));
}

TEST(SiteRulesTest, MatchesThePortOnlyIfItHasOne) {
  EXPECT_TRUE(MatchSite("localhost", GURL("http://localhost:3000/")));
  EXPECT_TRUE(MatchSite("localhost:3000", GURL("http://localhost:3000/")));
  EXPECT_FALSE(MatchSite("localhost:3000", GURL("http://localhost:4000/")));
}

TEST(SiteRulesTest, TheClosestMatchIsTheGreatest) {
  const GURL page("https://gist.github.com/munkin/1");
  EXPECT_GT(MatchSite("gist.github.com", page), MatchSite("github.com", page));
  EXPECT_GT(MatchSite("github.com/munkin", page),
            MatchSite("github.com", page));
}

TEST(SiteRulesTest, ShowsOtherAlphabets) {
  EXPECT_EQ(u"github.com/munkin", GetSiteForDisplay("github.com/munkin"));
  EXPECT_EQ(u"github.com", GetSiteForDisplay("github.com"));
  EXPECT_EQ(u"españa.es", GetSiteForDisplay("xn--espaa-rta.es"));
}

}  // namespace munkin
