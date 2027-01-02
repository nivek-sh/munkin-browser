// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_protocol.h"

#include <memory>
#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/values.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {
namespace {

using testing::ElementsAre;
using testing::HasSubstr;
using testing::IsEmpty;
using testing::Not;
using testing::SizeIs;

using Type = AgentEvent::Type;

std::unique_ptr<AgentProtocol> Create(AgentProgram program,
                                      const std::string& model = "",
                                      const std::string& effort = "") {
  return AgentProtocol::Create({program, model, effort},
                               base::FilePath(FILE_PATH_LITERAL("directory")),
                               "Be brief.");
}

// Returns the text of the events, with the ones that end the answer in
// brackets.
std::string Read(AgentProtocol& protocol,
                 const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) {
    protocol.Read(line);
  }
  for (const AgentEvent& event : protocol.TakeEvents()) {
    switch (event.type) {
      case Type::kText:
        text += event.text;
        break;
      case Type::kDone:
        text += "[done]";
        break;
      case Type::kError:
        text += "[error: " + event.text + "]";
        break;
      case Type::kNotIsolated:
        text += "[not isolated]";
        break;
      case Type::kTool:
        text += "[tool]";
        break;
    }
  }
  return text;
}

TEST(AgentProtocolTest, IgnoresWhatIsNotJson) {
  for (const AgentProgram program : kAgentPrograms) {
    const auto protocol = Create(program);
    protocol->Start(/*only_models=*/false);
    EXPECT_EQ("", Read(*protocol, {"", "Update available", "[1]", "{", "null",
                                   "{\"type\": 3}", "{\"id\": \"a\"}"}));
  }
}

TEST(AgentProtocolTest, Claude) {
  const auto protocol = Create(AgentProgram::kClaude);
  protocol->Start(/*only_models=*/false);
  EXPECT_THAT(protocol->TakeLines(), ElementsAre(HasSubstr("initialize")));
  protocol->Ask("Hi \"there\"\n");
  EXPECT_THAT(protocol->TakeLines(),
              ElementsAre(HasSubstr("Hi \\\"there\\\"\\n")));

  EXPECT_EQ(
      "Hello\n\nthere[done]",
      Read(*protocol,
           {R"({"type":"system","subtype":"init","tools":[],"mcp_servers":[]})",
            R"({"type":"stream_event","event":{"type":"content_block_start"}})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"thinking_delta","thinking":"Hm"}}})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"text_delta","text":"Hel"}}})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"text_delta","text":"lo"}}})",
            R"({"type":"stream_event","event":{"type":"content_block_start"}})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"text_delta","text":"there"}}})",
            R"({"type":"result","subtype":"success","is_error":false})"}));
  EXPECT_EQ("[error: Limit reached]",
            Read(*protocol, {R"({"type":"result","subtype":"success",)"
                             R"("is_error":true,"result":"Limit reached"})"}));
}

TEST(AgentProtocolTest, Pictures) {
  // "AQID" are these three.
  const std::vector<uint8_t> picture = {1, 2, 3};
  const auto claude = Create(AgentProgram::kClaude);
  claude->Start(/*only_models=*/false);
  claude->TakeLines();
  claude->Ask("What is it?", picture);
  EXPECT_THAT(
      claude->TakeLines(),
      ElementsAre(AllOf(HasSubstr("\"data\":\"AQID\""), HasSubstr("image/jpeg"),
                        HasSubstr("What is it?"))));

  const auto codex = Create(AgentProgram::kCodex);
  codex->Start(/*only_models=*/false);
  codex->TakeLines();
  // It waits with the text.
  codex->Ask("What is it?", picture);
  EXPECT_THAT(codex->TakeLines(), IsEmpty());
  codex->Read(
      R"({"id":3,"result":{"isolatedDynamicTools":true,"thread":{"id":"t"}}})");
  EXPECT_THAT(codex->TakeLines(),
              ElementsAre(AllOf(HasSubstr("data:image/jpeg;base64,AQID"),
                                HasSubstr("What is it?"))));

  EXPECT_FALSE(CanSeePictures(AgentProgram::kAntigravity));
}

