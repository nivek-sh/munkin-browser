// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef COMPONENTS_TRANSLATE_CONTENT_BROWSER_PAGE_TRANSLATOR_H_
#define COMPONENTS_TRANSLATE_CONTENT_BROWSER_PAGE_TRANSLATOR_H_

#include "base/callback_list.h"
#include "base/functional/callback_forward.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "components/translate/core/common/translate_errors.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace content {
class Page;
class WebContents;
}  // namespace content

namespace translate {

class TranslationProvider;

// Knows which provider translates the page of a tab, if it isn't the one of the
// profile, and how the translation goes.
class PageTranslator : public content::WebContentsObserver,
                       public content::WebContentsUserData<PageTranslator> {
 public:
  enum class State {
    // There's nothing to translate for now.
    kWaiting,
    kTranslating,
    // It doesn't translate anything else, and what is translated stays.
    kStopped,
    kFailed,
  };

  PageTranslator(const PageTranslator&) = delete;
  PageTranslator& operator=(const PageTranslator&) = delete;
  ~PageTranslator() override;

  // Returns the provider for the page of `web_contents`, or null if there's
  // none or if it has to stop.
  static TranslationProvider* GetProvider(content::WebContents* web_contents);

  // The translations that start from now on use `provider`, that has to outlive
  // the tab, or the one of the profile if it's null.
  void SetNextProvider(TranslationProvider* provider);
  // A translation starts now. Returns whether the page changes of provider.
  bool OnTranslationStarted();
  // Someone wants the page as it was.
  void OnTranslationReverted();
  // Nothing else of the page is translated.
  void Stop();

  // Null if it's the one of the profile.
  TranslationProvider* provider() const { return provider_; }
  State state() const { return state_; }

  // The state after sending a batch, and after its answer.
  void OnBatchSent();
  void OnBatchDone(TranslateErrors error);

  // `callback` runs when the provider or the state change.
  base::CallbackListSubscription RegisterChanged(
      base::RepeatingClosure callback);

  base::WeakPtr<PageTranslator> GetWeakPtr();

  // content::WebContentsObserver:
  void PrimaryPageChanged(content::Page& page) override;

 private:
  friend class content::WebContentsUserData<PageTranslator>;
  explicit PageTranslator(content::WebContents* web_contents);

  void SetProvider(TranslationProvider* provider);
  void SetState(State state);

  raw_ptr<TranslationProvider> provider_ = nullptr;
  raw_ptr<TranslationProvider> next_provider_ = nullptr;
  State state_ = State::kWaiting;
  base::RepeatingClosureList changed_callbacks_;
  base::WeakPtrFactory<PageTranslator> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace translate

#endif  // COMPONENTS_TRANSLATE_CONTENT_BROWSER_PAGE_TRANSLATOR_H_
