// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/step_text.h"

#include <algorithm>
#include <set>

#include "base/containers/fixed_flat_map.h"
#include "base/i18n/number_formatting.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_page.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/grit/generated_resources.h"
#include "components/url_formatter/elide_url.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/text_elider.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// Pages choose the names of their elements.
constexpr size_t kMaxNameSize = 60;

// The ones that say what they are on, or where they go.
constexpr auto kSentencesWithPart =
    base::MakeFixedFlatMap<std::string_view, int>({
        {"click", IDS_MUNKIN_AGENTS_WATCH_STEP_CLICK},
        {"hover", IDS_MUNKIN_AGENTS_WATCH_STEP_HOVER},
        {"page_navigate", IDS_MUNKIN_AGENTS_WATCH_STEP_NAVIGATE},
        {"page_open", IDS_MUNKIN_AGENTS_WATCH_STEP_OPEN},
        {"press_key", IDS_MUNKIN_AGENTS_WATCH_STEP_KEY},
        {"select_option", IDS_MUNKIN_AGENTS_WATCH_STEP_SELECT},
        {"type", IDS_MUNKIN_AGENTS_WATCH_STEP_TYPE},
        {"upload_file", IDS_MUNKIN_AGENTS_WATCH_STEP_UPLOAD},
    });

// What it asks for. They say what they are on too.
constexpr auto kQuestions = base::MakeFixedFlatMap<std::string_view, int>({
    {"download", IDS_MUNKIN_AGENTS_WATCH_ASKED_DOWNLOAD},
    {"read", IDS_MUNKIN_AGENTS_WATCH_ASKED_READ},
    {"upload", IDS_MUNKIN_AGENTS_WATCH_ASKED_UPLOAD},
    {"use", IDS_MUNKIN_AGENTS_WATCH_ASKED_USE},
    {"visit", IDS_MUNKIN_AGENTS_WATCH_ASKED_VISIT},
});

constexpr auto kReplies = base::MakeFixedFlatMap<std::string_view, int>({
    {"always", IDS_MUNKIN_AGENTS_WATCH_REPLY_ALWAYS},
    {kFullAccessReply, IDS_MUNKIN_AGENTS_WATCH_REPLY_FULL},
    {kModeReply, IDS_MUNKIN_AGENTS_WATCH_REPLY_MODE},
    {kReviewReply, IDS_MUNKIN_AGENTS_WATCH_REPLY_REVIEW},
    {"connected", IDS_MUNKIN_AGENTS_WATCH_REPLY_CONNECTED},
    {"conversation", IDS_MUNKIN_AGENTS_WATCH_REPLY_CONVERSATION},
    {"never", IDS_MUNKIN_AGENTS_WATCH_REPLY_NEVER},
    {"no", IDS_MUNKIN_AGENTS_WATCH_REPLY_NO},
    {"once", IDS_MUNKIN_AGENTS_WATCH_REPLY_ONCE},
});

constexpr auto kSentences = base::MakeFixedFlatMap<std::string_view, int>({
    {"ask_dialog", IDS_MUNKIN_AGENTS_WATCH_ASKED_DIALOG},
    {"ask_send", IDS_MUNKIN_AGENTS_WATCH_ASKED_SEND},
    {"files_list", IDS_MUNKIN_AGENTS_WATCH_STEP_FILES},
    {"page_close", IDS_MUNKIN_AGENTS_WATCH_STEP_CLOSE},
    {"page_screenshot", IDS_MUNKIN_AGENTS_WATCH_STEP_PICTURE},
    {"page_snapshot", IDS_MUNKIN_AGENTS_WATCH_STEP_READ},
    {"page_text", IDS_MUNKIN_AGENTS_WATCH_STEP_READ},
    {"scroll", IDS_MUNKIN_AGENTS_WATCH_STEP_SCROLL},
    {"spaces_list", IDS_MUNKIN_AGENTS_WATCH_STEP_SPACES},
    {kGivenTab, IDS_MUNKIN_AGENTS_WATCH_STEP_GIVEN},
    {"tabs_list", IDS_MUNKIN_AGENTS_WATCH_STEP_TABS},
    {"user_help", IDS_MUNKIN_AGENTS_WATCH_STEP_HELP},
    {"wait_for", IDS_MUNKIN_AGENTS_WATCH_STEP_WAIT},
});

