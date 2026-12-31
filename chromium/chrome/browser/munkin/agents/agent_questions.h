// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_AGENT_QUESTIONS_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_AGENT_QUESTIONS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/munkin/agents/agent_settings.h"
#include "chrome/common/munkin/agent_mode.h"
#include "url/gurl.h"

namespace munkin {

// Something that an agent can't do without the person.
struct AgentQuestion {
  enum class Kind {
    // To open a page of `url`, or to let one of its pages go there.
    kVisit,
    // To use a frame of `url`, which is in one of its pages.
    kFrame,
    // To read a tab of the person that is at `url`.
    kRead,
    // To use the element called `text`, in a page of `url`.
    kUse,
    // To send a form to `url`.
    kSend,
    // The page asks `text`, and waits for yes or no.
    kDialog,
    // To keep the file called `text`, which comes from `url`.
    kDownload,
    // To send `file` to `url`. It's empty if the agent doesn't know which one.
    kUpload,
    // Something that only the person can do.
    kHelp,
    // Whether it can go on after so many refusals.
    kPaused,
  };

  AgentQuestion();
  explicit AgentQuestion(Kind kind);
  AgentQuestion(const AgentQuestion&);
  AgentQuestion(AgentQuestion&&);
  AgentQuestion& operator=(const AgentQuestion&);
  AgentQuestion& operator=(AgentQuestion&&);
  ~AgentQuestion();

  // Whether the same answer is right for both. What the agent says about it
  // doesn't matter.
  bool IsSameAs(const AgentQuestion& other) const;

  // Different for each one.
  int id = 0;
  Kind kind = Kind::kVisit;
  // The id of the space, or empty if it's in all of them.
  std::string space;
  // The id of the page or the tab, or empty if there's none yet.
  std::string page;
  GURL url;
  std::string text;
  // Whether it's a click, only for kUse.
  bool is_click = false;
  // What the agent says that it's for. Pages can have fooled it, so it's never
  // shown as if Munkin said it.
  std::string reason;
  // Whether going there also sends a form.
  bool sends_form = false;
  // Whether no AI can allow it: it's about money, or about a file that the
  // person may not want anyone to see.
  bool needs_person = false;
  base::FilePath file;
  // If it's known.
  std::optional<int64_t> size;
};

enum class AgentReply {
  kNo,
  // It can't ask for this site again.
  kNever,
  kOnce,
  kWhileConnected,
  // From now on, which changes the profile. For a file, it's only that one.
  kAlways,
  kAlwaysFolder,
};

// Whether the person can answer `question` inside a program that asks in
// `place` too.
bool CanAskInProgram(const AgentQuestion& question, AskPlace place);

// Whether an agent in `mode` can do what `question` is about without asking.
bool CanAllowAlone(const AgentQuestion& question, AgentMode mode);

// Whether an AI can allow what `question` is about, instead of the person.
bool CanReview(const AgentQuestion& question);

// Whether the person can say yes to `question` until the program closes.
bool CanLastWhileConnected(const AgentQuestion& question);

struct AgentAnswer {
  enum class State {
    kAnswered,
    // There's no answer yet. It can come later.
    kWaiting,
    // The person has another question first.
    kBusy,
    // The person has refused too many times, and it can't ask.
    kPaused,
    // Nobody has answered in a long time, or the page is gone.
    kExpired,
  };

  bool IsAllowed() const {
    return state == State::kAnswered && reply != AgentReply::kNo &&
           reply != AgentReply::kNever;
  }

  State state = State::kExpired;
  AgentReply reply = AgentReply::kNo;
  // The one that the person has chosen, only for kUpload.
  base::FilePath file;
  // Who has allowed it.
  enum class By {
    kPerson,
    // Nobody has been asked, because of the mode of the agent.
    kMode,
    // The AI that looks at it before the person.
    kReview,
  };
  By by = By::kPerson;
};

// How much an agent has insisted. It's of its program, so it doesn't start
// again by connecting again.
struct AgentPatience {
  int refusals = 0;
  bool is_paused = false;
};

// The question that an agent has for the person. There's one at most, and
// nothing is ever allowed because nobody answers.
class AgentQuestions {
 public:
  using AnswerCallback = base::OnceCallback<void(AgentAnswer)>;
  using RepliedCallback =
      base::RepeatingCallback<void(const AgentQuestion&, const AgentAnswer&)>;

