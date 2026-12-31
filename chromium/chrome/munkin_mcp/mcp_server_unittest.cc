// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/munkin_mcp/mcp_server.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/test/bind.h"
#include "base/values.h"
#include "chrome/munkin_mcp/tools.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using ::testing::SizeIs;

constexpr char kMeta[] =
    R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28",)"
    R"("io.modelcontextprotocol/clientInfo":{"name":"new","version":"3"},)"
    R"("io.modelcontextprotocol/clientCapabilities":{}})";

class McpServerTest : public testing::Test {
 protected:
  struct Call {
    std::string tool;
    base::DictValue arguments;
    McpClient client;
    McpServer::OutputCallback callback;
  };

  // Returns the only answer to `line`.
  base::DictValue Ask(std::string_view line) {
    sent_.clear();
    server_.Read(line);
    EXPECT_THAT(sent_, SizeIs(1));
    return sent_.empty() ? base::DictValue() : sent_.back().Clone();
  }

  int GetErrorCode(const base::DictValue& answer) {
    return answer.FindIntByDottedPath("error.code").value_or(0);
  }

  // Greets it like a program with `capabilities`.
  void Greet(std::string_view capabilities) {
    Ask(base::StrCat({R"({"id":0,"method":"initialize","params":)"
                      R"({"protocolVersion":"2025-11-25","capabilities":)",
                      capabilities, "}}"}));
    sent_.clear();
  }

  // Calls a tool with the id `id`, and `more` in its parameters.
  void CallTool(std::string_view id, std::string_view more = "") {
    server_.Read(base::StrCat({R"({"id":)", id,
                               R"(,"method":"tools/call","params":)"
                               R"({"name":"spaces_list")",
                               more, "}}"}));
  }

  // Asks the person, and returns where the answer is going to be.
  std::shared_ptr<std::optional<PersonAnswer>> AskPerson(
      const std::string& message,
      const std::string& while_connected = "") {
    auto answer = std::make_shared<std::optional<PersonAnswer>>();
    server_.Ask({.message = message,
                 .answers_title = "Allow it",
                 .once = "Only once",
                 .while_connected = while_connected},
                base::BindLambdaForTesting(
                    [answer](PersonAnswer given) { *answer = given; }));
    return answer;
  }

  std::vector<Call> calls_;
  std::vector<base::DictValue> sent_;
  McpServer server_{
      "1.2",
      base::BindLambdaForTesting([this](const std::string& tool,
                                        base::DictValue arguments,
                                        const McpClient& client,
                                        McpServer::OutputCallback callback) {
        calls_.push_back(
            {tool, std::move(arguments), client, std::move(callback)});
      }),
      base::BindLambdaForTesting([this](const std::string& line) {
        EXPECT_EQ(line.find('\n'), std::string::npos);
        std::optional<base::DictValue> message =
            base::JSONReader::ReadDict(line, base::JSON_PARSE_RFC);
        ASSERT_TRUE(message);
        EXPECT_EQ(*message->FindString("jsonrpc"), "2.0");
        sent_.push_back(std::move(*message));
      })};
};

TEST_F(McpServerTest, GreetsWithTheVersionOfTheProgram) {
  for (const std::string version : {"2025-11-25", "2024-11-05"}) {
    const base::DictValue answer = Ask(base::StrCat(
        {R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":)"
         R"({"protocolVersion":")",
         version, R"(","clientInfo":{"name":"old","version":"1"}}})"}));
    const base::DictValue& result = *answer.FindDict("result");
    EXPECT_EQ(*result.FindString("protocolVersion"), version);
    EXPECT_EQ(*result.FindStringByDottedPath("serverInfo.version"), "1.2");
    EXPECT_TRUE(result.FindDictByDottedPath("capabilities.tools"));
    EXPECT_FALSE(result.contains("resultType"));
  }
}

TEST_F(McpServerTest, GreetsUnknownVersionsWithItsNewestOne) {
  const base::DictValue answer =
      Ask(R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":)"
          R"({"protocolVersion":"2031-01-01"}})");
  EXPECT_EQ(*answer.FindStringByDottedPath("result.protocolVersion"),
            "2025-11-25");
}