constexpr auto kErrors = base::MakeFixedFlatMap<std::string_view, int>({
    {"action_not_allowed", IDS_MUNKIN_AGENTS_WATCH_ERROR_REFUSED},
    {"file_not_allowed", IDS_MUNKIN_AGENTS_WATCH_ERROR_FILE},
    {"not_actionable", IDS_MUNKIN_AGENTS_WATCH_ERROR_ELEMENT},
    {"not_loaded", IDS_MUNKIN_AGENTS_WATCH_ERROR_NOT_LOADED},
    {"page_gone", IDS_MUNKIN_AGENTS_WATCH_ERROR_GONE},
    {"password_field", IDS_MUNKIN_AGENTS_WATCH_ERROR_PASSWORD},
    {"pending_approval", IDS_MUNKIN_AGENTS_WATCH_ERROR_PENDING},
    {"site_not_allowed", IDS_MUNKIN_AGENTS_WATCH_ERROR_SITE},
    {"stale_ref", IDS_MUNKIN_AGENTS_WATCH_ERROR_CHANGED},
    {"stopped", IDS_MUNKIN_AGENTS_WATCH_ERROR_STOPPED},
    {"timeout", IDS_MUNKIN_AGENTS_WATCH_ERROR_TIMEOUT},
    {"too_many_pages", IDS_MUNKIN_AGENTS_WATCH_ERROR_PAGES},
    {"user_in_control", IDS_MUNKIN_AGENTS_WATCH_ERROR_CONTROL},
});

constexpr std::u16string_view kSeparator = u" \u00b7 ";
constexpr size_t kManyNames = 5;

// The error of what had to wait for the answer of the person. After it, the
// program tries again.
constexpr std::string_view kPending = "pending_approval";

bool IsQuestion(const AgentLogEntry& entry) {
  return entry.tool.starts_with(kAsked);
}

std::u16string Shorten(std::string_view text) {
  return gfx::TruncateString(base::UTF8ToUTF16(CleanPageText(text)),
                             kMaxNameSize, gfx::WORD_BREAK);
}

// The name of an element in quotes, or that it has none.
std::u16string DescribeElement(std::string_view text) {
  const std::u16string name = Shorten(text);
  return name.empty()
             ? l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_STEP_NAMELESS)
             : l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_STEP_ELEMENT,
                                          name);
}

std::u16string DescribeAsked(std::string_view about,
                             const AgentLogEntry& step) {
  const auto sentence = kQuestions.find(about);
  if (sentence == kQuestions.end()) {
    return base::UTF8ToUTF16(about);
  }
  std::u16string part;
  if (about == "use") {
    part = DescribeElement(step.element);
  } else if (about == "download" || about == "upload") {
    part = Shorten(step.element);
    if (part.empty()) {
      part = l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_STEP_A_FILE);
    }
  } else {
    part = base::UTF8ToUTF16(step.site);
  }
  return l10n_util::GetStringFUTF16(sentence->second, part);
}

}  // namespace

std::u16string DescribeStep(const AgentLogEntry& step) {
  const std::string& tool = step.tool;
  if (tool == "page_close" && step.detail == kBackInTab) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_STEP_BACK);
  }
  if (const auto sentence = kSentences.find(tool);
      sentence != kSentences.end()) {
    return l10n_util::GetStringUTF16(sentence->second);
  }
  if (tool.starts_with(kAsked)) {
    return DescribeAsked(std::string_view(tool).substr(kAsked.size()), step);
  }
  const auto sentence = kSentencesWithPart.find(tool);
  if (sentence == kSentencesWithPart.end()) {
    return base::UTF8ToUTF16(tool);
  }
  std::u16string part;
  if (tool == "page_open" || tool == "page_navigate") {
    part = base::UTF8ToUTF16(step.site);
  } else if (tool == "press_key" || tool == "upload_file") {
    part = Shorten(step.detail);
  } else {
    part = DescribeElement(step.element);
  }
  if (part.empty()) {
    part = l10n_util::GetStringUTF16(
        tool == "upload_file" ? IDS_MUNKIN_AGENTS_WATCH_STEP_A_FILE
        : tool == "press_key" ? IDS_MUNKIN_AGENTS_WATCH_STEP_NAMELESS
                              : IDS_MUNKIN_AGENTS_WATCH_STEP_A_PAGE);
  }
  return l10n_util::GetStringFUTF16(sentence->second, part);
}

std::u16string GetStepResult(const AgentLogEntry& step) {
  if (step.tool.starts_with(kAsked)) {
    const auto reply = kReplies.find(step.detail);
    return reply == kReplies.end() ? std::u16string()
                                   : l10n_util::GetStringUTF16(reply->second);
  }
  return step.characters && step.error.empty()
             ? l10n_util::GetStringFUTF16(step.tool == "type"
                                              ? IDS_MUNKIN_AGENTS_WATCH_TYPED
                                              : IDS_MUNKIN_AGENTS_WATCH_SENT,
                                          base::FormatNumber(*step.characters))
             : std::u16string();
}