  // Has an AI look at a question. It says yes only if it's clear.
  using Reviewer =
      base::RepeatingCallback<void(const AgentQuestion&,
                                   base::OnceCallback<void(bool is_allowed)>)>;

  // How long a tool waits. The programs give up on the ones that take longer,
  // unless they are asking the person themselves.
  static constexpr base::TimeDelta kTimeToWait = base::Seconds(45);
  static constexpr base::TimeDelta kTimeToAnswer = base::Minutes(10);
  static constexpr int kMaxRefusals = 3;

  // `on_replied` runs before anything that waits for the answer, and
  // `on_changed` when there's another question, or none. `patience` has to live
  // longer.
  AgentQuestions(AgentPatience& patience,
                 Reviewer reviewer,
                 RepliedCallback on_replied,
                 base::RepeatingClosure on_changed);
  AgentQuestions(const AgentQuestions&) = delete;
  AgentQuestions& operator=(const AgentQuestions&) = delete;
  ~AgentQuestions();

  // Runs `callback` with the answer, or without one after `time_to_wait`. If
  // the person answers later, the next one that asks the same gets it.
  void Ask(AgentQuestion question,
           base::TimeDelta time_to_wait,
           AnswerCallback callback);

  // Looks at whether the patience with the program has changed because of
  // another agent of it. It doesn't tell about it.
  void CheckPaused();

  // It's supervised until then. What it was asking doesn't wait anymore if it
  // can do it alone in `mode`.
  void SetMode(AgentMode mode);
  AgentMode mode() const { return mode_; }

  // Forgets the question if it's about `page`, which is gone.
  void ForgetPage(std::string_view page);
  // Forgets it whatever it's about, and the answers that nobody has used. If
  // it's paused, it still is.
  void ForgetAll();

  // Returns null if there's nothing to ask the person.
  const AgentQuestion* pending() const {
    return pending_ && !is_reviewing_ ? &*pending_ : nullptr;
  }
  bool is_paused() const { return patience_->is_paused; }

  // Whether the question is inside the program too, where the person hasn't
  // closed it. The tools wait for it in the meantime.
  bool is_in_program() const { return pending_ && is_in_program_; }
  void set_is_in_program(bool is_in_program) { is_in_program_ = is_in_program; }

  // The person has answered the question with the id `id`, if it's still there.
  void Reply(int id, AgentReply reply, const base::FilePath& file = {});

 private:
  struct Waiter {
    int id = 0;
    AnswerCallback callback;
  };
  // An answer that nobody was waiting for, or a refusal.
  struct Kept {
    AgentQuestion question;
    AgentAnswer answer;
    base::TimeTicks time;
  };

  void Pause();
  void OnReviewed(int id, bool is_allowed);
  // Ends the question with an answer to it.
  void Resolve(const AgentAnswer& answer);
  void StopWaitingLater(int waiter, base::TimeDelta time);
  void StopWaiting(int waiter, base::TimeDelta time);
  // Ends the question.
  void Finish(const AgentAnswer& answer);

  const raw_ref<AgentPatience> patience_;
  const Reviewer reviewer_;
  const RepliedCallback on_replied_;
  const base::RepeatingClosure on_changed_;
  std::optional<AgentQuestion> pending_;
  bool is_in_program_ = false;
  // Whether the person doesn't know about it yet, and may never do.
  bool is_reviewing_ = false;
  AgentMode mode_ = AgentMode::kSupervised;
  base::OneShotTimer expiry_;
  std::vector<Waiter> waiters_;
  int last_waiter_ = 0;
  std::vector<Kept> kept_;
  base::WeakPtrFactory<AgentQuestions> weak_factory_{this};
};

// For the agents that the person has paused.
inline constexpr std::string_view kPausedMessage =
    "The person has said no several times, and you can't do anything else "
    "until "
    "they let you. Stop, and tell them what you couldn't do.";

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_AGENT_QUESTIONS_H_
