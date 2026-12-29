// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_TRANSLATE_AI_TRANSLATOR_H_
#define CHROME_BROWSER_UI_MUNKIN_TRANSLATE_AI_TRANSLATOR_H_

#include <memory>
#include <string>

#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "chrome/browser/profiles/profile_keyed_service_factory.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "components/keyed_service/core/keyed_service.h"
#include "components/translate/core/browser/translation_provider.h"

class PrefService;
class Profile;

namespace munkin {

class AiService;

// Translates with the person's own AI. It's never the provider of the profile,
// only the one of the pages and the texts for which they ask it, so nothing is
// sent on its own.
class AiTranslator : public KeyedService,
                     public translate::TranslationProvider {
 public:
  AiTranslator(PrefService* prefs, AiService* ai);
  AiTranslator(const AiTranslator&) = delete;
  AiTranslator& operator=(const AiTranslator&) = delete;
  ~AiTranslator() override;

  AgentChoice GetChoice() const;
  void SetChoice(const AgentChoice& choice);
  AiService& ai() const { return *ai_; }

  // What went wrong the last time, to show it, or an empty string.
  const std::u16string& last_error() const { return last_error_; }

  // translate::TranslationProvider:
  std::string GetId() const override;
  std::u16string GetName() const override;
  bool IsAvailable() const override;
  bool SendsTextOffDevice() const override;
  translate::TranslationBatchLimits GetBatchLimits() const override;
  std::unique_ptr<translate::TranslationSession> StartSession(
      const GURL& url) override;

 private:
  class Session;

  const raw_ref<PrefService> prefs_;
  const raw_ref<AiService> ai_;
  std::u16string last_error_;
  base::WeakPtrFactory<AiTranslator> weak_factory_{this};
};

class AiTranslatorFactory : public ProfileKeyedServiceFactory {
 public:
  // Returns null for incognito and guest profiles.
  static AiTranslator* GetForProfile(Profile* profile);
  static AiTranslatorFactory* GetInstance();

 private:
  friend class base::NoDestructor<AiTranslatorFactory>;
  AiTranslatorFactory();
  ~AiTranslatorFactory() override;

  // ProfileKeyedServiceFactory:
  std::unique_ptr<KeyedService> BuildServiceInstanceForBrowserContext(
      content::BrowserContext* context) const override;
  void RegisterProfilePrefs(
      user_prefs::PrefRegistrySyncable* registry) override;
};

// Returns the name to show of an effort, like "Low".
std::u16string DescribeEffort(const std::string& effort);

// Returns the message that says which company gets what is translated.
std::u16string GetDestination(AgentProgram program);

// Returns the message for an error of AgentSession.
std::u16string DescribeError(AgentProgram program,
                             int error,
                             const std::string& detail);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_TRANSLATE_AI_TRANSLATOR_H_
