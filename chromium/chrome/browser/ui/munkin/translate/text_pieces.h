// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_PIECES_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_PIECES_H_

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace munkin {

// Part of a text that is translated on its own.
struct TextPiece {
  friend bool operator==(const TextPiece&, const TextPiece&) = default;

  // What there is before it and isn't translated, like the end of a line.
  std::u16string separator;
  std::u16string text;
};

// Splits `text` into its lines, and the ones that are longer than `max_length`
// where a sentence ends, or at least a word. Together they are the same as
// `text`, apart from the spaces at the end.
std::vector<TextPiece> SplitIntoPieces(std::u16string_view text,
                                       size_t max_length);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_PIECES_H_