TEST(AgentProtocolTest, ClaudeWithTools) {
  const auto protocol = Create(AgentProgram::kClaude);
  protocol->Start(/*only_models=*/false);
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"type":"system","subtype":"init",)"
                             R"("tools":["Bash"],"mcp_servers":[]})"}));
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"type":"system","subtype":"init",)"
                             R"("tools":[],"mcp_servers":[{"name":"a"}]})"}));
}

std::unique_ptr<AgentProtocol> CreateTask(AgentProgram program) {
  return AgentProtocol::Create(
      {program, "", ""}, base::FilePath(FILE_PATH_LITERAL("directory")),
      "Be brief.",
      base::ListValue().Append(
          base::DictValue()
              .Set("name", "tabs_list")
              .Set("title", "List tabs")
              .Set("description", "Lists them.")
              .Set("inputSchema", base::DictValue().Set("type", "object"))));
}

TEST(AgentProtocolTest, ClaudeInTasks) {
  const auto protocol = CreateTask(AgentProgram::kClaude);
  protocol->Start(/*only_models=*/false);
  EXPECT_EQ(
      "Let me see[tool]Two.[done]",
      Read(*protocol,
           {R"({"type":"system","subtype":"init",)"
            R"("tools":["mcp__munkin_column__tabs_list"],)"
            R"("mcp_servers":[{"name":"munkin_column"}]})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"text_delta","text":"Let me see"}}})",
            R"({"type":"stream_event","event":{"type":"content_block_start",)"
            R"("content_block":{"type":"tool_use","name":"a"}}})",
            R"({"type":"stream_event","event":{"type":"content_block_start"}})",
            R"({"type":"stream_event","event":{"type":"content_block_delta",)"
            R"("delta":{"type":"text_delta","text":"Two."}}})",
            R"({"type":"result","subtype":"success","is_error":false})"}));
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"type":"system","subtype":"init","tools":)"
                             R"(["mcp__munkin_column__a","Bash"]})"}));
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"type":"system","subtype":"init","tools":[],)"
                             R"("mcp_servers":[{"name":"munkin_column"},)"
                             R"({"name":"munkin"}]})"}));
}

TEST(AgentProtocolTest, CodexInTasks) {
  const auto protocol = CreateTask(AgentProgram::kCodex);
  protocol->Start(/*only_models=*/false);
  const std::vector<std::string> start = protocol->TakeLines();
  ASSERT_THAT(start, SizeIs(4));
  EXPECT_THAT(start[3], HasSubstr(R"("name":"tabs_list")"));
  EXPECT_THAT(start[3], HasSubstr(R"("isolatedDynamicTools":true)"));

  EXPECT_EQ(
      "[tool]",
      Read(*protocol, {R"({"id":3,"result":{"thread":{"id":"t1"},)"
                       R"("isolatedDynamicTools":true}})",
                       R"({"id":7,"method":"item/tool/call","params":)"
                       R"({"tool":"tabs_list","arguments":{"space":"a"}}})"}));
  EXPECT_THAT(protocol->TakeLines(), IsEmpty());
  std::vector<AgentToolCall> calls = protocol->TakeToolCalls();
  ASSERT_THAT(calls, SizeIs(1));
  EXPECT_EQ("tabs_list", calls[0].tool);
  EXPECT_EQ("a", *calls[0].arguments.FindString("space"));
  EXPECT_THAT(protocol->TakeToolCalls(), IsEmpty());

  AgentToolResult result;
  result.texts = {"One tab"};
  result.picture = {1, 2, 3};
  protocol->AnswerTool(calls[0].id, result);
  const std::vector<std::string> answer = protocol->TakeLines();
  ASSERT_THAT(answer, SizeIs(1));
  EXPECT_THAT(answer[0], HasSubstr(R"("id":7)"));
  EXPECT_THAT(answer[0], HasSubstr("One tab"));
  EXPECT_THAT(answer[0], HasSubstr("data:image/jpeg;base64,AQID"));
  EXPECT_THAT(answer[0], HasSubstr(R"("success":true)"));

  // Without tools it's something that Munkin doesn't have.
  const auto conversation = Create(AgentProgram::kCodex);
  conversation->Start(/*only_models=*/false);
  conversation->TakeLines();
  EXPECT_EQ("", Read(*conversation, {R"({"id":7,"method":"item/tool/call",)"
                                     R"("params":{"tool":"tabs_list"}})"}));
  EXPECT_THAT(conversation->TakeToolCalls(), IsEmpty());
  EXPECT_THAT(conversation->TakeLines(),
              ElementsAre(HasSubstr("Not supported")));
}