TEST_F(McpServerTest, IgnoresNotifications) {
  server_.Read(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
  server_.Read(R"({"jsonrpc":"2.0","method":"notifications/whatever"})");
  server_.Read("");
  server_.Read("  \r");
  EXPECT_THAT(sent_, IsEmpty());
}

TEST_F(McpServerTest, PrefersAGreeting) {
  const base::DictValue answer = Ask(base::StrCat(
      {R"({"jsonrpc":"2.0","id":"a","method":"server/discover","params":{)",
       kMeta, "}}"}));
  EXPECT_EQ(*answer.FindString("id"), "a");
  EXPECT_EQ(GetErrorCode(answer), -32601);
}

TEST_F(McpServerTest, RejectsOtherVersionsInARequest) {
  const base::DictValue answer =
      Ask(R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{"_meta":)"
          R"({"io.modelcontextprotocol/protocolVersion":"2027-01-01"}}})");
  EXPECT_EQ(GetErrorCode(answer), -32022);
  EXPECT_THAT(*answer.FindListByDottedPath("error.data.supported"),
              ElementsAre("2026-07-28"));
}

TEST_F(McpServerTest, ListsTheTools) {
  const base::DictValue old =
      Ask(R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})");
  const base::ListValue& tools = *old.FindListByDottedPath("result.tools");
  EXPECT_EQ(tools.size(), GetTools().size());
  for (const base::Value& tool : tools) {
    EXPECT_EQ(*tool.GetDict().FindStringByDottedPath("inputSchema.type"),
              "object");
    EXPECT_FALSE(tool.GetDict().FindString("description")->empty());
  }
  EXPECT_FALSE(old.FindDict("result")->contains("ttlMs"));

  const base::DictValue modern = Ask(base::StrCat(
      {R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{)", kMeta,
       "}}"}));
  EXPECT_EQ(modern.FindDict("result")->FindInt("ttlMs"), 0);
}

TEST_F(McpServerTest, CallsATool) {
  server_.Read(base::StrCat(
      {R"({"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":)"
       R"("page_text","arguments":{"page":"t1","offset":5},)",
       kMeta, "}}"}));
  ASSERT_THAT(calls_, SizeIs(1));
  EXPECT_EQ(calls_[0].tool, "page_text");
  EXPECT_EQ(calls_[0].client.name, "new 3");
  EXPECT_FALSE(calls_[0].client.can_ask);
  EXPECT_EQ(calls_[0].arguments.FindInt("offset"), 5);
  EXPECT_TRUE(server_.is_busy());

  std::move(calls_[0].callback).Run(ToolOutput(false, {"one", "two\nlines"}));
  EXPECT_FALSE(server_.is_busy());
  ASSERT_THAT(sent_, SizeIs(1));
  EXPECT_EQ(sent_[0].FindInt("id"), 7);
  const base::DictValue& result = *sent_[0].FindDict("result");
  EXPECT_EQ(result.FindBool("isError"), false);
  EXPECT_EQ(*result.FindString("resultType"), "complete");
  const base::ListValue& content = *result.FindList("content");
  ASSERT_THAT(content, SizeIs(2));
  EXPECT_EQ(*content[1].GetDict().FindString("text"), "two\nlines");
}

TEST_F(McpServerTest, AnswersInAnyOrder) {
  for (const char* const id : {"1", R"("1")"}) {
    server_.Read(base::StrCat({R"({"jsonrpc":"2.0","id":)", id,
                               R"(,"method":"tools/call","params":)"
                               R"({"name":"spaces_list"}})"}));
  }
  ASSERT_THAT(calls_, SizeIs(2));
  std::move(calls_[1].callback).Run(ToolOutput(true, {"b"}));
  std::move(calls_[0].callback).Run(ToolOutput(false, {"a"}));
  ASSERT_THAT(sent_, SizeIs(2));
  EXPECT_TRUE(sent_[0].Find("id")->is_string());
  EXPECT_EQ(sent_[0].FindBoolByDottedPath("result.isError"), true);
  EXPECT_TRUE(sent_[1].Find("id")->is_int());
}

