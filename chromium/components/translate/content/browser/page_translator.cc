// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "components/translate/content/browser/page_translator.h"

#include <utility>

#include "components/translate/core/browser/translation_provider.h"
#include "components/user_prefs/user_prefs.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/web_contents.h"

namespace translate {

PageTranslator::PageTranslator(content::WebContents* web_contents)
    : content::WebContentsObserver(web_contents),
      content::WebContentsUserData<PageTranslator>(*web_contents) {}

PageTranslator::~PageTranslator() = default;

// static
TranslationProvider* PageTranslator::GetProvider(
    content::WebContents* web_contents) {
  const PageTranslator* const page = FromWebContents(web_contents);
  if (!page || !page->provider_) {
    return GetTranslationProvider(
        *user_prefs::UserPrefs::Get(web_contents->GetBrowserContext()));
  }
  return page->state_ != State::kStopped && page->provider_->IsAvailable()
             ? page->provider_.get()
             : nullptr;
}

void PageTranslator::SetNextProvider(TranslationProvider* provider) {
  next_provider_ = provider;
}

bool PageTranslator::OnTranslationStarted() {
  const bool changes = provider_ != next_provider_;
  SetProvider(next_provider_);
  return changes;
}

void PageTranslator::OnTranslationReverted() {
  SetProvider(nullptr);
}

void PageTranslator::Stop() {
  SetState(State::kStopped);
}

void PageTranslator::OnBatchSent() {
  SetState(State::kTranslating);
}

void PageTranslator::OnBatchDone(TranslateErrors error) {
  if (state_ != State::kStopped) {
    SetState(error == TranslateErrors::NONE ? State::kWaiting : State::kFailed);
  }
}

base::CallbackListSubscription PageTranslator::RegisterChanged(
    base::RepeatingClosure callback) {
  return changed_callbacks_.Add(std::move(callback));
}

base::WeakPtr<PageTranslator> PageTranslator::GetWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void PageTranslator::PrimaryPageChanged(content::Page& page) {
  SetNextProvider(nullptr);
  SetProvider(nullptr);
}

void PageTranslator::SetProvider(TranslationProvider* provider) {
  if (provider || provider_) {
    provider_ = provider;
    state_ = provider ? State::kTranslating : State::kWaiting;
    changed_callbacks_.Notify();
  }
}

void PageTranslator::SetState(State state) {
  if (state_ != state) {
    state_ = state;
    changed_callbacks_.Notify();
  }
}

WEB_CONTENTS_USER_DATA_KEY_IMPL(PageTranslator);

}  // namespace translate
