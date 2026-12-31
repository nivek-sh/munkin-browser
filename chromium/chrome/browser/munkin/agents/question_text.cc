// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/question_text.h"

#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "base/byte_size.h"
#include "base/files/file_path.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_sites.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "chrome/grit/generated_resources.h"
#include "components/url_formatter/elide_url.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/text/bytes_formatting.h"
#include "ui/gfx/text_elider.h"
#include "url/gurl.h"

namespace munkin {

namespace {

// Pages choose the names of their buttons, and agents what they say.
constexpr size_t kMaxNameSize = 80;
constexpr size_t kMaxTextSize = 300;

std::u16string Shorten(std::string_view text, size_t size) {
  return gfx::TruncateString(base::UTF8ToUTF16(text), size, gfx::WORD_BREAK);
}

// Without the scheme, and in letters that can't be taken for others.
std::u16string GetSite(const GURL& url) {
  return url_formatter::FormatUrlForSecurityDisplay(
      url, url_formatter::SchemeDisplay::OMIT_HTTP_AND_HTTPS);
}

std::u16string GetSpaceName(Profile* profile, const std::string& id) {
  const SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(profile);
  const std::optional<size_t> index =
      spaces ? spaces->GetIndex(id) : std::nullopt;
  return index ? spaces->GetDisplayName(*index) : std::u16string();
}

void AddFile(const AgentQuestion& question, QuestionText& text) {
  using Kind = AgentQuestion::Kind;
  const std::optional<std::u16string> size =
      question.size ? std::make_optional(ui::FormatBytes(base::ByteSize(
                          static_cast<uint64_t>(*question.size))))
                    : std::nullopt;
  if (question.kind == Kind::kDownload) {
    text.file = Shorten(question.text, kMaxNameSize);
    text.file_details =
        size ? l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_FILE_TO, *size)
             : l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_FILE_TO_UNKNOWN);
  } else if (question.kind == Kind::kUpload && !question.file.empty()) {
    const std::u16string folder = question.file.DirName().LossyDisplayName();
    text.file = question.file.BaseName().LossyDisplayName();
    text.file_details =
        size
            ? l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_FILE_IN_SIZE,
                                         *size, folder)
            : l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_FILE_IN, folder);
  }
}

void AddWarnings(const AgentQuestion& question, QuestionText& text) {
  if (IsLocalPlace(question.url)) {
    text.warnings.push_back(
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_LOCAL));
  }
  if (question.sends_form) {
    text.warnings.push_back(
        l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_FORM_TOO));
  }
  // What it knows can go in any part of it.
  if (question.url.has_query() || question.url.has_ref() ||
      question.url.path().size() > kMaxNameSize) {
    text.warnings.push_back(
        l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_ADDRESS,
                                   Shorten(question.url.spec(), kMaxTextSize)));
  }
}

}  // namespace

QuestionText::QuestionText() = default;
QuestionText::QuestionText(QuestionText&&) = default;
QuestionText::~QuestionText() = default;

QuestionText DescribeQuestion(Profile* profile, const AgentQuestion& question) {
  using Kind = AgentQuestion::Kind;
  QuestionText text;
  const auto set = [&](int sentence, std::vector<std::u16string> parts) {
    text.sentence = sentence;
    text.parts = std::move(parts);
  };
  const std::u16string site = GetSite(question.url);
  const std::u16string name = Shorten(question.text, kMaxNameSize);
  switch (question.kind) {
    case Kind::kVisit:
      set(IDS_MUNKIN_AGENTS_ASK_VISIT,
          {site, GetSpaceName(profile, question.space)});
      AddWarnings(question, text);
      break;
    case Kind::kFrame:
      set(IDS_MUNKIN_AGENTS_ASK_FRAME, {site});
      AddWarnings(question, text);
      break;
    case Kind::kRead:
      set(IDS_MUNKIN_AGENTS_ASK_READ, {name, site});
      break;
    case Kind::kUse:
      if (name.empty()) {
        set(IDS_MUNKIN_AGENTS_ASK_NAMELESS, {site});
      } else {
        set(question.is_click ? IDS_MUNKIN_AGENTS_ASK_CLICK
                              : IDS_MUNKIN_AGENTS_ASK_USE,
            {name, site});
      }
      break;
    case Kind::kSend:
      set(IDS_MUNKIN_AGENTS_ASK_SEND, {site});
      break;
    case Kind::kDialog:
      set(IDS_MUNKIN_AGENTS_ASK_DIALOG, {site});
      text.quote = l10n_util::GetStringFUTF16(
          IDS_MUNKIN_AGENTS_ASK_QUOTE, Shorten(question.text, kMaxTextSize));
      break;
    case Kind::kDownload:
      set(IDS_MUNKIN_AGENTS_ASK_DOWNLOAD, {site});
      break;
    case Kind::kUpload:
      set(question.file.empty() ? IDS_MUNKIN_AGENTS_ASK_UPLOAD_ANY
                                : IDS_MUNKIN_AGENTS_ASK_UPLOAD,
          {site});
      break;
    case Kind::kHelp:
      if (site.empty()) {
        set(IDS_MUNKIN_AGENTS_ASK_HELP, {});
      } else {
        set(IDS_MUNKIN_AGENTS_ASK_HELP_IN, {site});
      }
      break;
    case Kind::kPaused:
      set(IDS_MUNKIN_AGENTS_ASK_PAUSED, {});
      break;
  }
  AddFile(question, text);
  if (!question.reason.empty()) {
    text.reason = l10n_util::GetStringFUTF16(
        IDS_MUNKIN_AGENTS_ASK_REASON, Shorten(question.reason, kMaxTextSize));
  }
  return text;
}

