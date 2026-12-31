// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_questions.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/test/task_environment.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using Kind = AgentQuestion::Kind;
using State = AgentAnswer::State;
using By = AgentAnswer::By;

AgentQuestion MakeQuestion(std::string_view url, std::string_view page = "") {
  AgentQuestion question(Kind::kVisit);
  question.url = GURL(url);
  question.page = std::string(page);
  return question;
}

AgentQuestion MakeUse(std::string_view text = "") {
  AgentQuestion question(Kind::kUse);
  question.url = GURL("https://a.test/");
  question.text = std::string(text);
  return question;
}

class AgentQuestionsTest : public testing::Test {
 protected:
  // Returns where the answer is going to be.
  std::shared_ptr<std::optional<AgentAnswer>> Ask(
      AgentQuestion question,
      base::TimeDelta time = AgentQuestions::kTimeToWait) {
    auto place = std::make_shared<std::optional<AgentAnswer>>();
    questions_.Ask(
        std::move(question), time,
        base::BindOnce([](std::shared_ptr<std::optional<AgentAnswer>> place,
                          AgentAnswer answer) { *place = answer; },
                       place));
    return place;
  }

  void Reply(AgentReply reply) {
    ASSERT_TRUE(questions_.pending());
    questions_.Reply(questions_.pending()->id, reply);
  }

  base::test::TaskEnvironment environment_{
      base::test::TaskEnvironment::TimeSource::MOCK_TIME};
  AgentPatience patience_;
  std::vector<AgentReply> replies_;
  int changes_ = 0;
  std::vector<base::OnceCallback<void(bool)>> reviewed_;
  AgentQuestions questions_{
      patience_,
      base::BindRepeating(
          [](std::vector<base::OnceCallback<void(bool)>>* reviewed,
             const AgentQuestion&,
             base::OnceCallback<void(bool)> callback) {
            reviewed->push_back(std::move(callback));
          },
          &reviewed_),
      base::BindRepeating(
          [](std::vector<AgentReply>* replies,
             const AgentQuestion&,
             const AgentAnswer& answer) { replies->push_back(answer.reply); },
          &replies_),
      base::BindRepeating([](int* changes) { ++*changes; }, &changes_)};
};

TEST_F(AgentQuestionsTest, Answers) {
  const auto answer = Ask(MakeQuestion("https://a.test/"));
  EXPECT_FALSE(answer->has_value());
  EXPECT_EQ(changes_, 1);
  Reply(AgentReply::kOnce);
  EXPECT_TRUE((*answer)->IsAllowed());
  EXPECT_FALSE(questions_.pending());
  EXPECT_EQ(changes_, 2);
  // It was only for that one.
  const auto again = Ask(MakeQuestion("https://a.test/"));
  EXPECT_FALSE(again->has_value());
}

TEST_F(AgentQuestionsTest, NothingIsAllowedByWaiting) {
  const auto answer = Ask(MakeQuestion("https://a.test/"));
  environment_.FastForwardBy(AgentQuestions::kTimeToWait);
  EXPECT_EQ((*answer)->state, State::kWaiting);
  EXPECT_FALSE((*answer)->IsAllowed());
  EXPECT_TRUE(questions_.pending());
  environment_.FastForwardBy(AgentQuestions::kTimeToAnswer);
  EXPECT_FALSE(questions_.pending());
  EXPECT_TRUE(replies_.empty());

  const auto patient =
      Ask(MakeQuestion("https://b.test/"), AgentQuestions::kTimeToAnswer);
  environment_.FastForwardBy(AgentQuestions::kTimeToAnswer);
  EXPECT_EQ((*patient)->state, State::kExpired);
  EXPECT_FALSE((*patient)->IsAllowed());
}

TEST_F(AgentQuestionsTest, KeepsALateAnswerForTheSameQuestion) {
  Ask(MakeQuestion("https://a.test/"));
  environment_.FastForwardBy(AgentQuestions::kTimeToWait);
  Reply(AgentReply::kOnce);
  const auto other = Ask(MakeQuestion("https://a.test/other"));
  EXPECT_FALSE(other->has_value());
  const auto same = Ask(MakeQuestion("https://a.test/"));
  ASSERT_TRUE(same->has_value());
  EXPECT_TRUE((*same)->IsAllowed());
  // Only once.
  const auto again = Ask(MakeQuestion("https://a.test/"));
  EXPECT_EQ((*again)->state, State::kBusy);
}

TEST_F(AgentQuestionsTest, ForgetsLateAnswers) {
  Ask(MakeQuestion("https://a.test/"));
  environment_.FastForwardBy(AgentQuestions::kTimeToWait);
  Reply(AgentReply::kOnce);
  environment_.FastForwardBy(AgentQuestions::kTimeToAnswer + base::Seconds(1));
  EXPECT_FALSE(Ask(MakeQuestion("https://a.test/"))->has_value());
}

