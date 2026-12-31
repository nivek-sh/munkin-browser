// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/tool_answer.h"

#include <utility>

#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/munkin/agents/agents_service.h"
#include "chrome/browser/munkin/agents/page_driver.h"
#include "ui/gfx/geometry/rect.h"
#include "url/gurl.h"

namespace munkin {

ToolAnswer::ToolAnswer(base::WeakPtr<AgentsService> service,
                       AgentLogEntry entry,
                       mojom::AgentHost::CallToolCallback callback)
    : service_(std::move(service)), callback_(std::move(callback)) {
  step_.entry = std::move(entry);
}

ToolAnswer::ToolAnswer(ToolAnswer&&) = default;

ToolAnswer::~ToolAnswer() {
  if (callback_) {
    Fail("page_gone", "The page has closed.");
  }
}

void ToolAnswer::ShowIn(base::WeakPtr<AgentSteps> steps) {
  steps_ = std::move(steps);
  Show();
}

void ToolAnswer::SetPlace(const std::string& space, const GURL& url) {
  step_.entry.space = space;
  step_.entry.site = url.host();
  Show();
}

void ToolAnswer::SetPage(const std::string& page) {
  step_.page = page;
  Show();
}

void ToolAnswer::SetElement(const std::string& name,
                            int ref,
                            const gfx::Rect& bounds) {
  step_.entry.element = name;
  step_.ref = ref;
  step_.bounds = bounds;
  Show();
}

void ToolAnswer::SetDetail(const std::string& detail) {
  step_.entry.detail = detail;
  Show();
}

void ToolAnswer::SetCharacters(int characters) {
  step_.entry.characters = characters;
  Show();
}

void ToolAnswer::Succeed(const base::DictValue& about,
                         std::optional<std::string> text,
                         std::optional<std::vector<uint8_t>> picture) {
  std::vector<std::string> texts;
  texts.push_back(base::WriteJson(about).value_or(std::string()));
  if (text) {
    SetCharacters(static_cast<int>(base::UTF8ToUTF16(*text).size()));
    texts.push_back(*std::move(text));
  }
  Finish(mojom::ToolResult::New(/*is_error=*/false, std::move(texts),
                                std::move(picture)));
}

void ToolAnswer::Fail(std::string_view code, std::string_view message) {
  step_.entry.error = std::string(code);
  Finish(mojom::ToolResult::New(
      /*is_error=*/true,
      std::vector<std::string>{base::StrCat({code, ": ", message})},
      std::nullopt));
}

void ToolAnswer::Fail(const PageError& error) {
  Fail(error.code, error.message);
}

void ToolAnswer::Finish(mojom::ToolResultPtr result) {
  step_.is_done = true;
  Show();
  if (service_) {
    service_->log().Add(std::move(step_.entry));
  }
  std::move(callback_).Run(std::move(result));
}

void ToolAnswer::Show() {
  if (steps_) {
    step_.id = steps_->Put(step_);
  }
}

}  // namespace munkin