TEST(AgentProtocolTest, AntigravityInTasks) {
  const auto call = [](const std::string& server) {
    return R"({"event":"step_update","step_update":{"state":"ACTIVE",)"
           R"("step_type":"tool","tool_name":"call_mcp_tool","tool_info":)"
           R"({"parameters":{"ServerName":")" +
           server + R"(","ToolName":"tabs_list"}}}})";
  };
  const auto protocol = CreateTask(AgentProgram::kAntigravity);
  protocol->Start(/*only_models=*/false);
  EXPECT_EQ("[tool]",
            Read(*protocol, {R"({"event":"init","init":{"agent":"munkin",)"
                             R"("permission_mode":"request-review"}})",
                             call("munkin_column")}));
  // One that the settings didn't know about.
  EXPECT_EQ("[not isolated]", Read(*protocol, {call("mail")}));
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"event":"init","init":{"agent":"other"}})"}));
}

TEST(AgentProtocolTest, ClaudeModels) {
  const auto protocol = Create(AgentProgram::kClaude);
  protocol->Start(/*only_models=*/true);
  protocol->Read(
      R"({"type":"control_response","response":{"response":{"models":[)"
      R"({"value":"default","displayName":"Default","resolvedModel":"m-1"},)"
      R"({"value":"sonnet","displayName":"Sonnet",)"
      R"("supportedEffortLevels":["low","high","a b"]},)"
      R"({"value":"--bad","displayName":"Bad"}]}}})");
  std::vector<AgentModel> models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(2));
  EXPECT_EQ("", models[0].id);
  EXPECT_EQ("m-1", models[0].name);
  EXPECT_EQ("sonnet", models[1].id);
  EXPECT_THAT(models[1].efforts, ElementsAre("low", "high"));
  EXPECT_THAT(protocol->TakeModels(), IsEmpty());

  // The model of the program takes its name from the list.
  protocol->Read(
      R"({"type":"control_response","response":{"response":{"models":[)"
      R"({"value":"default","displayName":"Default","resolvedModel":"m-1"},)"
      R"({"value":"big","displayName":"Big 1","resolvedModel":"m-1"},)"
      R"({"value":"old","displayName":"Old","resolvedModel":"m-0"}]}}})");
  models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(3));
  EXPECT_EQ("Big 1", models[0].name);
}

TEST(AgentProtocolTest, Codex) {
  const auto protocol = Create(AgentProgram::kCodex, "gpt-6", "low");
  protocol->Start(/*only_models=*/false);
  EXPECT_THAT(protocol->TakeLines(), SizeIs(4));
  // It waits until there's a thread.
  protocol->Ask("Hi");
  EXPECT_THAT(protocol->TakeLines(), IsEmpty());
  EXPECT_EQ("", Read(*protocol, {R"({"id":3,"result":{"thread":{"id":"t1"},)"
                                 R"("isolatedDynamicTools":true}})"}));
  EXPECT_EQ("t1", protocol->conversation());
  const std::vector<std::string> lines = protocol->TakeLines();
  ASSERT_THAT(lines, SizeIs(1));
  EXPECT_THAT(lines[0], HasSubstr("\"threadId\":\"t1\""));
  EXPECT_THAT(lines[0], HasSubstr("\"effort\":\"low\""));

  EXPECT_EQ("Hello[done]",
            Read(*protocol, {R"({"method":"item/agentMessage/delta",)"
                             R"("params":{"delta":"Hello"}})",
                             R"({"method":"turn/completed",)"
                             R"("params":{"turn":{"status":"completed"}}})"}));
  EXPECT_EQ("[error: No credit]",
            Read(*protocol, {R"({"method":"turn/completed","params":{"turn":)"
                             R"({"status":"failed","error":)"
                             R"({"message":"No credit"}}}})"}));
}

