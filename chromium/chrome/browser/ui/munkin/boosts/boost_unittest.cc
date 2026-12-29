// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost.h"

#include <string>

#include "base/strings/string_number_conversions.h"
#include "base/test/values_test_util.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

Boost Parse(const char* json) {
  return Boost::FromValue(base::test::ParseJsonDict(json));
}

}  // namespace

TEST(BoostTest, KeepsEverything) {
  Boost boost;
  boost.is_on = false;
  boost.color = SkColorSetRGB(0x8b, 0x5c, 0xf6);
  boost.intensity = 80;
  boost.is_dark = true;
  boost.font = Boost::Font::kMono;
  boost.text_size = 120;
  boost.hidden = {{.selector = "#a > b", .name = "A"}, {.selector = ".c"}};
  boost.css = "h1 { color: red }";
  EXPECT_EQ(boost, Boost::FromValue(boost.ToValue()));
  EXPECT_FALSE(boost.IsEmpty());
}

TEST(BoostTest, StartsEmpty) {
  EXPECT_TRUE(Boost().IsEmpty());
  EXPECT_EQ(Boost(), Parse("{}"));
  EXPECT_TRUE(Parse("{}").is_on);
}

TEST(BoostTest, DropsWhatIsNotValid) {
  const Boost boost = Parse(R"({
    "color": "red;}", "intensity": 900, "font": "Comic Sans", "text_size": 1,
    "hidden": [{"selector": "a{}b"}, {"name": "x"}, 3, {"selector": "p"}],
    "css": 5})");
  EXPECT_FALSE(boost.color);
  EXPECT_EQ(Boost::kMaxIntensity, boost.intensity);
  EXPECT_EQ(Boost::Font::kOriginal, boost.font);
  EXPECT_EQ(Boost::kMinTextSize, boost.text_size);
  ASSERT_EQ(1u, boost.hidden.size());
  EXPECT_EQ("p", boost.hidden[0].selector);
  EXPECT_EQ("", boost.css);
}

TEST(BoostTest, KnowsSafeSelectors) {
  for (const char* const selector :
       {"p", "#a > .b:nth-of-type(2)", "div[data-testid=\"side: bar\"]",
        "a:not(.b, .c)", "main ~ aside", "[class*='ad']"}) {
    EXPECT_TRUE(IsSafeSelector(selector)) << selector;
  }
  for (const char* const selector :
       {"", "a{", "a}b", "a;b", "a(", "a)", "[a", "a]", "a[b=\"c]", "a/*",
        "@media", "a\\", "</style>"}) {
    EXPECT_FALSE(IsSafeSelector(selector)) << selector;
  }
}

TEST(BoostTest, KnowsWhatLoadsThings) {
  for (const char* const css :
       {"a{background:url(https://x.example/)}", "a{background:URL( x )}",
        "@import 'x';", "@IMPORT \"x\";", "a{background:u\\72l(x)}",
        "a{background:\\75 rl(x)}", "a{background:image-set('x' 1x)}",
        "@font-face{src:local(x)}", "@\\69mport 'x';"}) {
    EXPECT_TRUE(CanLoadThings(css)) << css;
  }
  for (const char* const css :
       {"", "a{color:red}", "a{background:linear-gradient(red,blue)}",
        ".curl{margin:0}", "@media print{a{color:red}}"}) {
    EXPECT_FALSE(CanLoadThings(css)) << css;
  }
}

}  // namespace munkin
