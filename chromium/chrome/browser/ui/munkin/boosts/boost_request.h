// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_REQUEST_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_REQUEST_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/timer/timer.h"
#include "chrome/browser/ui/munkin/ai/agent_program.h"

namespace munkin {

class AgentProcess;
class AgentProtocol;
class AiService;

// Asks the AI for a boost, once, with the program that answers by default.
class BoostRequest {
 public:
  struct Answer {
    std::string text;
    // The message with what has gone wrong, or 0, and what the program says.
    int error = 0;
    std::string error_detail;
  };
  using DoneCallback = base::OnceCallback<void(Answer)>;

  // `on_done` can destroy this.
  BoostRequest(AiService* service,
               const std::string& prompt,
               DoneCallback on_done);
  BoostRequest(const BoostRequest&) = delete;
  BoostRequest& operator=(const BoostRequest&) = delete;
  ~BoostRequest();

 private:
  void OnLine(const std::string& line);
  void Finish(Answer answer);
  void Fail(int error, const std::string& detail = std::string());

  const raw_ref<AiService> service_;
  const AgentChoice choice_;
  DoneCallback on_done_;
  std::unique_ptr<AgentProtocol> protocol_;
  std::unique_ptr<AgentProcess> process_;
  std::string text_;
  bool has_told_id_ = false;
  base::OneShotTimer timer_;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_REQUEST_H_