TEST_F(McpServerTest, RejectsAnIdInUse) {
  constexpr char kCall[] = R"({"jsonrpc":"2.0","id":1,"method":"tools/call",)"
                           R"("params":{"name":"spaces_list"}})";
  server_.Read(kCall);
  EXPECT_EQ(GetErrorCode(Ask(kCall)), -32600);
  EXPECT_THAT(calls_, SizeIs(1));
}

TEST_F(McpServerTest, DoesNotAnswerWhatIsCancelled) {
  server_.Read(R"({"jsonrpc":"2.0","id":1,"method":"tools/call",)"
               R"("params":{"name":"spaces_list"}})");
  server_.Read(R"({"jsonrpc":"2.0","method":"notifications/cancelled",)"
               R"("params":{"requestId":1}})");
  EXPECT_FALSE(server_.is_busy());
  std::move(calls_[0].callback).Run(ToolOutput(false, {"late"}));
  EXPECT_THAT(sent_, IsEmpty());
}

TEST_F(McpServerTest, RejectsBrokenMessages) {
  EXPECT_EQ(GetErrorCode(Ask("{")), -32700);
  EXPECT_EQ(GetErrorCode(Ask("\xff\xfe")), -32700);
  EXPECT_EQ(GetErrorCode(Ask(std::string(5000, '['))), -32700);
  EXPECT_EQ(GetErrorCode(Ask("[]")), -32600);
  EXPECT_EQ(GetErrorCode(Ask("3")), -32600);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":1})")), -32600);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":{},"method":"ping"})")), -32600);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":1,"method":"nothing"})")), -32601);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":1,"method":"tools/call"})")), -32602);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":1,"method":"tools/call",)"
                             R"("params":{"name":"other"}})")),
            -32602);
  EXPECT_EQ(GetErrorCode(Ask(R"({"id":1,"method":"tools/call",)"
                             R"("params":{"name":"tabs_list",)"
                             R"("arguments":[]}})")),
            -32602);
  EXPECT_THAT(calls_, IsEmpty());
  EXPECT_FALSE(server_.is_busy());
}

TEST_F(McpServerTest, TellsTheAiAboutWrongArguments) {
  for (const char* const arguments :
       {"{}", R"({"page":1})", R"({"page":"t1","offset":-1})",
        R"({"page":"t1","max_chars":9999999})", R"({"page":"t1","more":1})"}) {
    const base::DictValue answer = Ask(base::StrCat(
        {R"({"id":1,"method":"tools/call","params":{"name":"page_text",)"
         R"("arguments":)",
         arguments, "}}"}));
    EXPECT_EQ(answer.FindBoolByDottedPath("result.isError"), true);
    EXPECT_THAT(*(*answer.FindListByDottedPath("result.content"))[0]
                     .GetDict()
                     .FindString("text"),
                HasSubstr("invalid_arguments"));
  }
  EXPECT_THAT(calls_, IsEmpty());
}

TEST_F(McpServerTest, ChecksEachTypeOfArgument) {
  const auto check = [](std::string_view tool, base::DictValue arguments) {
    return CheckArguments(*FindTool(tool), arguments).value_or("right");
  };
  const auto click = [] {
    return base::DictValue().Set("page", "p1").Set("ref", "e1");
  };
  EXPECT_EQ(check("click", click()), "right");
  EXPECT_EQ(check("click", click().Set("button", "right").Set("double", true)),
            "right");
  EXPECT_THAT(check("click", click().Set("button", "middle")),
              HasSubstr("left, right"));
  EXPECT_THAT(check("click", click().Set("double", "yes")),
              HasSubstr("true or false"));
  EXPECT_THAT(check("click", base::DictValue().Set("page", "p1")),
              HasSubstr("needs ref"));
}

