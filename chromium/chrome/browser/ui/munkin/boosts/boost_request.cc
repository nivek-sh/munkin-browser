// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_request.h"

#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/time/time.h"
#include "chrome/browser/ui/munkin/ai/agent_process.h"
#include "chrome/browser/ui/munkin/ai/agent_protocol.h"
#include "chrome/browser/ui/munkin/ai/ai_service.h"
#include "chrome/browser/ui/munkin/boosts/boost_prompt.h"
#include "chrome/grit/generated_resources.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kMaxTime = base::Minutes(3);

}  // namespace

BoostRequest::BoostRequest(AiService* service,
                           const std::string& prompt,
                           DoneCallback on_done)
    : service_(*service),
      choice_(service->GetAvailable(service->GetDefaultChoice())),
      on_done_(std::move(on_done)) {
  const std::string instructions = GetBoostInstructions();
  AgentLaunch launch =
      GetConversationLaunch(choice_, service->GetPath(choice_.program),
                            service->GetProgramsDirectory(), instructions);
  protocol_ = AgentProtocol::Create(choice_, launch.directory, instructions);
  process_ = std::make_unique<AgentProcess>(
      std::move(launch),
      base::BindRepeating(&BoostRequest::OnLine, base::Unretained(this)),
      base::BindOnce(&BoostRequest::Fail, base::Unretained(this),
                     IDS_MUNKIN_AI_ERROR_CLOSED, std::string()));
  protocol_->Start(/*only_models=*/false);
  protocol_->Ask(prompt);
  process_->Write(protocol_->TakeLines());
  timer_.Start(FROM_HERE, kMaxTime,
               base::BindOnce(&BoostRequest::Fail, base::Unretained(this),
                              IDS_MUNKIN_AI_ERROR_CLOSED, std::string()));
}

BoostRequest::~BoostRequest() {
  AgentProcess::CloseSoon(std::move(process_));
  if (has_told_id_) {
    service_->CleanUp(choice_.program, protocol_->conversation());
  }
}

void BoostRequest::OnLine(const std::string& line) {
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
      case AgentEvent::Type::kNotIsolated:
        Fail(IDS_MUNKIN_AI_ERROR_NOT_ISOLATED);
        return;
    }
  }
}

void BoostRequest::Finish(Answer answer) {
  // It may destroy this.
  if (on_done_) {
    std::move(on_done_).Run(std::move(answer));
  }
}

void BoostRequest::Fail(int error, const std::string& detail) {
  Finish({.error = error, .error_detail = detail});
}

}  // namespace munkin