TEST_F(AgentQuestionsTest, WaitsWhileTheProgramAsks) {
  const auto answer = Ask(MakeQuestion("https://a.test/"));
  questions_.set_is_in_program(true);
  environment_.FastForwardBy(AgentQuestions::kTimeToWait * 3);
  EXPECT_FALSE(answer->has_value());
  // The person has closed it there.
  questions_.set_is_in_program(false);
  environment_.FastForwardBy(AgentQuestions::kTimeToWait);
  EXPECT_EQ((*answer)->state, State::kWaiting);

  questions_.set_is_in_program(true);
  const auto other = Ask(MakeQuestion("https://a.test/"));
  environment_.FastForwardBy(AgentQuestions::kTimeToAnswer);
  EXPECT_EQ((*other)->state, State::kExpired);
  // Another question isn't there on its own.
  Ask(MakeQuestion("https://b.test/"));
  EXPECT_FALSE(questions_.is_in_program());
}

TEST(CanAskInProgramTest, KeepsWhatIsDelicateInTheBrowser) {
  const auto get_places = [](const AgentQuestion& question) {
    std::string places;
    for (const AskPlace place :
         {AskPlace::kMunkin, AskPlace::kProgram, AskPlace::kProgramForAll}) {
      places += CanAskInProgram(question, place) ? "y" : "n";
    }
    return places;
  };
  for (const Kind kind : {Kind::kVisit, Kind::kFrame, Kind::kRead,
                          Kind::kDownload, Kind::kHelp}) {
    EXPECT_EQ(get_places(AgentQuestion(kind)), "nyy");
  }
  for (const Kind kind : {Kind::kUse, Kind::kSend, Kind::kDialog}) {
    EXPECT_EQ(get_places(AgentQuestion(kind)), "nny");
  }
  EXPECT_EQ(get_places(AgentQuestion(Kind::kPaused)), "nnn");
  AgentQuestion form(Kind::kVisit);
  form.sends_form = true;
  EXPECT_EQ(get_places(form), "nny");
  AgentQuestion upload(Kind::kUpload);
  EXPECT_EQ(get_places(upload), "nnn");
  upload.file = base::FilePath(FILE_PATH_LITERAL("C:\\a.txt"));
  EXPECT_EQ(get_places(upload), "nny");
}

TEST_F(AgentQuestionsTest, HasOneQuestionAtMost) {
  const auto first = Ask(MakeQuestion("https://a.test/"));
  const auto second = Ask(MakeQuestion("https://b.test/"));
  EXPECT_EQ((*second)->state, State::kBusy);
  // What the agent says doesn't make it another one.
  AgentQuestion same = MakeQuestion("https://a.test/");
  same.reason = "It's urgent";
  const auto third = Ask(std::move(same));
  EXPECT_FALSE(third->has_value());
  EXPECT_TRUE(questions_.pending()->reason.empty());
  Reply(AgentReply::kOnce);
  EXPECT_TRUE((*first)->IsAllowed());
  EXPECT_TRUE((*third)->IsAllowed());
}

TEST_F(AgentQuestionsTest, DoesNotAskAgainAfterANo) {
  Ask(MakeQuestion("https://a.test/"));
  Reply(AgentReply::kNo);
  const auto again = Ask(MakeQuestion("https://a.test/"));
  EXPECT_FALSE((*again)->IsAllowed());
  EXPECT_EQ((*again)->state, State::kAnswered);
  EXPECT_FALSE(questions_.pending());
}

TEST_F(AgentQuestionsTest, PausesAfterThreeRefusals) {
  for (const char* const url : {"https://a.test/", "https://b.test/"}) {
    Ask(MakeQuestion(url));
    Reply(AgentReply::kNo);
    EXPECT_FALSE(questions_.is_paused());
  }
  Ask(MakeQuestion("https://c.test/"));
  Reply(AgentReply::kNever);
  EXPECT_TRUE(questions_.is_paused());
  ASSERT_TRUE(questions_.pending());
  EXPECT_EQ(questions_.pending()->kind, Kind::kPaused);
  EXPECT_EQ((*Ask(MakeQuestion("https://d.test/")))->state, State::kPaused);

  // It isn't forgotten by itself, nor by saying no.
  environment_.FastForwardBy(base::Hours(5));
  Reply(AgentReply::kNo);
  EXPECT_TRUE(questions_.is_paused());
  Reply(AgentReply::kOnce);
  EXPECT_FALSE(questions_.is_paused());
  EXPECT_FALSE(questions_.pending());
  EXPECT_FALSE(Ask(MakeQuestion("https://d.test/"))->has_value());
}

