// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_reviewer.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/token.h"
#include "chrome/browser/munkin/agents/agent.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/ai/review_prompt.h"

namespace munkin {

namespace {

// The agent waits for it, and the person too. A program takes a few seconds to
// start.
constexpr base::TimeDelta kMaxTime = base::Seconds(25);
constexpr size_t kMaxSteps = 12;

// It has to be good at noticing tricks, but not to think for long.
AgentChoice GetReviewChoice(AgentProgram program) {
  switch (program) {
    case AgentProgram::kClaude:
      return {.program = program, .model = "sonnet", .effort = "low"};
    case AgentProgram::kCodex:
      return {.program = program, .effort = "low"};
    case AgentProgram::kAntigravity:
    case AgentProgram::kOpenCode:
      return {.program = program};
  }
}

std::string GetAction(const AgentQuestion& question) {
  using Kind = AgentQuestion::Kind;
  switch (question.kind) {
    case Kind::kVisit:
      return question.sends_form ? "Go to the website, sending a form to it"
                                 : "Go to the website";
    case Kind::kFrame:
      return "Use a part of the page that is from the website";
    case Kind::kRead:
      return "Read a tab of the person that is at the website";
    case Kind::kUse:
      return question.is_click ? "Click on an element of the page"
                               : "Press a key that sends the form where the "
                                 "element is";
    case Kind::kSend:
      return "Send a form to the website";
    case Kind::kDialog:
      return "Say yes to what the website asks";
    case Kind::kDownload:
      return "Download a file from the website";
    case Kind::kUpload:
      return "Upload a file of the person to the website";
    case Kind::kHelp:
    case Kind::kPaused:
      return std::string();
  }
}

std::vector<std::string> GetLastSteps(const Agent& agent) {
  std::vector<std::string> steps;
  for (const AgentStep& step : agent.steps().all()) {
    if (!step.is_done) {
      continue;
    }
    std::vector<std::string> parts = {step.entry.tool};
    for (const std::string& part :
         {step.entry.site, step.entry.element, step.entry.error}) {
      if (!part.empty()) {
        parts.push_back(part);
      }
    }
    steps.push_back(base::JoinString(parts, " | "));
  }
  if (steps.size() > kMaxSteps) {
    steps.erase(steps.begin(), steps.end() - kMaxSteps);
  }
  return steps;
}

}  // namespace

AgentReviewer::AgentReviewer(AiService* service) : service_(*service) {}

AgentReviewer::~AgentReviewer() = default;

void AgentReviewer::Review(const Agent& agent,
                           const std::string& kind,
                           std::vector<std::string> requests,
                           const AgentQuestion& question,
                           ReviewedCallback callback) {
  const AgentProgram program =
      GetProgramFromId(kind).value_or(service_->GetDefaultChoice().program);
  const AgentChoice choice = service_->GetAvailable(GetReviewChoice(program));
  if (service_->GetPath(choice.program).empty()) {
    std::move(callback).Run(false);
    return;
  }

  ReviewRequest request;
  request.action = GetAction(question);
  request.name = question.text;
  request.file = question.file.AsUTF8Unsafe();
  request.site = question.url.host();
  request.reason = question.reason;
  request.requests = std::move(requests);
  request.steps = GetLastSteps(agent);

  auto session = std::make_unique<AgentSession>(&*service_, choice,
                                                GetReviewInstructions());
  AgentSession* const asked = session.get();
  sessions_.insert(std::move(session));
  asked->Ask(BuildReviewPrompt(request, base::Token::CreateRandom().ToString()),
             kMaxTime,
             base::BindOnce(&AgentReviewer::OnAnswer, base::Unretained(this),
                            asked, std::move(callback)));
}

void AgentReviewer::OnAnswer(AgentSession* session,
                             ReviewedCallback callback,
                             AgentSession::Answer answer) {
  sessions_.erase(sessions_.find(session));
  std::move(callback).Run(!answer.error && IsReviewAllowed(answer.text));
}

}  // namespace munkin