TEST(AgentProtocolTest, CodexReadsAllThePagesOfItsModels) {
  const auto protocol = Create(AgentProgram::kCodex);
  protocol->Start(/*only_models=*/true);
  protocol->TakeLines();
  protocol->Read(
      R"({"id":2,"result":{"data":[{"model":"a","displayName":"A"}],)"
      R"("nextCursor":"next"}})");
  EXPECT_THAT(protocol->TakeModels(), IsEmpty());
  const std::vector<std::string> lines = protocol->TakeLines();
  ASSERT_THAT(lines, SizeIs(1));
  EXPECT_THAT(lines[0], HasSubstr("\"cursor\":\"next\""));
  protocol->Read(
      R"({"id":2,"result":{"data":[{"model":"b","displayName":"B",)"
      R"("defaultReasoningEffort":"high","supportedReasoningEfforts":[)"
      R"({"reasoningEffort":"low"},{"reasoningEffort":"high"}]}],)"
      R"("nextCursor":null}})");
  const std::vector<AgentModel> models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(2));
  EXPECT_EQ("a", models[0].id);
  EXPECT_EQ("b", models[1].id);
  EXPECT_THAT(models[1].efforts, ElementsAre("low", "high"));
  EXPECT_EQ("high", models[1].default_effort);
  EXPECT_TRUE(protocol->is_ready());
}

TEST(AgentProtocolTest, CodexThatIgnoresTheIsolation) {
  const auto protocol = Create(AgentProgram::kCodex);
  protocol->Start(/*only_models=*/false);
  protocol->TakeLines();
  protocol->Ask("Hi");
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"id":3,"result":{"thread":{"id":"t1"}}})"}));
  EXPECT_FALSE(protocol->is_ready());
  EXPECT_THAT(protocol->TakeLines(), IsEmpty());
}

TEST(AgentProtocolTest, RefusesWhatTheProgramAsksFor) {
  for (const AgentProgram program :
       {AgentProgram::kCodex, AgentProgram::kOpenCode}) {
    const auto protocol = Create(program);
    protocol->Start(/*only_models=*/false);
    protocol->TakeLines();
    protocol->Read(
        R"({"id":"x","method":"session/request_permission","params":{}})");
    const std::vector<std::string> lines = protocol->TakeLines();
    ASSERT_THAT(lines, SizeIs(1));
    EXPECT_THAT(lines[0], HasSubstr("\"error\""));
    EXPECT_THAT(lines[0], HasSubstr("\"id\":\"x\""));
    EXPECT_THAT(lines[0], Not(HasSubstr("\"result\"")));
  }
}

constexpr char kSession[] =
    R"({"id":2,"result":{"sessionId":"s1","configOptions":[)"
    R"({"id":"mode","currentValue":"munkin"},)"
    R"({"id":"model","currentValue":"a/x","options":[)"
    R"({"value":"a/x","name":"X"},{"value":"a/y","name":"Y"}]},)"
    R"({"id":"effort","category":"thought_level",)"
    R"("options":[{"value":"default"},{"value":"high"}]}]}})";

TEST(AgentProtocolTest, OpenCode) {
  const auto protocol = Create(AgentProgram::kOpenCode, "a/y", "high");
  protocol->Start(/*only_models=*/false);
  protocol->TakeLines();
  protocol->Ask("Hi");
  protocol->Read(kSession);
  EXPECT_EQ("s1", protocol->conversation());
  // The model first, because the efforts depend on it.
  EXPECT_THAT(protocol->TakeLines(), ElementsAre(HasSubstr("\"a/y\"")));
  protocol->Read(R"({"id":3,"result":{}})");
  EXPECT_THAT(protocol->TakeLines(), ElementsAre(HasSubstr("\"high\"")));
  protocol->Read(R"({"id":4,"result":{}})");
  EXPECT_THAT(protocol->TakeLines(), ElementsAre(HasSubstr("session/prompt")));
  EXPECT_EQ(
      "Hello[done]",
      Read(*protocol, {R"({"method":"session/update","params":{"update":{)"
                       R"("sessionUpdate":"agent_thought_chunk",)"
                       R"("content":{"text":"Hm"}}}})",
                       R"({"method":"session/update","params":{"update":{)"
                       R"("sessionUpdate":"agent_message_chunk",)"
                       R"("content":{"text":"Hello"}}}})",
                       R"({"id":6,"result":{"stopReason":"end_turn"}})"}));
}

