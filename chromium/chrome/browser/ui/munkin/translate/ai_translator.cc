// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/translate/ai_translator.h"

#include <optional>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "base/time/time.h"
#include "base/token.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/ai/agent_session.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/translate/text_translation.h"
#include "chrome/browser/ui/munkin/translate/translate_prefs.h"
#include "chrome/browser/ui/munkin/translate/translate_prompt.h"
#include "chrome/grit/generated_resources.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// The page waits a bit more than this, see ai-translation.patch.
constexpr base::TimeDelta kMaxTime = base::Minutes(3);
// What has been translated before helps with the next texts, but the program
// reads it again every time.
constexpr int kMaxBatchesPerSession = 12;

// Returns the name of `language` in English, or an empty string if it's a code
// for an unknown one.
std::string GetLanguageName(const std::string& language) {
  if (language.empty() || language == "auto" || language == "und") {
    return std::string();
  }
  return base::UTF16ToUTF8(
      l10n_util::GetDisplayNameForLocale(language, "en", /*is_for_ui=*/false));
}

// Translating doesn't need much thinking, and takes many texts.
AgentChoice GetFastChoice(AgentProgram program) {
  switch (program) {
    case AgentProgram::kClaude:
      return {.program = program, .model = "haiku", .effort = "low"};
    case AgentProgram::kCodex:
      return {.program = program, .effort = "low"};
    case AgentProgram::kAntigravity:
    case AgentProgram::kOpenCode:
      return {.program = program};
  }
}

// Returns the language that `request` is from. If the page doesn't tell it, it's
// a guess, that is never the language to translate to: someone asked for the
// translation, so there's something to translate.
std::string GetSourceLanguage(const translate::TranslationRequest& request) {
  if (request.source_lang != "auto") {
    return request.source_lang;
  }
  std::u16string text;
  for (const translate::TranslationSegment& segment : request.segments) {
    for (const translate::TranslationRun& run : segment.runs) {
      text += run.text;
    }
    text += u'\n';
  }
  const std::string language = DetectLanguage(text);
  return language.empty() || language == request.target_lang ? "und" : language;
}

}  // namespace

class AiTranslator::Session : public translate::TranslationSession {
 public:
  explicit Session(base::WeakPtr<AiTranslator> translator)
      : translator_(std::move(translator)) {}
  ~Session() override = default;

  // translate::TranslationSession:
  void Translate(const translate::TranslationRequest& request,
                 TranslateCallback callback) override {
    if (!translator_ || !translator_->IsAvailable()) {
      std::move(callback).Run(
          std::nullopt, request.source_lang,
          translate::TranslateErrors::INITIALIZATION_ERROR);
      return;
    }
    // The page asks for one batch at a time, so there's nothing to wait for.
    if (!agent_ || agent_->has_failed() || agent_->is_answering() ||
        batches_ >= kMaxBatchesPerSession) {
      choice_ = translator_->GetChoice();
      agent_ = std::make_unique<AgentSession>(&translator_->ai(), choice_,
                                              GetTranslateInstructions());
      batches_ = 0;
    }
    ++batches_;
    const std::string mark = base::Token::CreateRandom().ToString();
    agent_->Ask(
        BuildTranslatePrompt(request, GetLanguageName(request.source_lang),
                             GetLanguageName(request.target_lang), mark),
        kMaxTime,
        base::BindOnce(&Session::OnAnswer, base::Unretained(this), request,
                       std::move(callback)));
  }

 private:
  void OnAnswer(translate::TranslationRequest request,
                TranslateCallback callback,
                AgentSession::Answer answer) {
    std::optional<translate::TranslationResult> result;
    auto error = translate::TranslateErrors::NONE;
    std::u16string message;
    if (answer.error) {
      // Trying again on its own would only spend more of the subscription.
      error = translate::TranslateErrors::INITIALIZATION_ERROR;
      message =
          DescribeError(choice_.program, answer.error, answer.error_detail);
    } else {
      result = ParseTranslateAnswer(answer.text, request);
      if (!result) {
        // The page tries it again, with a new conversation.
        error = translate::TranslateErrors::TRANSLATION_ERROR;
        message = l10n_util::GetStringFUTF16(
            IDS_MUNKIN_TRANSLATE_ERROR_ANSWER,
            base::UTF8ToUTF16(GetProgramName(choice_.program)));
        batches_ = kMaxBatchesPerSession;
      }
    }
    if (translator_) {
      translator_->last_error_ = std::move(message);
    }
    // It may destroy this.
    std::move(callback).Run(result, GetSourceLanguage(request), error);
  }

  const base::WeakPtr<AiTranslator> translator_;
  AgentChoice choice_;
  std::unique_ptr<AgentSession> agent_;
  int batches_ = 0;
};

AiTranslator::AiTranslator(PrefService* prefs, AiService* ai)
    : prefs_(*prefs), ai_(*ai) {}

