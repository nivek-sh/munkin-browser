// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_session.h"

#include <utility>

#include "base/check.h"
#include "base/functional/bind.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/grit/generated_resources.h"

namespace munkin {

AgentSession::AgentSession(AiService* service,
                           const AgentChoice& choice,
                           const std::string& instructions)
    : service_(*service), choice_(service->GetAvailable(choice)) {
  AgentLaunch launch =
      GetConversationLaunch(choice_, service->GetPath(choice_.program),
                            service->GetProgramsDirectory(), instructions);
  protocol_ = AgentProtocol::Create(choice_, launch.directory, instructions);
  process_ = std::make_unique<AgentProcess>(
      std::move(launch),
      base::BindRepeating(&AgentSession::OnLine, base::Unretained(this)),
      base::BindOnce(&AgentSession::Fail, base::Unretained(this),
                     IDS_MUNKIN_AI_ERROR_CLOSED, std::string()));
  protocol_->Start(/*only_models=*/false);
  process_->Write(protocol_->TakeLines());
}

AgentSession::~AgentSession() {
  AgentProcess::CloseSoon(std::move(process_));
  if (has_told_id_) {
    service_->CleanUp(choice_.program, protocol_->conversation());
  }
}

void AgentSession::Ask(const std::string& prompt,
                       base::TimeDelta max_time,
                       AnswerCallback callback) {
  CHECK(!is_answering());
  CHECK(!has_failed_);
  callback_ = std::move(callback);
  text_.clear();
  protocol_->Ask(prompt);
  process_->Write(protocol_->TakeLines());
  timer_.Start(FROM_HERE, max_time,
               base::BindOnce(&AgentSession::Fail, base::Unretained(this),
                              IDS_MUNKIN_AI_ERROR_CLOSED, std::string()));
}

void AgentSession::OnLine(const std::string& line) {
  if (has_failed_) {
    return;
  }
  protocol_->Read(line);
  if (!has_told_id_ && !protocol_->conversation().empty()) {
    has_told_id_ = true;
    service_->SetNeedsCleanUp(choice_.program, protocol_->conversation());
  }
  process_->Write(protocol_->TakeLines());
  for (const AgentEvent& event : protocol_->TakeEvents()) {
    switch (event.type) {
      case AgentEvent::Type::kText:
        text_ += event.text;
        break;
      case AgentEvent::Type::kDone:
        if (text_.empty()) {
          Fail(IDS_MUNKIN_AI_ERROR_EMPTY);
        } else {
          Finish({.text = std::move(text_)});
        }
        return;
      case AgentEvent::Type::kError:
        Fail(IDS_MUNKIN_AI_ERROR_FAILED, event.text);
        return;
      case AgentEvent::Type::kTool:
        // It doesn't have any.
        break;
      case AgentEvent::Type::kNotIsolated:
        Fail(IDS_MUNKIN_AI_ERROR_NOT_ISOLATED);
        return;
    }
  }
}

void AgentSession::Finish(Answer answer) {
  timer_.Stop();
  // It may destroy this.
  if (callback_) {
    std::move(callback_).Run(std::move(answer));
  }
}

void AgentSession::Fail(int error, const std::string& detail) {
  has_failed_ = true;
  Finish({.error = error, .error_detail = detail});
}

}  // namespace munkin
