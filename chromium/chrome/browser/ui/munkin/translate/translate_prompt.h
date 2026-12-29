// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PROMPT_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PROMPT_H_

#include <optional>
#include <string>
#include <string_view>

#include "components/translate/core/browser/translation_provider.h"

namespace munkin {

// What the AI has to know before the first text.
std::string GetTranslateInstructions();

// Returns what to send for `request`. The languages are names in English, and
// `source` is empty if it isn't known. `mark` is something that the page can't
// guess, so that it can't pretend to be anything else.
std::string BuildTranslatePrompt(const translate::TranslationRequest& request,
                                 std::string_view source,
                                 std::string_view target,
                                 std::string_view mark);

// Reads the answer to BuildTranslatePrompt(). There's no value unless it has
// exactly the segments and the runs of `request`, because a text in the wrong
// place is worse than none.
std::optional<translate::TranslationResult> ParseTranslateAnswer(
    std::string_view answer,
    const translate::TranslationRequest& request);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TRANSLATE_PROMPT_H_