AiTranslator::~AiTranslator() = default;

AgentChoice AiTranslator::GetChoice() const {
  const base::DictValue& pref = prefs_->GetDict(kTranslateChoicePref);
  const std::string* const id = pref.FindString("program");
  const std::optional<AgentProgram> program =
      GetProgramFromId(id ? *id : std::string());
  if (!program || ai_->GetPath(*program).empty()) {
    return GetFastChoice(ai_->GetDefaultChoice().program);
  }
  const std::string* const model = pref.FindString("model");
  const std::string* const effort = pref.FindString("effort");
  return {.program = *program,
          .model = model ? *model : std::string(),
          .effort = effort ? *effort : std::string()};
}

void AiTranslator::SetChoice(const AgentChoice& choice) {
  prefs_->SetDict(kTranslateChoicePref,
                  base::DictValue()
                      .Set("program", GetProgramId(choice.program))
                      .Set("model", choice.model)
                      .Set("effort", choice.effort));
}

std::string AiTranslator::GetId() const {
  return "munkin-ai";
}

std::u16string AiTranslator::GetName() const {
  return base::UTF8ToUTF16(GetProgramName(GetChoice().program));
}

bool AiTranslator::IsAvailable() const {
  return ai_->IsAvailable();
}

bool AiTranslator::SendsTextOffDevice() const {
  return true;
}

translate::TranslationBatchLimits AiTranslator::GetBatchLimits() const {
  // The first one is small, for something to show up soon.
  return {.max_segments = 50,
          .max_characters = 5000,
          .first_max_segments = 12,
          .only_near_viewport = true};
}

std::unique_ptr<translate::TranslationSession> AiTranslator::StartSession(
    const GURL& url) {
  last_error_.clear();
  return std::make_unique<Session>(weak_factory_.GetWeakPtr());
}

// static
AiTranslator* AiTranslatorFactory::GetForProfile(Profile* profile) {
  return static_cast<AiTranslator*>(
      GetInstance()->GetServiceForBrowserContext(profile, /*create=*/true));
}

// static
AiTranslatorFactory* AiTranslatorFactory::GetInstance() {
  static base::NoDestructor<AiTranslatorFactory> instance;
  return instance.get();
}

AiTranslatorFactory::AiTranslatorFactory()
    : ProfileKeyedServiceFactory("MunkinAiTranslator") {
  DependsOn(AiServiceFactory::GetInstance());
}

AiTranslatorFactory::~AiTranslatorFactory() = default;

std::unique_ptr<KeyedService>
AiTranslatorFactory::BuildServiceInstanceForBrowserContext(
    content::BrowserContext* context) const {
  Profile* const profile = Profile::FromBrowserContext(context);
  AiService* const ai = AiServiceFactory::GetForProfile(profile);
  return ai ? std::make_unique<AiTranslator>(profile->GetPrefs(), ai) : nullptr;
}

void AiTranslatorFactory::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterDictionaryPref(kTranslateChoicePref);
}

std::u16string DescribeEffort(const std::string& effort) {
  static constexpr std::pair<std::string_view, int> kNames[] = {
      {"none", IDS_MUNKIN_AI_EFFORT_NONE},
      {"minimal", IDS_MUNKIN_AI_EFFORT_MINIMAL},
      {"low", IDS_MUNKIN_AI_EFFORT_LOW},
      {"medium", IDS_MUNKIN_AI_EFFORT_MEDIUM},
      {"high", IDS_MUNKIN_AI_EFFORT_HIGH},
      {"xhigh", IDS_MUNKIN_AI_EFFORT_XHIGH},
      {"max", IDS_MUNKIN_AI_EFFORT_MAX}};
  for (const auto& [id, name] : kNames) {
    if (id == effort) {
      return l10n_util::GetStringUTF16(name);
    }
  }
  return base::UTF8ToUTF16(effort);
}

std::u16string GetDestination(AgentProgram program) {
  // They are brands, so they aren't translated.
  switch (program) {
    case AgentProgram::kClaude:
      return l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_SENDS_TO,
                                        u"Anthropic");
    case AgentProgram::kCodex:
      return l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_SENDS_TO,
                                        u"OpenAI");
    case AgentProgram::kAntigravity:
      return l10n_util::GetStringFUTF16(IDS_MUNKIN_TRANSLATE_SENDS_TO,
                                        u"Google");
    case AgentProgram::kOpenCode:
      return l10n_util::GetStringUTF16(IDS_MUNKIN_TRANSLATE_SENDS_TO_OPENCODE);
  }
}

std::u16string DescribeError(AgentProgram program,
                             int error,
                             const std::string& detail) {
  const std::u16string message = l10n_util::GetStringFUTF16(
      error, base::UTF8ToUTF16(GetProgramName(program)));
  return detail.empty()
             ? message
             : base::StrCat({message, u"\n", base::UTF8ToUTF16(detail)});
}

}  // namespace munkin
