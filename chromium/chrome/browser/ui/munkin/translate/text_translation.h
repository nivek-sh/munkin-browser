// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_TRANSLATION_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_TRANSLATION_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "chrome/browser/ui/munkin/translate/text_pieces.h"
#include "components/translate/core/browser/translation_provider.h"
#include "components/translate/core/common/translate_errors.h"

namespace munkin {

// Returns the code of the language of `text`, or an empty string if it isn't
// clear.
std::string DetectLanguage(const std::u16string& text);

// Translates a text that isn't in the page, like the selected one.
class TextTranslation {
 public:
  // The text up to now, once for each part that is translated.
  using ProgressCallback = base::RepeatingCallback<void(const std::u16string&)>;
  // It can destroy this.
  using DoneCallback = base::OnceCallback<void(translate::TranslateErrors)>;

  // `provider` has to be ready for the languages.
  TextTranslation(translate::TranslationProvider& provider,
                  const std::string& source,
                  const std::string& target,
                  const std::u16string& text,
                  ProgressCallback on_progress,
                  DoneCallback on_done);
  TextTranslation(const TextTranslation&) = delete;
  TextTranslation& operator=(const TextTranslation&) = delete;
  ~TextTranslation();

 private:
  void SendNext();
  void OnTranslated(size_t count,
                    const std::optional<translate::TranslationResult>& result,
                    const std::string& source,
                    translate::TranslateErrors error);

  const translate::TranslationBatchLimits limits_;
  const std::string source_;
  const std::string target_;
  const std::vector<TextPiece> pieces_;
  size_t next_ = 0;
  std::u16string translated_;
  ProgressCallback on_progress_;
  DoneCallback on_done_;
  std::unique_ptr<translate::TranslationSession> session_;
  base::WeakPtrFactory<TextTranslation> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_TEXT_TRANSLATION_H_