TEST(AgentProtocolTest, OpenCodeWithAnotherAgent) {
  const auto protocol = Create(AgentProgram::kOpenCode);
  protocol->Start(/*only_models=*/false);
  protocol->TakeLines();
  protocol->Ask("Hi");
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"id":2,"result":{"sessionId":"s1",)"
                             R"("configOptions":[{"id":"mode",)"
                             R"("currentValue":"build"}]}})"}));
  EXPECT_THAT(protocol->TakeLines(), IsEmpty());
}

TEST(AgentProtocolTest, Antigravity) {
  const auto protocol = Create(AgentProgram::kAntigravity);
  protocol->Start(/*only_models=*/false);
  EXPECT_EQ("Hello[done]",
            Read(*protocol,
                 {R"({"event":"init","conversation_id":"c1","init":)"
                  R"({"agent":"munkin","permission_mode":"strict"}})",
                  R"({"event":"step_update","step_update":)"
                  R"({"step_type":"agent_response","text_delta":"Hello"}})",
                  R"({"event":"result","result":{"status":"SUCCESS"}})"}));
  EXPECT_EQ("c1", protocol->conversation());
  EXPECT_EQ(
      "[not isolated]",
      Read(*protocol, {R"({"event":"init","init":)"
                       R"({"agent":"munkin","permission_mode":"ask"}})"}));
  EXPECT_EQ("[not isolated]",
            Read(*protocol, {R"({"event":"init","init":)"
                             R"({"agent":"x","permission_mode":"strict"}})"}));
}

// What a program that speaks ACP answers after choosing `model`, with the
// options of its efforts.
std::string Chosen(int id,
                   const std::string& model,
                   const std::string& levels) {
  return base::StrCat({R"({"id":)", base::NumberToString(id),
                       R"(,"result":{"sessionId":"s1","configOptions":[)",
                       R"({"id":"model","currentValue":")", model,
                       R"(","options":[)",
                       R"({"value":"a","name":"A"},{"value":"b","name":"B"},)",
                       R"({"value":"c","name":"C"}]})", levels, "]}}"});
}

TEST(AgentProtocolTest, AsksForTheEffortsOfEachModel) {
  const auto protocol = AgentProtocol::CreateForModels(
      AgentProgram::kAntigravity, base::FilePath(), "Be brief.");
  protocol->Start(/*only_models=*/true);
  protocol->TakeLines();
  std::vector<AgentModel> models;
  const auto read = [&](const std::string& line) {
    protocol->Read(line);
    MergeModels(models, protocol->TakeModels());
    return protocol->TakeLines();
  };
  EXPECT_THAT(
      read(Chosen(2, "a",
                  R"(,{"id":"thought_level","category":"thought_level",)"
                  R"("currentValue":"high","options":[{"value":"low"},)"
                  R"({"value":"high"}]})")),
      ElementsAre(HasSubstr(R"("value":"c")")));
  EXPECT_FALSE(protocol->is_ready());
  // This one doesn't have any.
  EXPECT_THAT(read(Chosen(5, "c", "")),
              ElementsAre(HasSubstr(R"("value":"b")")));
  EXPECT_THAT(read(Chosen(5, "b",
                          R"(,{"id":"x","category":"thought_level",)"
                          R"("currentValue":"default","options":[)"
                          R"({"value":"max"},{"value":"default"}]})")),
              IsEmpty());
  EXPECT_TRUE(protocol->is_ready());

  ASSERT_THAT(models, SizeIs(4));
  EXPECT_EQ("", models[0].id);
  EXPECT_EQ("A", models[0].name);
  EXPECT_EQ("high", models[0].default_effort);
  EXPECT_THAT(models[1].efforts, ElementsAre("low", "high"));
  EXPECT_EQ("high", models[1].default_effort);
  EXPECT_THAT(models[2].efforts, ElementsAre("max"));
  EXPECT_EQ("", models[2].default_effort);
  EXPECT_THAT(models[3].efforts, IsEmpty());
}

