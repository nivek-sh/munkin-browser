// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_questions.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/munkin/agents/agent_sites.h"

namespace munkin {

namespace {

int GetNextId() {
  static int last_id = 0;
  return ++last_id;
}

}  // namespace

AgentQuestion::AgentQuestion() = default;
AgentQuestion::AgentQuestion(Kind kind) : kind(kind) {}
AgentQuestion::AgentQuestion(const AgentQuestion&) = default;
AgentQuestion::AgentQuestion(AgentQuestion&&) = default;
AgentQuestion& AgentQuestion::operator=(const AgentQuestion&) = default;
AgentQuestion& AgentQuestion::operator=(AgentQuestion&&) = default;
AgentQuestion::~AgentQuestion() = default;

bool AgentQuestion::IsSameAs(const AgentQuestion& other) const {
  return kind == other.kind && space == other.space && page == other.page &&
         url == other.url && text == other.text &&
         sends_form == other.sends_form && file == other.file;
}

bool CanAskInProgram(const AgentQuestion& question, AskPlace place) {
  using Kind = AgentQuestion::Kind;
  if (place == AskPlace::kMunkin) {
    return false;
  }
  switch (question.kind) {
    case Kind::kVisit:
      return !question.sends_form || place == AskPlace::kProgramForAll;
    case Kind::kFrame:
    case Kind::kRead:
    case Kind::kDownload:
    case Kind::kHelp:
      return true;
    case Kind::kUse:
    case Kind::kSend:
    case Kind::kDialog:
      return place == AskPlace::kProgramForAll;
    case Kind::kUpload:
      // Only Munkin can choose one.
      return !question.file.empty() && place == AskPlace::kProgramForAll;
    case Kind::kPaused:
      // It's what stops a program that insists.
      return false;
  }
}

bool CanAllowAlone(const AgentQuestion& question, AgentMode mode) {
  using Kind = AgentQuestion::Kind;
  if (mode == AgentMode::kSupervised) {
    return false;
  }
  if (mode != AgentMode::kFull) {
    // What only looks at things. The devices of the person's network aren't
    // like the other sites: many let in whoever reaches them.
    return ((question.kind == Kind::kVisit && !question.sends_form) ||
            question.kind == Kind::kFrame || question.kind == Kind::kRead ||
            question.kind == Kind::kDownload) &&
           !IsLocalPlace(question.url);
  }
  switch (question.kind) {
    case Kind::kVisit:
    case Kind::kFrame:
    case Kind::kRead:
    case Kind::kUse:
    case Kind::kSend:
    case Kind::kDialog:
    case Kind::kDownload:
      return true;
    case Kind::kUpload:
      return !question.file.empty();
    case Kind::kHelp:
    case Kind::kPaused:
      // They aren't about allowing something.
      return false;
  }
}

bool CanReview(const AgentQuestion& question) {
  return CanAllowAlone(question, AgentMode::kFull) && !question.needs_person &&
         !IsLocalPlace(question.url);
}

bool CanLastWhileConnected(const AgentQuestion& question) {
  using Kind = AgentQuestion::Kind;
  return question.kind == Kind::kVisit || question.kind == Kind::kFrame ||
         question.kind == Kind::kRead;
}

AgentQuestions::AgentQuestions(AgentPatience& patience,
                               Reviewer reviewer,
                               RepliedCallback on_replied,
                               base::RepeatingClosure on_changed)
    : patience_(patience),
      reviewer_(std::move(reviewer)),
      on_replied_(std::move(on_replied)),
      on_changed_(std::move(on_changed)) {
  if (patience_->is_paused) {
    Pause();
  }
}

AgentQuestions::~AgentQuestions() = default;

void AgentQuestions::Ask(AgentQuestion question,
                         base::TimeDelta time_to_wait,
                         AnswerCallback callback) {
  using State = AgentAnswer::State;
  // With full access, the person has changed their mind about the refusals.
  if (CanAllowAlone(question, mode_) &&
      (mode_ == AgentMode::kFull || !is_paused())) {
    const AgentAnswer answer{.state = State::kAnswered,
                             .reply = AgentReply::kOnce,
                             .file = question.file,
                             .by = AgentAnswer::By::kMode};
    on_replied_.Run(question, answer);
    std::move(callback).Run(answer);
    return;
  }
  if (is_paused()) {
    std::move(callback).Run({.state = State::kPaused});
    return;
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(
      kept_, [&](const Kept& kept) { return now - kept.time > kTimeToAnswer; });
  const auto kept = std::ranges::find_if(kept_, [&](const Kept& each) {
    return each.question.IsSameAs(question);
  });
  if (kept != kept_.end()) {
    const AgentAnswer answer = kept->answer;
    if (answer.IsAllowed()) {
      // It's only for one time.
      kept_.erase(kept);
    }
    std::move(callback).Run(answer);
    return;
  }
  const bool is_new = !pending_;
  if (is_new) {
    question.id = GetNextId();
    pending_ = std::move(question);
    is_in_program_ = false;
    is_reviewing_ =
        mode_ == AgentMode::kAuto && reviewer_ && CanReview(*pending_);
    expiry_.Start(FROM_HERE, kTimeToAnswer,
                  base::BindOnce(&AgentQuestions::Finish,
                                 base::Unretained(this), AgentAnswer()));
  } else if (!pending_->IsSameAs(question)) {
    std::move(callback).Run({.state = State::kBusy});
    return;
  }

  const int waiter = ++last_waiter_;
  waiters_.push_back({waiter, std::move(callback)});
  if (time_to_wait < kTimeToAnswer) {
    StopWaitingLater(waiter, time_to_wait);
  }
  if (is_new && is_reviewing_) {
    reviewer_.Run(*pending_,
                  base::BindOnce(&AgentQuestions::OnReviewed,
                                 weak_factory_.GetWeakPtr(), pending_->id));
  } else if (is_new) {
    on_changed_.Run();
  }
}

void AgentQuestions::OnReviewed(int id, bool is_allowed) {
  if (!pending_ || pending_->id != id || !is_reviewing_) {
    return;
  }
  is_reviewing_ = false;
  if (is_allowed) {
    Resolve({.state = AgentAnswer::State::kAnswered,
             .reply = AgentReply::kOnce,
             .file = pending_->file,
             .by = AgentAnswer::By::kReview});
  } else {
    on_changed_.Run();
  }
}

void AgentQuestions::CheckPaused() {
  const bool asks_to_go_on =
      pending_ && pending_->kind == AgentQuestion::Kind::kPaused;
  if (is_paused() == asks_to_go_on) {
    return;
  }
  expiry_.Stop();
  pending_.reset();
  is_reviewing_ = false;
  if (is_paused()) {
    Pause();
  }
  for (Waiter& waiter : std::exchange(waiters_, {})) {
    // Later, because the one that has changed it is still at it.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE,
        base::BindOnce(std::move(waiter.callback),
                       AgentAnswer{.state = AgentAnswer::State::kPaused}));
  }
}

void AgentQuestions::SetMode(AgentMode mode) {
  if (mode_ == mode) {
    return;
  }
  mode_ = mode;
  if (!pending_) {
    return;
  }
  if (is_paused()) {
    if (mode_ == AgentMode::kFull) {
      Reply(pending_->id, AgentReply::kOnce);
    }
  } else if (CanAllowAlone(*pending_, mode_)) {
    Resolve({.state = AgentAnswer::State::kAnswered,
             .reply = AgentReply::kOnce,
             .file = pending_->file,
             .by = AgentAnswer::By::kMode});
  } else if (is_reviewing_) {
    // Now it's for the person.
    is_reviewing_ = false;
    on_changed_.Run();
  }
}

void AgentQuestions::StopWaitingLater(int waiter, base::TimeDelta time) {
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AgentQuestions::StopWaiting, weak_factory_.GetWeakPtr(),
                     waiter, time),
      time);
}