TEST_F(McpServerTest, SendsPictures) {
  server_.Read(
      R"({"id":1,"method":"tools/call","params":{"name":"spaces_list"}})");
  ASSERT_THAT(calls_, SizeIs(1));
  std::move(calls_[0].callback)
      .Run(ToolOutput(false, {"about"}, std::vector<uint8_t>{1, 2, 3}));
  ASSERT_THAT(sent_, SizeIs(1));
  const base::ListValue& content =
      *sent_[0].FindListByDottedPath("result.content");
  ASSERT_THAT(content, SizeIs(2));
  EXPECT_EQ(*content[1].GetDict().FindString("type"), "image");
  EXPECT_EQ(*content[1].GetDict().FindString("data"), "AQID");
  EXPECT_EQ(*content[1].GetDict().FindString("mimeType"), "image/jpeg");
}

TEST_F(McpServerTest, LimitsTheCalls) {
  for (int i = 0; i < 40; ++i) {
    server_.Read(base::StrCat({R"({"id":)", base::NumberToString(i),
                               R"(,"method":"tools/call",)"
                               R"("params":{"name":"spaces_list"}})"}));
  }
  EXPECT_THAT(calls_, SizeIs(32));
  EXPECT_THAT(sent_, SizeIs(8));
}

TEST_F(McpServerTest, KnowsWhetherTheProgramCanAsk) {
  const auto can_ask = [&](std::string_view capabilities) {
    Greet(capabilities);
    CallTool("1");
    const bool can_ask = calls_.back().client.can_ask;
    std::move(calls_.back().callback).Run(ToolOutput());
    return can_ask;
  };
  EXPECT_FALSE(can_ask("{}"));
  EXPECT_TRUE(can_ask(R"({"elicitation":{}})"));
  EXPECT_TRUE(can_ask(R"({"elicitation":{"form":{},"url":{}}})"));
  EXPECT_FALSE(can_ask(R"({"elicitation":{"url":{}}})"));
}

TEST_F(McpServerTest, AsksThePersonDuringACall) {
  Greet(R"({"elicitation":{}})");
  const auto answer = AskPerson("Go there?", "While connected");
  // Nobody expects it yet.
  EXPECT_THAT(sent_, IsEmpty());
  CallTool("1");
  ASSERT_THAT(sent_, SizeIs(1));
  EXPECT_EQ(*sent_[0].FindString("method"), "elicitation/create");
  const base::DictValue& params = *sent_[0].FindDict("params");
  EXPECT_EQ(*params.FindString("message"), "Go there?");
  EXPECT_EQ(*params.FindString("mode"), "form");
  const base::ListValue& options =
      *params.FindListByDottedPath("requestedSchema.properties.answer.oneOf");
  ASSERT_THAT(options, SizeIs(2));
  EXPECT_EQ(*options[1].GetDict().FindString("const"), "session");
  EXPECT_EQ(*options[1].GetDict().FindString("title"), "While connected");
  // More calls don't ask it again.
  CallTool("2");
  EXPECT_THAT(sent_, SizeIs(1));

  const std::string id = *sent_[0].FindString("id");
  server_.Read(R"({"id":"other","result":{"action":"accept"}})");
  EXPECT_FALSE(answer->has_value());
  server_.Read(base::StrCat({R"({"id":")", id,
                             R"(","result":{"action":"accept",)"
                             R"("content":{"answer":"session"}}})"}));
  EXPECT_EQ(*answer, PersonAnswer::kWhileConnected);
  EXPECT_TRUE(server_.is_busy());
  std::move(calls_[0].callback).Run(ToolOutput(false, {"a"}));
  EXPECT_EQ(sent_.back().FindInt("id"), 1);
}

TEST_F(McpServerTest, UnderstandsTheAnswers) {
  Greet(R"({"elicitation":{}})");
  CallTool("1");
  const auto get = [&](const std::string& lasting, std::string_view answer) {
    const auto place = AskPerson("Really?", lasting);
    server_.Read(base::StrCat(
        {R"({"id":")", *sent_.back().FindString("id"), R"(",)", answer, "}"}));
    return place->value();
  };
  EXPECT_EQ(get("", R"("result":{"action":"accept"})"), PersonAnswer::kOnce);
  EXPECT_EQ(get("", R"("result":{"action":"accept","content":)"
                    R"({"answer":"session"}})"),
            PersonAnswer::kOnce);
  EXPECT_EQ(get("Yes", R"("result":{"action":"accept","content":)"
                       R"({"answer":"once"}})"),
            PersonAnswer::kOnce);
  EXPECT_EQ(get("", R"("result":{"action":"decline"})"), PersonAnswer::kNo);
  EXPECT_EQ(get("", R"("result":{"action":"cancel"})"), PersonAnswer::kNone);
  EXPECT_EQ(get("", R"("result":{"action":"whatever"})"), PersonAnswer::kNone);
  EXPECT_EQ(get("", R"("result":3)"), PersonAnswer::kNone);
  EXPECT_EQ(get("", R"("error":{"code":-32601,"message":"No"})"),
            PersonAnswer::kNone);
}

