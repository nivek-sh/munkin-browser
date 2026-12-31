// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_TOOL_ANSWER_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_TOOL_ANSWER_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/memory/weak_ptr.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_log.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/common/munkin/agents.mojom.h"

class GURL;

namespace gfx {
class Rect;
}  // namespace gfx

namespace munkin {

class AgentsService;
struct PageError;

// Answers with what a tool gives, and writes it down. If it's destroyed before,
// it answers that the page is gone, which is what stops the ones that are
// waiting.
class ToolAnswer {
 public:
  ToolAnswer(base::WeakPtr<AgentsService> service,
             AgentLogEntry entry,
             mojom::AgentHost::CallToolCallback callback);
  ToolAnswer(ToolAnswer&&);
  ToolAnswer& operator=(ToolAnswer&&) = delete;
  ~ToolAnswer();

  // From now on, the person sees it in `steps` too.
  void ShowIn(base::WeakPtr<AgentSteps> steps);

  // The space and the address that it's about, for what is written down and
  // what the person sees. The rest of them are the same.
  void SetPlace(const std::string& space, const GURL& url);
  // The id of the page or the tab.
  void SetPage(const std::string& page);
  // What the page calls the element that it's on, the number that it has, and
  // where it is.
  void SetElement(const std::string& name, int ref, const gfx::Rect& bounds);
  // The name of a file or of a key.
  void SetDetail(const std::string& detail);
  void SetCharacters(int characters);

  // `about` goes first, and then `text`, which is what the page has, and
  // `picture`, which is a JPEG.
  void Succeed(const base::DictValue& about,
               std::optional<std::string> text = std::nullopt,
               std::optional<std::vector<uint8_t>> picture = std::nullopt);
  // `message` is for the AI, and says what it can do about it.
  void Fail(std::string_view code, std::string_view message);
  void Fail(const PageError& error);

 private:
  void Finish(mojom::ToolResultPtr result);
  void Show();

  base::WeakPtr<AgentsService> service_;
  AgentStep step_;
  base::WeakPtr<AgentSteps> steps_;
  mojom::AgentHost::CallToolCallback callback_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_TOOL_ANSWER_H_