TEST_F(AgentQuestionsTest, AYesStartsTheCountAgain) {
  for (int i = 0; i < 6; ++i) {
    Ask(MakeQuestion("https://a.test/" + std::to_string(i)));
    Reply(i % 3 == 2 ? AgentReply::kOnce : AgentReply::kNo);
  }
  EXPECT_FALSE(questions_.is_paused());
}

TEST_F(AgentQuestionsTest, SharesThePatienceOfItsProgram) {
  AgentQuestions other(patience_, {}, base::DoNothing(), base::DoNothing());
  patience_.is_paused = true;
  questions_.CheckPaused();
  other.CheckPaused();
  EXPECT_EQ(other.pending()->kind, Kind::kPaused);
  Reply(AgentReply::kOnce);
  other.CheckPaused();
  EXPECT_FALSE(other.pending());

  // Connecting again doesn't help.
  patience_.is_paused = true;
  const AgentQuestions later(patience_, {}, base::DoNothing(),
                             base::DoNothing());
  EXPECT_EQ(later.pending()->kind, Kind::kPaused);
}

TEST_F(AgentQuestionsTest, ForgetsThePagesThatClose) {
  const auto answer = Ask(MakeQuestion("https://a.test/", "p1"));
  questions_.ForgetPage("p2");
  EXPECT_TRUE(questions_.pending());
  questions_.ForgetPage("p1");
  EXPECT_FALSE(questions_.pending());
  EXPECT_EQ((*answer)->state, State::kExpired);
}

TEST_F(AgentQuestionsTest, IgnoresAnswersToOtherQuestions) {
  const auto answer = Ask(MakeQuestion("https://a.test/"));
  questions_.Reply(questions_.pending()->id - 1, AgentReply::kOnce);
  EXPECT_FALSE(answer->has_value());
}

TEST_F(AgentQuestionsTest, FullAccessNeedsNoAnswer) {
  questions_.SetMode(AgentMode::kFull);
  AgentQuestion upload(Kind::kUpload);
  upload.file = base::FilePath(FILE_PATH_LITERAL("a.txt"));
  for (AgentQuestion question :
       {MakeQuestion("https://a.test/"), AgentQuestion(Kind::kSend),
        AgentQuestion(Kind::kUse), AgentQuestion(Kind::kDownload), upload}) {
    question.needs_person = true;
    const auto answer = Ask(question);
    ASSERT_TRUE(answer->has_value());
    EXPECT_TRUE((*answer)->IsAllowed());
    EXPECT_EQ((*answer)->by, By::kMode);
    EXPECT_EQ((*answer)->file, question.file);
  }
  EXPECT_THAT(replies_, testing::SizeIs(5));
  EXPECT_EQ(changes_, 0);

  // Only the person can do these.
  EXPECT_FALSE(Ask(AgentQuestion(Kind::kHelp))->has_value());
  Reply(AgentReply::kOnce);
  EXPECT_FALSE(Ask(AgentQuestion(Kind::kUpload))->has_value());
  Reply(AgentReply::kNo);

  questions_.SetMode(AgentMode::kSupervised);
  EXPECT_FALSE(Ask(MakeQuestion("https://a.test/"))->has_value());
}

TEST_F(AgentQuestionsTest, FullAccessAnswersWhatWasAsked) {
  const auto answer = Ask(MakeQuestion("https://a.test/"));
  questions_.SetMode(AgentMode::kFull);
  EXPECT_TRUE((*answer)->IsAllowed());
  EXPECT_FALSE(questions_.pending());

  questions_.SetMode(AgentMode::kSupervised);
  const auto help = Ask(AgentQuestion(Kind::kHelp));
  questions_.SetMode(AgentMode::kFull);
  EXPECT_FALSE(help->has_value());
  EXPECT_TRUE(questions_.pending());
}

TEST_F(AgentQuestionsTest, OnlyFullAccessEndsThePause) {
  for (int i = 0; i < 3; ++i) {
    Ask(MakeQuestion("https://a.test/" + std::to_string(i)));
    Reply(AgentReply::kNo);
  }
  EXPECT_TRUE(questions_.is_paused());
  questions_.SetMode(AgentMode::kBrowse);
  EXPECT_TRUE(questions_.is_paused());
  EXPECT_EQ((*Ask(MakeQuestion("https://a.test/")))->state, State::kPaused);
  questions_.SetMode(AgentMode::kFull);
  EXPECT_FALSE(questions_.is_paused());
  EXPECT_FALSE(questions_.pending());
}