TEST_F(McpServerTest, KnowsTheModeOfTheProgram) {
  int id = 0;
  const auto get = [&](std::string_view meta) {
    CallTool(base::NumberToString(++id), base::StrCat({R"(,"_meta":)", meta}));
    return calls_.back().client.mode;
  };
  EXPECT_EQ(
      get(R"({"x-codex-turn-metadata":{"sandbox_mode":"danger-full-access"}})"),
      AgentMode::kFull);
  // It can change in the same conversation.
  EXPECT_EQ(
      get(R"({"x-codex-turn-metadata":{"sandbox_mode":"workspace-write"}})"),
      AgentMode::kBrowse);
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":{"sandbox_mode":"workspace-write",)"
                R"("auto_review_enabled":true}})"),
            AgentMode::kAuto);
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":{"sandbox_mode":"read-only"}})"),
            AgentMode::kSupervised);
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":)"
                R"("{\"sandbox_mode\":\"danger-full-access\"}"})"),
            AgentMode::kFull);
  // One that isn't known yet.
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":{"sandbox_mode":"other"}})"),
            AgentMode::kSupervised);
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":"danger-full-access"})"),
            std::nullopt);
  EXPECT_EQ(get(R"({"x-codex-turn-metadata":3})"), std::nullopt);
  EXPECT_EQ(get("{}"), std::nullopt);
  CallTool("99");
  EXPECT_EQ(calls_.back().client.mode, std::nullopt);
}

TEST_F(McpServerTest, TakesAQuestionAway) {
  Greet(R"({"elicitation":{}})");
  CallTool("1");
  const auto first = AskPerson("One?");
  const std::string id = *sent_.back().FindString("id");
  const auto second = AskPerson("Two?");
  ASSERT_THAT(sent_, SizeIs(3));
  EXPECT_EQ(*sent_[1].FindString("method"), "notifications/cancelled");
  EXPECT_EQ(*sent_[1].FindStringByDottedPath("params.requestId"), id);
  EXPECT_FALSE(sent_[1].contains("id"));
  // The answer to the first one isn't for the second one.
  server_.Read(
      base::StrCat({R"({"id":")", id, R"(","result":{"action":"accept"}})"}));
  EXPECT_FALSE(first->has_value());
  EXPECT_FALSE(second->has_value());
  server_.Forget();
  EXPECT_THAT(sent_, SizeIs(4));
  server_.Forget();
  EXPECT_THAT(sent_, SizeIs(4));
}

class ModernMcpServerTest : public McpServerTest {
 protected:
  // The answer of a call that asks for something. Returns what it needs to go
  // on.
  std::string GetState() {
    const base::DictValue& result = *sent_.back().FindDict("result");
    EXPECT_EQ(*result.FindString("resultType"), "input_required");
    EXPECT_EQ(*result.FindStringByDottedPath("inputRequests.munkin.method"),
              "elicitation/create");
    return *result.FindString("requestState");
  }

  static std::string Resume(std::string_view state, std::string_view response) {
    return base::StrCat({kAsker, R"(,"requestState":")", state,
                         R"(","inputResponses":{"munkin":)", response, "}"});
  }

  static constexpr char kAsker[] =
      R"(,"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28",)"
      R"("io.modelcontextprotocol/clientCapabilities":{"elicitation":{}}})";
};

