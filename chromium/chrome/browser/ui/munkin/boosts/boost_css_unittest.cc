// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_css.h"

#include <string>

#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

using ::testing::EndsWith;
using ::testing::HasSubstr;
using ::testing::Not;

TEST(BoostCssTest, IsEmptyWithoutChanges) {
  Boost boost;
  EXPECT_EQ("", GetBoostCss(boost));
  // Chromium does these.
  boost.is_dark = true;
  boost.text_size = 150;
  EXPECT_EQ("", GetBoostCss(boost));
}

TEST(BoostCssTest, IsEmptyWhenOff) {
  Boost boost;
  boost.color = SK_ColorRED;
  boost.css = "a{color:red}";
  boost.is_on = false;
  EXPECT_EQ("", GetBoostCss(boost));
}

TEST(BoostCssTest, HasEveryPart) {
  Boost boost;
  boost.color = SK_ColorBLUE;
  boost.font = Boost::Font::kSerif;
  boost.hidden = {{.selector = "#a"}, {.selector = "p > b"}};
  boost.css = "h1{color:red}";
  const std::string css = GetBoostCss(boost);
  EXPECT_THAT(css, HasSubstr("feColorMatrix"));
  EXPECT_THAT(css, HasSubstr("Georgia"));
  EXPECT_THAT(css, HasSubstr("\n#a{display:none!important}\n"));
  EXPECT_THAT(css, HasSubstr("\np > b{display:none!important}\n"));
  EXPECT_THAT(css, EndsWith("h1{color:red !important}"));
  // It must be able to be inside of the quotes of the address.
  EXPECT_THAT(css, Not(HasSubstr("<svg")));
}

TEST(BoostCssTest, MakesDeclarationsImportant) {
  EXPECT_EQ("a { color: red !important; margin: 0 !important}",
            MakeImportant("a { color: red; margin: 0}"));
  EXPECT_EQ("a{color:red!important;b:c !important}",
            MakeImportant("a{color:red!important;b:c}"));
  EXPECT_EQ("a{color:red ! IMPORTANT}",
            MakeImportant("a{color:red ! IMPORTANT}"));
  // Someone may still be writing it.
  EXPECT_EQ("a{color:red !important", MakeImportant("a{color:red"));
}

TEST(BoostCssTest, LeavesTheRestAlone) {
  for (const char* const css :
       {"", "a:hover{}", "/* a:b; */", "@import 'a:b;c';",
        "@keyframes x{from{top:0}to{top:1px}}", "@font-face{font-family:x}"}) {
    EXPECT_EQ(css, MakeImportant(css));
  }
}

TEST(BoostCssTest, UnderstandsBlocksAndText) {
  EXPECT_EQ("@media (min-width:1px){a{b:c !important}}",
            MakeImportant("@media (min-width:1px){a{b:c}}"));
  EXPECT_EQ("a{content:\";}\" !important}", MakeImportant("a{content:\";}\"}"));
  EXPECT_EQ("a{b:f(x;y) !important;/*}*/c:d !important}",
            MakeImportant("a{b:f(x;y);/*}*/c:d}"));
  EXPECT_EQ("a{b:c !important;&:hover{d:e !important}}",
            MakeImportant("a{b:c;&:hover{d:e}}"));
}

}  // namespace munkin