TEST(AgentProtocolTest, GoesOnIfAModelCantBeChosen) {
  const auto protocol = AgentProtocol::CreateForModels(
      AgentProgram::kAntigravity, base::FilePath(), "Be brief.");
  protocol->Start(/*only_models=*/true);
  protocol->Read(Chosen(2, "a", ""));
  for (int i = 0; i < 3; ++i) {
    EXPECT_FALSE(protocol->is_ready());
    protocol->Read(R"({"id":5,"error":{"message":"No"}})");
  }
  EXPECT_TRUE(protocol->is_ready());
  EXPECT_THAT(protocol->TakeEvents(), IsEmpty());
}

TEST(AgentProtocolTest, OpenCodeModels) {
  const auto protocol = AgentProtocol::CreateForModels(
      AgentProgram::kOpenCode, base::FilePath(), "Be brief.");
  protocol->Start(/*only_models=*/true);
  EXPECT_THAT(protocol->TakeLines(), IsEmpty());
  const std::string list =
      R"({"data":[{"providerID":"p","id":"a","name":"A","variants":[)"
      R"({"id":"low"},{"id":"max"}]},{"providerID":"p","id":"b","name":"B",)"
      R"("variants":[]},{"providerID":"p","id":"c","enabled":false}]})";
  // It's still starting.
  protocol->Read(R"({"data":null})");
  protocol->Read(list);
  EXPECT_THAT(protocol->TakeModels(), IsEmpty());
  EXPECT_FALSE(protocol->is_ready());

  protocol->Read(R"({"data":{"providerID":"p","id":"a"}})");
  protocol->Read(list);
  std::vector<AgentModel> models = protocol->TakeModels();
  EXPECT_TRUE(protocol->is_ready());
  ASSERT_THAT(models, SizeIs(3));
  EXPECT_EQ("", models[0].id);
  EXPECT_EQ("A", models[0].name);
  EXPECT_THAT(models[0].efforts, ElementsAre("low", "max"));
  EXPECT_EQ("p/a", models[1].id);
  EXPECT_THAT(models[1].efforts, ElementsAre("low", "max"));
  EXPECT_EQ("p/b", models[2].id);
  EXPECT_THAT(models[2].efforts, IsEmpty());

  // The same model from two companies.
  protocol->Read(R"({"data":[{"providerID":"p","id":"a","name":"A"},)"
                 R"({"providerID":"q","id":"a","name":"A"}]})");
  models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(3));
  EXPECT_EQ("A (p)", models[1].name);
  EXPECT_EQ("A (q)", models[2].name);
}

TEST(AgentProtocolTest, ModelsAreKept) {
  AgentModel model;
  model.id = "a";
  model.name = "A";
  model.efforts = {"low", "high"};
  model.default_effort = "low";
  AgentModel bad = model;
  bad.id = "--bad";
  const std::vector<AgentModel> models =
      AgentModel::FromList(base::ListValue()
                               .Append(model.ToValue())
                               .Append(bad.ToValue())
                               .Append("other"));
  ASSERT_THAT(models, SizeIs(1));
  EXPECT_EQ("a", models[0].id);
  EXPECT_EQ("A", models[0].name);
  EXPECT_THAT(models[0].efforts, ElementsAre("low", "high"));
  EXPECT_EQ("low", models[0].default_effort);
}

TEST(AgentProtocolTest, MergingKeepsTheEfforts) {
  const auto model = [](const std::string& id,
                        const std::vector<std::string>& efforts) {
    AgentModel model;
    model.id = id;
    model.efforts = efforts;
    return model;
  };
  std::vector<AgentModel> known = {model("", {"low"}), model("a", {"low"}),
                                   model("gone", {})};
  MergeModels(known, {model("a", {}), model("b", {"high"})});
  ASSERT_THAT(known, SizeIs(3));
  EXPECT_EQ("", known[0].id);
  EXPECT_EQ("a", known[1].id);
  EXPECT_THAT(known[1].efforts, ElementsAre("low"));
  EXPECT_THAT(known[2].efforts, ElementsAre("high"));
  MergeModels(known, {});
  EXPECT_THAT(known, SizeIs(3));
}

}  // namespace
}  // namespace munkin
