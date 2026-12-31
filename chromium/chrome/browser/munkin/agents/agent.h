// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_

#include <map>
#include <optional>
#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_page_tools.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/browser/munkin/agents/agent_steps.h"
#include "chrome/browser/munkin/agents/tool_answer.h"
#include "chrome/common/munkin/agent_mode.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace tabs {
class TabInterface;
}  // namespace tabs

namespace munkin {

class AgentsService;

// A program that is using the browser. If the person opens it twice, there are
// two.
class Agent : public mojom::AgentHost {
 public:
  // `profile` is the id of the agent profile that it has asked for, or empty
  // for the usual one of the program with the id `program`. `asker` can ask the
  // person things inside the program. It's null if the program can't.
  Agent(AgentsService* service,
        std::string program,
        std::string profile,
        std::string client,
        mojo::PendingRemote<mojom::AgentProgram> asker);
  Agent(const Agent&) = delete;
  Agent& operator=(const Agent&) = delete;
  ~Agent() override;

  // Runs `on_disconnect`, which has to destroy this, once the program closes.
  mojo::PendingRemote<mojom::AgentHost> Bind(base::OnceClosure on_disconnect);

  base::WeakPtr<Agent> GetWeakPtr() { return weak_factory_.GetWeakPtr(); }

  AgentsService& service() { return *service_; }
  const std::string& program() const { return program_; }
  // Its name in what is written down.
  const std::string& log_id() const { return log_id_; }
  // How it calls itself.
  const std::string& client() const { return client_; }
  // The file of the program that has opened the bridge, or empty if it isn't
  // known.
  const base::FilePath& opener() const { return opener_; }
  void set_opener(base::FilePath opener) { opener_ = std::move(opener); }

  // Returns what it can do now, or null if the person has taken it all away.
  const AgentProfile* GetProfile() const;

  // Whether `program` is the same as this one, which had closed, and it's only
  // starting again.
  bool IsSameAs(const std::string& program,
                const std::string& profile,
                const std::string& client) const;
  // The program has closed. Its pages stay for a while, in case it comes back.
  void OnProgramGone();
  // It has come back. After it, it needs Bind() again.
  void ComeBack(mojo::PendingRemote<mojom::AgentProgram> asker);
  bool is_connected() const { return receiver_.is_bound(); }
  // Since when it isn't connected.
  base::TimeTicks gone_time() const { return gone_time_; }

  // What the person has told it to do.
  enum class Order {
    kWork,
    // To wait, with everything as it is.
    kWait,
    // Not to do anything else. It doesn't have pages anymore.
    kStop,
  };
  Order order() const { return order_; }
  // Whether it can't go on until the person says so, which is also after so
  // many refusals.
  bool is_paused() const {
    return order_ == Order::kWait || questions_.is_paused();
  }
  // It's also how it goes on after any of them.
  void Work();
  void Wait();
  void Stop();

  // Whether it's doing something, or it has something open to go on with.
  bool IsWorking() const;
  // Whether it has finished what the person had asked for, which is only known
  // for the ones that Munkin runs. Its pages stay for the next thing.
  void set_is_resting(bool is_resting) { is_resting_ = is_resting; }
  // Whether it has used the browser. The programs connect when they start, even
  // if they don't need it.
  bool HasStarted() const { return !steps_.all().empty(); }

  // The person sees what it does until the result is gone, and in the meantime
  // its pages stay.
  base::ScopedClosureRunner Watch();
  bool is_watched() const { return watchers_ > 0; }

  const AgentSteps& steps() const { return steps_; }
  AgentPages& pages() { return page_tools_.pages(); }
  // Returns the page that the person is using, or else the last one that the
  // agent has used. It's null if there's none.
  AgentPage* GetCurrentPage();

  // The person gives it `tab`, which has to be one for AgentPages::CheckTab().
  void TakeTab(tabs::TabInterface* tab);

  // Closes its pages that can't be where they are anymore.
  void OnSettingsChanged();

  // Puts the question that there is now inside the program too, if the person
  // can answer it there, and takes away the one that there was.
  void ShareQuestion();
  // Whether the program has answered a question too soon to be the person.
  bool answers_alone() const { return answers_alone_; }

  // How much it does on its own now.
  AgentMode mode() const { return questions_.mode(); }

  AgentQuestions& questions() { return questions_; }
  const AgentQuestions& questions() const { return questions_; }

  // mojom::AgentHost:
  void FollowsProgram(FollowsProgramCallback callback) override;
  void CallTool(const std::string& tool,
                base::DictValue arguments,
                const std::optional<std::string>& mode,
                CallToolCallback callback) override;

 private:
  struct WaitingCall {
    std::string tool;
    base::DictValue arguments;
    ToolAnswer answer;
  };

  void CallNow(const std::string& tool,
               const base::DictValue& arguments,
               ToolAnswer answer);
  void StopWaiting(int call);
  void StopWatching();
  void UpdateMode();

  // Starts something to write down that happens at `time`.
  AgentLogEntry CreateLogEntry(base::Time time) const;

  // Has an AI look at `question` before the person.
  void Review(const AgentQuestion& question,
              base::OnceCallback<void(bool is_allowed)> callback);

  // Writes it down, and does what the answer means for the next times.
  void OnReplied(const AgentQuestion& question, const AgentAnswer& answer);

  // The answer to the question with the id `id`, which was sent at `time`.
  void OnAnsweredInProgram(int id,
                           base::TimeTicks time,
                           mojom::ProgramAnswer answer);

  void ListSpaces(const AgentProfile& profile, ToolAnswer answer);
  void ListTabs(const AgentProfile& profile,
                const base::DictValue& arguments,
                ToolAnswer answer);

  const raw_ref<AgentsService> service_;
  const std::string program_;
  const std::string profile_;
  const std::string client_;
  const std::string log_id_;
  base::FilePath opener_;
  Order order_ = Order::kWork;
  // Until the person lets it go on. Each one with its id.
  std::map<int, WaitingCall> waiting_calls_;
  int last_waiting_call_ = 0;
  int watchers_ = 0;
  bool is_resting_ = false;
  base::TimeTicks gone_time_;
  AgentSteps steps_;
  AgentQuestions questions_;
  AgentPageTools page_tools_;
  mojo::Remote<mojom::AgentProgram> asker_;
  // The id of the last question that has been inside the program, or 0.
  int shared_question_ = 0;
  bool answers_alone_ = false;
  // The one that the program has said the last time. The person decides whether
  // it matters.
  std::optional<AgentMode> said_mode_;
  mojo::Receiver<mojom::AgentHost> receiver_{this};
  base::WeakPtrFactory<Agent> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
