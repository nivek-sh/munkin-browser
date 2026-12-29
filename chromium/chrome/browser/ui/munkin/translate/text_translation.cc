// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/text_translation.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/bind_post_task.h"
#include "components/translate/core/browser/translate_download_manager.h"
#include "third_party/cld_3/src/src/nnet_language_identifier.h"
#include "url/gurl.h"

namespace munkin {

namespace {

constexpr size_t kMaxPieceLength = 1000;

}  // namespace

std::string DetectLanguage(const std::u16string& text) {
  // Even a few words are better than nothing, if it's sure about them.
  chrome_lang_id::NNetLanguageIdentifier identifier(/*min_num_bytes=*/12,
                                                    /*max_num_bytes=*/1000);
  const chrome_lang_id::NNetLanguageIdentifier::Result result =
      identifier.FindLanguage(base::UTF16ToUTF8(text));
  // The ones like "ja-Latn" are written with other letters.
  if (!result.is_reliable || result.language.contains("-Latn") ||
      result.language == chrome_lang_id::NNetLanguageIdentifier::kUnknown) {
    return std::string();
  }
  return translate::TranslateDownloadManager::GetLanguageCode(result.language);
}

TextTranslation::TextTranslation(translate::TranslationProvider& provider,
                                 const std::string& source,
                                 const std::string& target,
                                 const std::u16string& text,
                                 ProgressCallback on_progress,
                                 DoneCallback on_done)
    : limits_(provider.GetBatchLimits()),
      source_(source),
      target_(target),
      pieces_(SplitIntoPieces(text, kMaxPieceLength)),
      on_progress_(std::move(on_progress)),
      on_done_(std::move(on_done)),
      session_(provider.StartSession(GURL())) {
  SendNext();
}

TextTranslation::~TextTranslation() = default;

void TextTranslation::SendNext() {
  if (next_ == pieces_.size()) {
    std::move(on_done_).Run(translate::TranslateErrors::NONE);
    return;
  }
  translate::TranslationRequest request;
  request.source_lang = source_;
  request.target_lang = target_;
  size_t characters = 0;
  for (size_t i = next_;
       i < pieces_.size() && request.segments.size() < limits_.max_segments;
       ++i) {
    characters += pieces_[i].text.size();
    if (characters > limits_.max_characters && !request.segments.empty()) {
      break;
    }
    translate::TranslationSegment& segment = request.segments.emplace_back();
    segment.runs.push_back({.text = pieces_[i].text});
    segment.element = "p";
  }
  // Some errors come right away, before whoever asked is ready for them.
  session_->Translate(request,
                      base::BindPostTaskToCurrentDefault(base::BindOnce(
                          &TextTranslation::OnTranslated,
                          weak_factory_.GetWeakPtr(), request.segments.size())));
}

void TextTranslation::OnTranslated(
    size_t count,
    const std::optional<translate::TranslationResult>& result,
    const std::string& source,
    translate::TranslateErrors error) {
  if (error != translate::TranslateErrors::NONE || !result ||
      result->size() != count) {
    std::move(on_done_).Run(error == translate::TranslateErrors::NONE
                                ? translate::TranslateErrors::TRANSLATION_ERROR
                                : error);
    return;
  }
  for (const std::vector<std::u16string>& runs : *result) {
    const TextPiece& piece = pieces_[next_++];
    translated_ += piece.separator;
    translated_ += runs.empty() || runs.front().empty() ? piece.text
                                                        : runs.front();
  }
  const base::WeakPtr<TextTranslation> weak_this = weak_factory_.GetWeakPtr();
  on_progress_.Run(translated_);
  if (weak_this) {
    SendNext();
  }
}

}  // namespace munkin