TEST_F(ModernMcpServerTest, AsksWithTheAnswerOfACall) {
  CallTool("1", kAsker);
  EXPECT_TRUE(calls_[0].client.can_ask);
  const auto answer = AskPerson("Go there?", "While connected");
  ASSERT_THAT(sent_, SizeIs(1));
  EXPECT_EQ(sent_[0].FindInt("id"), 1);
  const std::string state = GetState();
  EXPECT_FALSE(server_.is_busy());

  CallTool("2", Resume(state, R"({"action":"accept","content":)"
                              R"({"answer":"session"}})"));
  EXPECT_EQ(*answer, PersonAnswer::kWhileConnected);
  // The tool hasn't been called again.
  EXPECT_THAT(calls_, SizeIs(1));
  EXPECT_THAT(sent_, SizeIs(1));
  std::move(calls_[0].callback).Run(ToolOutput(false, {"a"}));
  ASSERT_THAT(sent_, SizeIs(2));
  EXPECT_EQ(sent_[1].FindInt("id"), 2);
  EXPECT_EQ(*sent_[1].FindStringByDottedPath("result.resultType"), "complete");

  // The state is only for once.
  CallTool("3", Resume(state, R"({"action":"accept"})"));
  EXPECT_EQ(GetErrorCode(sent_.back()), -32602);
  EXPECT_THAT(calls_, SizeIs(1));
}

TEST_F(ModernMcpServerTest, KeepsWhatTheToolGivesInTheMeantime) {
  CallTool("1", kAsker);
  const auto answer = AskPerson("Go there?");
  const std::string state = GetState();
  // The person answers in the browser.
  server_.Forget();
  std::move(calls_[0].callback).Run(ToolOutput(false, {"a"}));
  EXPECT_THAT(sent_, SizeIs(1));
  CallTool("2", Resume(state, R"({"action":"decline"})"));
  EXPECT_FALSE(answer->has_value());
  ASSERT_THAT(sent_, SizeIs(2));
  EXPECT_EQ(sent_[1].FindInt("id"), 2);
  EXPECT_FALSE(server_.is_busy());
}

TEST_F(ModernMcpServerTest, OnlyTheSameCallGoesOn) {
  CallTool("1", kAsker);
  const auto answer = AskPerson("Go there?");
  const std::string state = GetState();
  const std::string yes = R"({"action":"accept"})";
  CallTool("2", Resume("made up", yes));
  EXPECT_EQ(GetErrorCode(sent_.back()), -32602);
  CallTool("3", Resume("", yes));
  EXPECT_EQ(GetErrorCode(sent_.back()), -32602);
  CallTool("4", base::StrCat({R"(,"arguments":{"a":1})", Resume(state, yes)}));
  EXPECT_EQ(GetErrorCode(sent_.back()), -32602);
  EXPECT_FALSE(answer->has_value());
  EXPECT_THAT(calls_, SizeIs(1));
  CallTool("5", Resume(state, yes));
  EXPECT_EQ(*answer, PersonAnswer::kOnce);
}

TEST_F(ModernMcpServerTest, DoesNotAskAProgramThatCannot) {
  CallTool("1", base::StrCat({",", kMeta}));
  AskPerson("Go there?");
  EXPECT_THAT(sent_, IsEmpty());
}

TEST(LineReaderTest, SplitsLines) {
  std::vector<std::string> lines;
  int too_long = 0;
  LineReader reader(base::BindLambdaForTesting([&](std::string line) {
                      lines.push_back(std::move(line));
                    }),
                    base::BindLambdaForTesting([&] { ++too_long; }));
  reader.Add("on");
  EXPECT_THAT(lines, IsEmpty());
  reader.Add("e\ntwo\n\nthr");
  EXPECT_THAT(lines, ElementsAre("one", "two", ""));
  reader.Add("ee\n");
  EXPECT_THAT(lines, SizeIs(4));

  // A huge line is skipped, and the next one is fine.
  lines.clear();
  for (int i = 0; i < 6; ++i) {
    reader.Add(std::string(1024 * 1024, 'a'));
  }
  reader.Add("a\nafter\n");
  EXPECT_EQ(too_long, 1);
  EXPECT_THAT(lines, ElementsAre("after"));
}

}  // namespace
}  // namespace munkin