QuestionButtons::QuestionButtons() = default;
QuestionButtons::QuestionButtons(QuestionButtons&&) = default;
QuestionButtons::~QuestionButtons() = default;

QuestionButtons GetQuestionButtons(const AgentQuestion& question,
                                   const std::string& agent_profile,
                                   bool has_page,
                                   bool is_own) {
  using Action = QuestionButton::Action;
  using Kind = AgentQuestion::Kind;
  QuestionButtons result;
  const auto add = [&](Action action, int text, bool is_main = false) {
    result.buttons.push_back({.action = action,
                              .text = l10n_util::GetStringUTF16(text),
                              .is_main = is_main});
  };
  const auto add_reply = [&](AgentReply reply, int text, bool is_main = false) {
    add(Action::kReply, text, is_main);
    result.buttons.back().reply = reply;
  };
  const auto add_lasting = [&](AgentReply reply, std::u16string text) {
    result.lasting.push_back({.reply = reply, .text = std::move(text)});
  };

  switch (question.kind) {
    case Kind::kVisit:
    case Kind::kFrame:
    case Kind::kRead:
      add_reply(AgentReply::kWhileConnected,
                is_own ? IDS_MUNKIN_AGENTS_TASK_THIS_CONVERSATION
                       : IDS_MUNKIN_AGENTS_ASK_WHILE_CONNECTED,
                /*is_main=*/true);
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_ONCE);
      break;
    case Kind::kUse:
    case Kind::kSend:
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_ALLOW);
      break;
    case Kind::kDialog:
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_ACCEPT);
      break;
    case Kind::kDownload:
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_DO_DOWNLOAD,
                /*is_main=*/true);
      break;
    case Kind::kUpload:
      if (!question.file.empty()) {
        add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_DO_UPLOAD,
                  /*is_main=*/true);
      }
      add(Action::kChooseFile, question.file.empty()
                                   ? IDS_MUNKIN_AGENTS_ASK_CHOOSE
                                   : IDS_MUNKIN_AGENTS_ASK_CHOOSE_OTHER);
      break;
    case Kind::kHelp:
      if (has_page) {
        add(Action::kTakeControl, IDS_MUNKIN_AGENTS_WATCH_TAKE,
            /*is_main=*/true);
      } else if (question.url.SchemeIsHTTPOrHTTPS()) {
        add(Action::kOpenPage, IDS_MUNKIN_AGENTS_ASK_OPEN);
      }
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_DONE);
      break;
    case Kind::kPaused:
      add_reply(AgentReply::kOnce, IDS_MUNKIN_AGENTS_ASK_GO_ON);
      add(Action::kClose, IDS_MUNKIN_AGENTS_ASK_LEAVE);
      return result;
  }
  add_reply(AgentReply::kNo, IDS_MUNKIN_AGENTS_ASK_NO);

  if (CanLastWhileConnected(question)) {
    add_lasting(AgentReply::kAlways,
                l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_ALWAYS,
                                           base::UTF8ToUTF16(agent_profile)));
    add_lasting(AgentReply::kNever,
                l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_NEVER));
  } else if (question.kind == Kind::kUpload && !question.file.empty()) {
    if (CanListPath(question.file)) {
      add_lasting(AgentReply::kAlways,
                  l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_ALWAYS_FILE));
    }
    const base::FilePath folder = question.file.DirName();
    if (CanListPath(folder)) {
      add_lasting(
          AgentReply::kAlwaysFolder,
          l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_ALWAYS_FOLDER,
                                     folder.BaseName().LossyDisplayName()));
    }
  }
  return result;
}

std::u16string GetQuestionHeader(const std::string& program,
                                 const std::string& profile) {
  return l10n_util::GetStringFUTF16(IDS_MUNKIN_AGENTS_ASK_HEADER,
                                    base::UTF8ToUTF16(program),
                                    base::UTF8ToUTF16(profile));
}

mojom::ProgramQuestionPtr GetQuestionForProgram(
    Profile* profile,
    const AgentQuestion& question,
    const std::string& program,
    const std::string& agent_profile) {
  const QuestionText text = DescribeQuestion(profile, question);
  std::vector<std::string> lines;
  // Without line breaks, so that what a page says can't look like a line of
  // Munkin.
  const auto add = [&](const std::u16string& line) {
    if (std::string clean = CleanPageText(base::UTF16ToUTF8(line));
        !clean.empty()) {
      lines.push_back(std::move(clean));
    }
  };
  add(GetQuestionHeader(program, agent_profile));
  add(l10n_util::GetStringFUTF16(text.sentence, text.parts,
                                 /*offsets=*/nullptr));
  add(text.quote);
  for (const std::u16string& warning : text.warnings) {
    add(warning);
  }
  add(text.file);
  add(text.file_details);
  add(text.reason);
  if (question.kind == AgentQuestion::Kind::kHelp) {
    add(l10n_util::GetStringUTF16(IDS_MUNKIN_AGENTS_ASK_HELP_THERE));
  }
  return mojom::ProgramQuestion::New(
      base::JoinString(lines, "\n"),
      l10n_util::GetStringUTF8(IDS_MUNKIN_AGENTS_ASK_ANSWERS),
      l10n_util::GetStringUTF8(IDS_MUNKIN_AGENTS_ASK_ONCE),
      CanLastWhileConnected(question)
          ? std::make_optional(
                l10n_util::GetStringUTF8(IDS_MUNKIN_AGENTS_ASK_WHILE_CONNECTED))
          : std::nullopt);
}

}  // namespace munkin
