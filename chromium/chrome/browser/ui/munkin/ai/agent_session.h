// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AI_AGENT_SESSION_H_
#define CHROME_BROWSER_UI_MUNKIN_AI_AGENT_SESSION_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

namespace munkin {

class AgentProcess;
class AgentProtocol;
class AiService;

// Asks a program one thing at a time, and gives each answer once it's complete.
// The program stays open between them, and closes with this object.
class AgentSession {
 public:
  struct Answer {
    std::string text;
    // The message with what has gone wrong, or 0, and what the program says.
    int error = 0;
    std::string error_detail;
  };
  using AnswerCallback = base::OnceCallback<void(Answer)>;

  AgentSession(AiService* service,
               const AgentChoice& choice,
               const std::string& instructions);
  AgentSession(const AgentSession&) = delete;
  AgentSession& operator=(const AgentSession&) = delete;
  ~AgentSession();

  // Not while it's answering, or after an error. `callback` can destroy this,
  // and doesn't run before this returns.
  void Ask(const std::string& prompt,
           base::TimeDelta max_time,
           AnswerCallback callback);

  bool is_answering() const { return !callback_.is_null(); }
  bool has_failed() const { return has_failed_; }

 private:
  void OnLine(const std::string& line);
  void Finish(Answer answer);
  void Fail(int error, const std::string& detail = std::string());

  const raw_ref<AiService> service_;
  const AgentChoice choice_;
  std::unique_ptr<AgentProtocol> protocol_;
  std::unique_ptr<AgentProcess> process_;
  AnswerCallback callback_;
  std::string text_;
  bool has_told_id_ = false;
  bool has_failed_ = false;
  base::OneShotTimer timer_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AI_AGENT_SESSION_H_
