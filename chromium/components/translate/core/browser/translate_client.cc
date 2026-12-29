// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "components/translate/core/browser/translate_client.h"

#include "components/translate/core/browser/translation_provider.h"

namespace translate {

TranslationProvider* TranslateClient::GetPageTranslationProvider() {
  return GetTranslationProvider(*GetPrefs());
}

bool TranslateClient::OnTranslationStarted() {
  return false;
}

bool TranslateClient::OnTranslationReverted() {
  return false;
}

}  // namespace translate
