// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/text_pieces.h"

#include <algorithm>
#include <utility>

#include "base/strings/string_util.h"
#include "base/third_party/icu/icu_utf.h"

namespace munkin {

namespace {

// The ends of a sentence, also in Chinese and Japanese, that don't have spaces.
constexpr std::u16string_view kSentenceEnds = u".!?\u2026\u3002\uff01\uff1f";

bool IsWideEnd(char16_t c) {
  return c == u'\u3002' || c == u'\uff01' || c == u'\uff1f';
}

// Returns how much of `line`, that is longer than `max_length`, goes first.
size_t FindCut(std::u16string_view line, size_t max_length) {
  size_t word = 0;
  for (size_t i = max_length; i > 0; --i) {
    const char16_t last = line[i - 1];
    const bool is_before_space = base::IsUnicodeWhitespace(line[i]);
    if (IsWideEnd(last) ||
        (is_before_space && kSentenceEnds.contains(last))) {
      return i;
    }
    if (!word && is_before_space) {
      word = i;
    }
  }
  if (word) {
    return word;
  }
  // Not between the two halves of a character.
  return max_length > 1 && CBU16_IS_TRAIL(line[max_length])
             ? max_length - 1
             : max_length;
}

}  // namespace

std::vector<TextPiece> SplitIntoPieces(std::u16string_view text,
                                       size_t max_length) {
  std::vector<TextPiece> pieces;
  std::u16string separator;
  while (!text.empty()) {
    const size_t start =
        std::ranges::find_if_not(text, &base::IsUnicodeWhitespace<char16_t>) -
        text.begin();
    separator += text.substr(0, start);
    text.remove_prefix(start);
    if (text.empty()) {
      break;
    }
    std::u16string_view piece =
        text.substr(0, std::min(text.find_first_of(u"\r\n"), text.size()));
    if (piece.size() > max_length) {
      piece = piece.substr(0, FindCut(piece, max_length));
    }
    text.remove_prefix(piece.size());
    const std::u16string_view trimmed =
        base::TrimWhitespace(piece, base::TRIM_TRAILING);
    pieces.push_back({.separator = std::exchange(separator, {}),
                      .text = std::u16string(trimmed)});
    separator = piece.substr(trimmed.size());
  }
  return pieces;
}

}  // namespace munkin
