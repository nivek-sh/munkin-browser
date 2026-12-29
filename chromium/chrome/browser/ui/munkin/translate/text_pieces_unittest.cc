// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/text_pieces.h"

#include <string>

#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

using ::testing::ElementsAre;
using ::testing::IsEmpty;

TEST(TextPiecesTest, SplitsLines) {
  EXPECT_THAT(SplitIntoPieces(u"One.\n\n  Two three \r\nFour\n", 100),
              ElementsAre(TextPiece{u"", u"One."},
                          TextPiece{u"\n\n  ", u"Two three"},
                          TextPiece{u" \r\n", u"Four"}));
}

TEST(TextPiecesTest, HasNothingWithoutText) {
  EXPECT_THAT(SplitIntoPieces(u"", 100), IsEmpty());
  EXPECT_THAT(SplitIntoPieces(u" \n\t ", 100), IsEmpty());
}

TEST(TextPiecesTest, CutsLongLinesAfterASentence) {
  EXPECT_THAT(SplitIntoPieces(u"It is 3.5 now. And then some more", 20),
              ElementsAre(TextPiece{u"", u"It is 3.5 now."},
                          TextPiece{u" ", u"And then some more"}));
}

TEST(TextPiecesTest, CutsLongSentencesAfterAWord) {
  EXPECT_THAT(SplitIntoPieces(u"one two three", 9),
              ElementsAre(TextPiece{u"", u"one two"},
                          TextPiece{u" ", u"three"}));
}

TEST(TextPiecesTest, CutsJapaneseWithoutSpaces) {
  EXPECT_THAT(SplitIntoPieces(u"\u732b\u3002\u72ac\u72ac\u72ac", 4),
              ElementsAre(TextPiece{u"", u"\u732b\u3002"},
                          TextPiece{u"", u"\u72ac\u72ac\u72ac"}));
}

TEST(TextPiecesTest, DoesNotCutACharacter) {
  const std::u16string cats = u"\U0001f431\U0001f431\U0001f431";
  EXPECT_THAT(SplitIntoPieces(cats, 3),
              ElementsAre(TextPiece{u"", u"\U0001f431"},
                          TextPiece{u"", u"\U0001f431"},
                          TextPiece{u"", u"\U0001f431"}));
}

}  // namespace munkin
