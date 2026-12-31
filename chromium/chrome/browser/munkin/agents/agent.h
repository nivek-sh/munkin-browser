// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_

#include <string>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/munkin/agents/agent_page_tools.h"
#include "chrome/browser/munkin/agents/agent_profile.h"
#include "chrome/browser/munkin/agents/agent_questions.h"
#include "chrome/common/munkin/agents.mojom.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"

namespace munkin {

class AgentsService;
class ToolAnswer;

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

  const std::string& program() const { return program_; }
  // How it calls itself.
  const std::string& client() const { return client_; }
  // The file of the program that has opened the bridge, or empty if it isn't
  // known.
  const base::FilePath& opener() const { return opener_; }
  void set_opener(base::FilePath opener) { opener_ = std::move(opener); }

  // Returns what it can do now, or null if the person has taken it all away.
  const AgentProfile* GetProfile() const;

  // Closes its pages that can't be where they are anymore.
  void OnSettingsChanged();

  // Puts the question that there is now inside the program too, if the person
  // can answer it there, and takes away the one that there was.
  void ShareQuestion();
  // Whether the program has answered a question too soon to be the person.
  bool answers_alone() const { return answers_alone_; }

  AgentQuestions& questions() { return questions_; }
  const AgentQuestions& questions() const { return questions_; }

  // mojom::AgentHost:
  void CallTool(const std::string& tool,
                base::DictValue arguments,
                CallToolCallback callback) override;

 private:
  // Does what the answer of the person means for the next times.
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
  base::FilePath opener_;
  AgentQuestions questions_;
  AgentPageTools page_tools_;
  mojo::Remote<mojom::AgentProgram> asker_;
  // The id of the last question that has been inside the program, or 0.
  int shared_question_ = 0;
  bool answers_alone_ = false;
  mojo::Receiver<mojom::AgentHost> receiver_{this};
  base::WeakPtrFactory<Agent> weak_factory_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_H_