void AgentQuestions::StopWaiting(int waiter, base::TimeDelta time) {
  const auto it = std::ranges::find(waiters_, waiter, &Waiter::id);
  if (it == waiters_.end()) {
    return;
  }
  if (is_in_program()) {
    StopWaitingLater(waiter, time);
    return;
  }
  AnswerCallback callback = std::move(it->callback);
  waiters_.erase(it);
  std::move(callback).Run({.state = AgentAnswer::State::kWaiting});
}

void AgentQuestions::ForgetPage(std::string_view page) {
  std::erase_if(kept_,
                [&](const Kept& kept) { return kept.question.page == page; });
  if (pending_ && pending_->page == page) {
    Finish(AgentAnswer());
  }
}

void AgentQuestions::ForgetAll() {
  kept_.clear();
  if (pending_ && pending_->kind != AgentQuestion::Kind::kPaused) {
    Finish(AgentAnswer());
  }
}

void AgentQuestions::Reply(int id,
                           AgentReply reply,
                           const base::FilePath& file) {
  if (!pending() || pending_->id != id) {
    return;
  }
  const AgentAnswer answer{
      .state = AgentAnswer::State::kAnswered, .reply = reply, .file = file};
  if (pending_->kind == AgentQuestion::Kind::kPaused) {
    if (answer.IsAllowed()) {
      *patience_ = AgentPatience();
      pending_.reset();
      on_changed_.Run();
    }
    return;
  }
  Resolve(answer);
}

void AgentQuestions::Resolve(const AgentAnswer& answer) {
  const AgentQuestion question = *pending_;
  if (answer.by == AgentAnswer::By::kPerson) {
    patience_->refusals = answer.IsAllowed() ? 0 : patience_->refusals + 1;
  }
  if (waiters_.empty() || !answer.IsAllowed()) {
    kept_.push_back({question, answer, base::TimeTicks::Now()});
  }
  const base::WeakPtr<AgentQuestions> self = weak_factory_.GetWeakPtr();
  // It can change the profile, and then the agent may not be there anymore.
  on_replied_.Run(question, answer);
  if (self) {
    Finish(answer);
  }
}

void AgentQuestions::Finish(const AgentAnswer& answer) {
  expiry_.Stop();
  pending_.reset();
  is_reviewing_ = false;
  if (patience_->refusals >= kMaxRefusals) {
    Pause();
  }
  const base::WeakPtr<AgentQuestions> self = weak_factory_.GetWeakPtr();
  for (Waiter& waiter : std::exchange(waiters_, {})) {
    std::move(waiter.callback).Run(answer);
  }
  if (self) {
    on_changed_.Run();
  }
}

void AgentQuestions::Pause() {
  patience_->is_paused = true;
  pending_ = AgentQuestion(AgentQuestion::Kind::kPaused);
  pending_->id = GetNextId();
}

}  // namespace munkin