TEST_F(AgentQuestionsTest, BrowsesWithoutAsking) {
  const auto asked = Ask(MakeQuestion("https://a.test/"));
  for (const AgentMode mode : {AgentMode::kBrowse, AgentMode::kAuto}) {
    questions_.SetMode(mode);
    EXPECT_TRUE((*asked)->IsAllowed());
    for (const Kind kind :
         {Kind::kVisit, Kind::kFrame, Kind::kRead, Kind::kDownload}) {
      AgentQuestion question(kind);
      question.url = GURL("https://b.test/");
      const auto answer = Ask(question);
      ASSERT_TRUE(answer->has_value());
      EXPECT_TRUE((*answer)->IsAllowed());
      EXPECT_EQ((*answer)->by, By::kMode);
      // The devices at home.
      question.url = GURL("http://192.168.1.1/");
      EXPECT_FALSE(Ask(question)->has_value());
      Reply(AgentReply::kOnce);
    }
  }
  EXPECT_THAT(reviewed_, testing::IsEmpty());
}

TEST_F(AgentQuestionsTest, AsksAboutTheRestWhenItBrowses) {
  questions_.SetMode(AgentMode::kBrowse);
  AgentQuestion form = MakeQuestion("https://a.test/");
  form.sends_form = true;
  AgentQuestion upload(Kind::kUpload);
  upload.file = base::FilePath(FILE_PATH_LITERAL("a.txt"));
  for (const AgentQuestion& question :
       {form, upload, AgentQuestion(Kind::kUse), AgentQuestion(Kind::kSend),
        AgentQuestion(Kind::kDialog), AgentQuestion(Kind::kHelp)}) {
    EXPECT_FALSE(Ask(question)->has_value());
    Reply(AgentReply::kOnce);
  }
  EXPECT_THAT(reviewed_, testing::IsEmpty());
}

TEST_F(AgentQuestionsTest, AReviewCanAllowIt) {
  questions_.SetMode(AgentMode::kAuto);
  const auto answer = Ask(MakeUse());
  ASSERT_THAT(reviewed_, testing::SizeIs(1));
  // The person doesn't see anything.
  EXPECT_FALSE(questions_.pending());
  EXPECT_FALSE(answer->has_value());
  EXPECT_EQ(changes_, 0);
  std::move(reviewed_[0]).Run(true);
  EXPECT_TRUE((*answer)->IsAllowed());
  EXPECT_EQ((*answer)->by, By::kReview);
  // It was only for that one.
  Ask(MakeUse());
  EXPECT_THAT(reviewed_, testing::SizeIs(2));
}

TEST_F(AgentQuestionsTest, ThePersonAnswersWhatAReviewDoesNot) {
  questions_.SetMode(AgentMode::kAuto);
  const auto answer = Ask(MakeUse());
  std::move(reviewed_[0]).Run(false);
  EXPECT_FALSE(answer->has_value());
  EXPECT_EQ(changes_, 1);
  Reply(AgentReply::kNo);
  EXPECT_FALSE((*answer)->IsAllowed());
  // What the person has refused isn't for a review.
  EXPECT_FALSE((*Ask(MakeUse()))->IsAllowed());
  EXPECT_THAT(reviewed_, testing::SizeIs(1));
}

TEST_F(AgentQuestionsTest, SomeThingsAreNeverReviewed) {
  questions_.SetMode(AgentMode::kAuto);
  AgentQuestion money = MakeUse();
  money.needs_person = true;
  AgentQuestion local = MakeUse();
  local.url = GURL("http://router/");
  for (const AgentQuestion& question :
       {money, local, AgentQuestion(Kind::kHelp),
        AgentQuestion(Kind::kUpload)}) {
    EXPECT_FALSE(Ask(question)->has_value());
    Reply(AgentReply::kOnce);
  }
  EXPECT_THAT(reviewed_, testing::IsEmpty());
}

TEST_F(AgentQuestionsTest, AReviewThatIsLateDoesNothing) {
  questions_.SetMode(AgentMode::kAuto);
  AgentQuestion question = MakeUse();
  question.page = "p1";
  const auto gone = Ask(question);
  questions_.ForgetPage("p1");
  EXPECT_EQ((*gone)->state, State::kExpired);

  // With another mode, it's for the person.
  const auto asked = Ask(question);
  questions_.SetMode(AgentMode::kBrowse);
  EXPECT_TRUE(questions_.pending());
  std::move(reviewed_[0]).Run(true);
  std::move(reviewed_[1]).Run(true);
  EXPECT_FALSE(asked->has_value());
  EXPECT_TRUE(questions_.pending());
}

TEST_F(AgentQuestionsTest, AReviewDoesNotForgetTheRefusals) {
  questions_.SetMode(AgentMode::kAuto);
  for (int i = 0; i < 3; ++i) {
    Ask(MakeUse(std::to_string(i)));
    std::move(reviewed_.back()).Run(false);
    Reply(AgentReply::kNo);
    if (!questions_.is_paused()) {
      Ask(MakeUse("other"));
      std::move(reviewed_.back()).Run(true);
    }
  }
  EXPECT_TRUE(questions_.is_paused());
}

}  // namespace
}  // namespace munkin