std::u16string GetStepDetail(const AgentLogEntry& step) {
  const std::u16string site = base::UTF8ToUTF16(step.site);
  const std::u16string detail = GetStepResult(step);
  if (site.empty() || detail.empty()) {
    return site.empty() ? detail : site;
  }
  return l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_WATCH_DETAIL, site,
                                    detail);
}

std::u16string GetStepError(const AgentLogEntry& step) {
  if (step.error.empty()) {
    return std::u16string();
  }
  const auto error = kErrors.find(step.error);
  return l10n_util::GetStringUTF16(error == kErrors.end()
                                       ? IDS_MUNKIN_AGENTS_WATCH_ERROR_OTHER
                                       : error->second);
}

std::string_view GetStepKind(const AgentLogEntry& step) {
  if (IsQuestion(step) &&
      (step.detail == kModeReply || step.detail == kFullAccessReply ||
       step.detail == kReviewReply)) {
    return "allowed";
  }
  if (IsQuestion(step) || step.error == kPending) {
    return "question";
  }
  if (!step.error.empty()) {
    return "failure";
  }
  return step.tool == "upload_file" ? "file" : std::string_view();
}

base::DictValue DescribeStepForPage(const AgentLogEntry& step) {
  return base::DictValue()
      .Set("text", DescribeStep(step))
      .Set("result", GetStepResult(step))
      .Set("error", GetStepError(step))
      .Set("kind", GetStepKind(step));
}

std::vector<const AgentLogEntry*> GetStepsToShow(
    base::span<const AgentLogEntry> entries) {
  std::vector<const AgentLogEntry*> steps;
  std::set<std::string_view> asked;
  for (auto entry = entries.rbegin(); entry != entries.rend(); ++entry) {
    if (IsQuestion(*entry)) {
      asked.insert(entry->site);
    } else if (entry->error == kPending &&
               (entry->site.empty() ? !asked.empty()
                                    : asked.contains(entry->site))) {
      continue;
    }
    steps.push_back(&*entry);
  }
  std::ranges::reverse(steps);
  return steps;
}

std::u16string DescribeCount(int message, int count) {
  return count ? l10n_util::GetPluralStringFUTF16(message, count)
               : std::u16string();
}

std::u16string JoinDetails(std::vector<std::u16string> details) {
  std::erase(details, std::u16string());
  return base::JoinString(details, kSeparator);
}

std::u16string JoinNames(std::vector<std::u16string> names) {
  if (names.size() > kManyNames) {
    names.resize(kManyNames);
    names.back() += u"\u2026";
  }
  return base::JoinString(names, u", ");
}

std::u16string DescribeNoTab(NoTab reason, const std::u16string& name) {
  int message = 0;
  switch (reason) {
    case NoTab::kPage:
    case NoTab::kProfile:
      message = IDS_MUNKIN_AGENTS_GIVE_NO_PROFILE;
      break;
    case NoTab::kSpace:
      message = IDS_MUNKIN_AGENTS_GIVE_NO_SPACE;
      break;
    case NoTab::kSite:
      message = IDS_MUNKIN_AGENTS_GIVE_NO_SITE;
      break;
    case NoTab::kTooMany:
      message = IDS_MUNKIN_AGENTS_GIVE_NO_ROOM;
      break;
  }
  return l10n_util::GetStringFUTF16(message, name);
}

std::u16string GetAgentName(Agent& agent) {
  const AuthorizedProgram* const program =
      agent.service().settings().FindProgram(agent.program());
  return base::UTF8ToUTF16(program ? program->name : agent.client());
}

std::u16string DescribeNow(Agent& agent) {
  if (!agent.is_connected()) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_GONE);
  }
  if (agent.order() == Agent::Order::kStop) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_STOPPED);
  }
  AgentPage* const page = agent.GetCurrentPage();
  if (page && page->helper()) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_YOU);
  }
  if (agent.is_paused()) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_PAUSED);
  }
  if (agent.questions().pending()) {
    return l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_ASKS);
  }
  if (page && page->web_contents()->IsLoading()) {
    return l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_WATCH_NOW_LOADING,
        url_formatter::FormatUrlForSecurityDisplay(
            page->web_contents()->GetVisibleURL(),
            url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS));
  }
  return agent.HasStarted()
             ? DescribeStep(agent.steps().all().back().entry)
             : l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_WATCH_NOW_IDLE);
}

}  // namespace munkin
