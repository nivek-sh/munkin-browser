// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/tool_answer.h"

#include <utility>

#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_driver.h"
#include "url/gurl.h"

namespace munkin {

ToolAnswer::ToolAnswer(base::WeakPtr<AgentsService> service,
                       AgentLogEntry entry,
                       mojom::AgentHost::CallToolCallback callback)
    : service_(std::move(service)),
      entry_(std::move(entry)),
      callback_(std::move(callback)) {}

ToolAnswer::ToolAnswer(ToolAnswer&&) = default;

ToolAnswer::~ToolAnswer() {
  if (callback_) {
    Fail("page_gone", "The page has closed.");
  }
}

void ToolAnswer::SetPlace(const std::string& space, const GURL& url) {
  entry_.space = space;
  entry_.site = url.host();
}

void ToolAnswer::Succeed(const base::DictValue& about,
                         std::optional<std::string> text,
                         std::optional<std::vector<uint8_t>> picture) {
  std::vector<std::string> texts;
  texts.push_back(base::WriteJson(about).value_or(std::string()));
  if (text) {
    texts.push_back(*std::move(text));
  }
  Finish(mojom::ToolResult::New(/*is_error=*/false, std::move(texts),
                                std::move(picture)));
}

void ToolAnswer::Fail(std::string_view code, std::string_view message) {
  entry_.error = std::string(code);
  Finish(mojom::ToolResult::New(
      /*is_error=*/true,
      std::vector<std::string>{base::StrCat({code, ": ", message})},
      std::nullopt));
}

void ToolAnswer::Fail(const PageError& error) {
  Fail(error.code, error.message);
}

void ToolAnswer::Finish(mojom::ToolResultPtr result) {
  if (service_) {
    service_->log().Add(std::move(entry_));
  }
  std::move(callback_).Run(std::move(result));
}

}  // namespace munkin
