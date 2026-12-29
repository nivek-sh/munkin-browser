// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/ai/agent_protocol.h"

#include <memory>
#include <string>
#include <vector>

#include "base/files/file_path.h"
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
      R"({"id":2,"result":{"data":[{"model":"b","displayName":"B"}],)"
      R"("nextCursor":null}})");
  const std::vector<AgentModel> models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(2));
  EXPECT_EQ("a", models[0].id);
  EXPECT_EQ("b", models[1].id);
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
    R"({"id":"effort","options":[{"value":"default"},{"value":"high"}]}]}})";

TEST(AgentProtocolTest, OpenCode) {
  const auto protocol = Create(AgentProgram::kOpenCode, "a/y", "high");
  protocol->Start(/*only_models=*/false);
  protocol->TakeLines();
  protocol->Ask("Hi");
  protocol->Read(kSession);
  EXPECT_EQ("s1", protocol->conversation());
  const std::vector<AgentModel> models = protocol->TakeModels();
  ASSERT_THAT(models, SizeIs(3));
  EXPECT_EQ("", models[0].id);
  EXPECT_EQ("X", models[0].name);
  EXPECT_THAT(models[1].efforts, ElementsAre("high"));
  EXPECT_THAT(models[2].efforts, IsEmpty());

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
                       R"({"id":5,"result":{"stopReason":"end_turn"}})"}));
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

TEST(AgentProtocolTest, ParsesTheListOfModels) {
  const std::vector<AgentModel> models =
      ParseModelList({"Models:", "gemini-4-pro-high\tGemini 4 Pro (High)",
                      "gemini-4-pro-low\tGemini 4 Pro (Low)",
                      "gemini-4-pro-medium\tGemini 4 Pro (Medium)",
                      "other-1\tOther 1", "--bad\tBad"});
  ASSERT_THAT(models, SizeIs(2));
  EXPECT_EQ("gemini-4-pro", models[0].id);
  EXPECT_EQ("Gemini 4 Pro", models[0].name);
  EXPECT_THAT(models[0].efforts, ElementsAre("low", "medium", "high"));
  EXPECT_EQ("medium", models[0].default_effort);
  EXPECT_EQ("other-1", models[1].id);
  EXPECT_THAT(models[1].efforts, IsEmpty());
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
