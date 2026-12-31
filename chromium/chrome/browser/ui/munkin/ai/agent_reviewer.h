// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_REVIEWER_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_REVIEWER_H_

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "base/containers/unique_ptr_adapters.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/munkin/ai/agent_session.h"

namespace munkin {

class Agent;
class AiService;
struct AgentQuestion;

// Has an AI look at what an agent asks for, so that the person only gets what
// isn't clear. It's the program of the agent, in a conversation of its own that
// has no tools and doesn't know what the agent has read.
class AgentReviewer {
 public:
  using ReviewedCallback = base::OnceCallback<void(bool is_allowed)>;

  explicit AgentReviewer(AiService* service);
  AgentReviewer(const AgentReviewer&) = delete;
  AgentReviewer& operator=(const AgentReviewer&) = delete;
  ~AgentReviewer();

  // `requests` is what the person has asked `agent` for, if it's known. Runs
  // `callback` with no if there's no answer.
  void Review(const Agent& agent,
              const std::string& kind,
              std::vector<std::string> requests,
              const AgentQuestion& question,
              ReviewedCallback callback);

 private:
  void OnAnswer(AgentSession* session,
                ReviewedCallback callback,
                AgentSession::Answer answer);

  const raw_ref<AiService> service_;
  std::set<std::unique_ptr<AgentSession>, base::UniquePtrComparator> sessions_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_REVIEWER_H_
