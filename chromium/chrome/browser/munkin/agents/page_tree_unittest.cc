// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/page_tree.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/memory/raw_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/munkin/agents/sensitive_actions.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"
#include "testing/gmock/include/gmock/gmock.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace munkin {

namespace {

namespace pb = optimization_guide::proto;

using ::testing::AllOf;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using ::testing::Not;
using ::testing::SizeIs;

constexpr std::string_view kPage = "page";
constexpr std::string_view kFrame = "frame";

class PageTreeTest : public testing::Test {
 protected:
  PageTreeTest() { Reset(); }

  void Reset() {
    root_ = nullptr;
    content_.Clear();
    content_.mutable_main_frame_data()
        ->mutable_document_identifier()
        ->set_serialized_token(std::string(kPage));
    root_ = content_.mutable_root_node();
    root_->mutable_content_attributes()->set_attribute_type(
        pb::CONTENT_ATTRIBUTE_ROOT);
  }

  static pb::ContentNode* Add(pb::ContentNode* parent,
                              pb::ContentAttributeType type,
                              int id = 0) {
    pb::ContentNode* const node = parent->add_children_nodes();
    pb::ContentAttributes* const attributes =
        node->mutable_content_attributes();
    attributes->set_attribute_type(type);
    attributes->set_common_ancestor_dom_node_id(id);
    SetInView(node, true);
    return node;
  }

  static void SetInView(pb::ContentNode* node, bool is_in_view) {
    pb::BoundingRect* const box = node->mutable_content_attributes()
                                      ->mutable_geometry()
                                      ->mutable_visible_bounding_box();
    box->set_x(10);
    box->set_y(20);
    box->set_width(is_in_view ? 100 : 0);
    box->set_height(is_in_view ? 30 : 0);
  }

  static pb::ContentNode* AddText(pb::ContentNode* parent,
                                  std::string_view text) {
    pb::ContentNode* const node = Add(parent, pb::CONTENT_ATTRIBUTE_TEXT);
    node->mutable_content_attributes()->mutable_text_data()->set_text_content(
        std::string(text));
    return node;
  }

  static pb::ContentNode* AddButton(pb::ContentNode* parent,
                                    int id,
                                    std::string_view text) {
    pb::ContentNode* const node =
        Add(parent, pb::CONTENT_ATTRIBUTE_FORM_CONTROL, id);
    GetControl(node)->set_form_control_type(
        pb::FORM_CONTROL_TYPE_BUTTON_BUTTON);
    AddText(node, text);
    return node;
  }

  static pb::ContentNode* AddField(pb::ContentNode* parent,
                                   int id,
                                   pb::FormControlType type,
                                   std::string_view value) {
    pb::ContentNode* const node =
        Add(parent, pb::CONTENT_ATTRIBUTE_FORM_CONTROL, id);
    GetControl(node)->set_form_control_type(type);
    GetControl(node)->set_field_value(std::string(value));
    return node;
  }

  static pb::FormControlData* GetControl(pb::ContentNode* node) {
    return node->mutable_content_attributes()->mutable_form_control_data();
  }

  // Returns what the frame has.
  pb::ContentNode* AddFrame() {
    pb::ContentNode* const node = Add(root_, pb::CONTENT_ATTRIBUTE_IFRAME, 90);
    node->mutable_content_attributes()
        ->mutable_iframe_data()
        ->mutable_frame_data()
        ->mutable_document_identifier()
        ->set_serialized_token(std::string(kFrame));
    return Add(node, pb::CONTENT_ATTRIBUTE_ROOT);
  }

  PageTree MakeTree() { return PageTree(content_, documents_, refs_); }

  std::string Describe(const PageTextOptions& options = {}) {
    return MakeTree().Describe(options, refs_).value_or("nothing");
  }

  pb::AnnotatedPageContent content_;
  raw_ptr<pb::ContentNode> root_ = nullptr;
  PageDocuments documents_ = {{std::string(kPage), {"one.test", true}},
                              {std::string(kFrame), {"two.test", false}}};
  PageRefs refs_;
};

TEST_F(PageTreeTest, DescribesWhatCanBeUsed) {
  pb::ContentNode* const heading = Add(root_, pb::CONTENT_ATTRIBUTE_HEADING);
  AddText(heading, "Your cart");
  AddButton(root_, 5, "Remove");
  pb::ContentNode* const field =
      AddField(root_, 6, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "ABC");
  field->mutable_content_attributes()->set_label("Code");
  EXPECT_EQ(Describe(),
            "- heading \"Your cart\"\n"
            "- button \"Remove\" [ref=e1]\n"
            "- textbox \"Code\" [ref=e2] value=\"ABC\"\n");
}

TEST_F(PageTreeTest, NamesFieldsByTheirLabels) {
  pb::ContentNode* const label = Add(root_, pb::CONTENT_ATTRIBUTE_CONTAINER);
  label->mutable_content_attributes()->set_label_for_dom_node_id(7);
  AddText(label, "Surname");
  AddField(root_, 7, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "");
  // Only once.
  EXPECT_EQ(Describe(), "- textbox \"Surname\" [ref=e1]\n");
}

TEST_F(PageTreeTest, NeverHasSecrets) {
  pb::ContentNode* const password =
      AddField(root_, 5, pb::FORM_CONTROL_TYPE_INPUT_PASSWORD, "hunter2");
  password->mutable_content_attributes()->set_label("Password");
  // One that the page shows now.
  AddField(root_, 6, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "hunter3")
      ->mutable_content_attributes()
      ->set_redaction_decision(
          pb::REDACTION_DECISION_REDACTED_HAS_BEEN_PASSWORD);
  GetControl(AddField(root_, 7, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "4111"))
      ->add_coarse_autofill_field_type(
          pb::COARSE_AUTOFILL_FIELD_TYPE_CREDIT_CARD);
  const std::string text = Describe({.is_full = true});
  EXPECT_THAT(text, AllOf(HasSubstr("\"Password\""), Not(HasSubstr("hunter")),
                          Not(HasSubstr("4111"))));
  const PageTree tree = MakeTree();
  for (const int ref : {1, 2, 3}) {
    ASSERT_TRUE(tree.Find(ref));
    EXPECT_TRUE(tree.Find(ref)->is_secret);
  }
  EXPECT_FALSE(tree.HasText("hunter"));
}

TEST_F(PageTreeTest, HidesTheFramesThatAreNotAllowed) {
  AddText(root_, "Outside");
  AddText(AddFrame(), "Inside");
  EXPECT_THAT(Describe(), AllOf(HasSubstr("Outside"), HasSubstr("two.test"),
                                Not(HasSubstr("Inside"))));
  PageTree tree = MakeTree();
  EXPECT_FALSE(tree.HasText("inside"));
  EXPECT_THAT(tree.hidden_bounds(), SizeIs(1));

  documents_[std::string(kFrame)].is_allowed = true;
  EXPECT_THAT(Describe(), HasSubstr("Inside"));
  tree = MakeTree();
  EXPECT_TRUE(tree.HasText("inside"));
  EXPECT_THAT(tree.hidden_bounds(), IsEmpty());
}

TEST_F(PageTreeTest, ShowsNothingOfAnUnknownPage) {
  documents_.erase(std::string(kPage));
  AddText(root_, "Secret");
  EXPECT_THAT(Describe(), Not(HasSubstr("Secret")));
}

TEST_F(PageTreeTest, KeepsTheRefs) {
  AddButton(root_, 5, "One");
  AddButton(root_, 6, "Two");
  EXPECT_THAT(Describe(), HasSubstr("\"Two\" [ref=e2]"));
  Reset();
  AddButton(root_, 7, "New");
  AddButton(root_, 6, "Two");
  EXPECT_EQ(Describe(),
            "- button \"New\" [ref=e3]\n"
            "- button \"Two\" [ref=e2]\n");
  EXPECT_FALSE(MakeTree().Find(1));
}

TEST_F(PageTreeTest, KnowsWhenAnElementIsSomethingElse) {
  AddButton(root_, 5, "Cancel");
  Describe();
  EXPECT_EQ(refs_.GetLabel(1), "button \"Cancel\"");
  Reset();
  AddButton(root_, 5, "Buy");
  const PageTree tree = MakeTree();
  EXPECT_EQ(tree.Find(1)->label, "button \"Buy\"");
  // Until it's described again.
  EXPECT_EQ(refs_.GetLabel(1), "button \"Cancel\"");
}

TEST_F(PageTreeTest, ForgetsTheRefsOfOtherDocuments) {
  AddButton(root_, 5, "One");
  Describe();
  documents_.erase(std::string(kPage));
  MakeTree();
  EXPECT_FALSE(refs_.Find(1));
  // Nothing else takes its number.
  documents_[std::string(kPage)] = {"one.test", true};
  EXPECT_THAT(Describe(), HasSubstr("[ref=e2]"));
}

TEST_F(PageTreeTest, SplitsLongPages) {
  for (int i = 1; i <= 100; ++i) {
    AddButton(root_, i, base::StrCat({"Button ", base::NumberToString(i)}));
  }
  const std::string first = Describe({.max_chars = 500});
  EXPECT_LT(first.size(), 600u);
  EXPECT_THAT(first, HasSubstr("more elements after: use start=e"));
  const std::string second = Describe({.start = 50, .max_chars = 500});
  EXPECT_THAT(second, AllOf(HasSubstr("(49 more elements before"),
                            HasSubstr("\"Button 50\""),
                            Not(HasSubstr("\"Button 49\""))));
  EXPECT_EQ(Describe({.start = 101}), "nothing");
}

TEST_F(PageTreeTest, StartsWithWhatIsInView) {
  SetInView(AddButton(root_, 1, "Above"), false);
  AddButton(root_, 2, "Here");
  EXPECT_EQ(Describe(),
            "(1 more elements before: use start=e1 to see them)\n"
            "- button \"Here\" [ref=e2]\n");
  EXPECT_THAT(Describe({.is_full = true}), HasSubstr("\"Above\""));
}

TEST_F(PageTreeTest, DescribesLists) {
  pb::ContentNode* const list =
      Add(root_, pb::CONTENT_ATTRIBUTE_FORM_CONTROL, 5);
  GetControl(list)->set_form_control_type(pb::FORM_CONTROL_TYPE_SELECT_ONE);
  for (int i = 1; i <= 30; ++i) {
    pb::SelectOption* const option = GetControl(list)->add_select_options();
    option->set_text(base::StrCat({"Option ", base::NumberToString(i)}));
    option->set_is_selected(i == 2);
  }
  EXPECT_THAT(Describe(),
              AllOf(HasSubstr("value=\"Option 2\""), HasSubstr("and 10 more"),
                    Not(HasSubstr("Option 30"))));
  EXPECT_THAT(Describe({.start = 1}), HasSubstr("Option 30"));
}

TEST_F(PageTreeTest, CountsTheChanges) {
  AddButton(root_, 1, "One");
  AddButton(root_, 2, "Two");
  const PageTree before = MakeTree();
  EXPECT_EQ(MakeTree().CountChanges(before), 0);
  AddButton(root_, 3, "Three");
  EXPECT_EQ(MakeTree().CountChanges(before), 1);
  EXPECT_EQ(before.CountChanges(MakeTree()), 1);
}

TEST_F(PageTreeTest, FindsTextInSeveralElements) {
  pb::ContentNode* const line = Add(root_, pb::CONTENT_ATTRIBUTE_PARAGRAPH);
  AddText(line, "Order ");
  AddText(line, "SENT\n");
  const PageTree tree = MakeTree();
  EXPECT_TRUE(tree.HasText("order  sent"));
  EXPECT_FALSE(tree.HasText("cancelled"));
}

TEST_F(PageTreeTest, OffersToAskForFrames) {
  AddText(AddFrame(), "Hidden");
  documents_[std::string(kFrame)].can_ask = true;
  EXPECT_THAT(Describe(), AllOf(HasSubstr("[ref=e1]"), HasSubstr("ask"),
                                Not(HasSubstr("Hidden"))));
  const PageTree tree = MakeTree();
  ASSERT_TRUE(tree.Find(1));
  EXPECT_EQ(tree.Find(1)->site, "two.test");
  EXPECT_FALSE(tree.has_captcha());
}

TEST_F(PageTreeTest, NeverOffersCaptchas) {
  AddText(AddFrame(), "I'm not a robot");
  documents_[std::string(kFrame)].can_ask = true;
  documents_[std::string(kFrame)].is_captcha = true;
  EXPECT_THAT(Describe(), AllOf(HasSubstr("user_help"), Not(HasSubstr("robot")),
                                Not(HasSubstr("[ref="))));
  EXPECT_TRUE(MakeTree().has_captcha());
}

TEST_F(PageTreeTest, KnowsWhatFormsAreFor) {
  pb::ContentNode* const form = Add(root_, pb::CONTENT_ATTRIBUTE_FORM);
  AddField(form, 5, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "");
  GetControl(AddButton(form, 6, "Pay"))
      ->set_form_control_type(pb::FORM_CONTROL_TYPE_BUTTON_SUBMIT);
  AddButton(form, 7, "Help");
  AddButton(root_, 8, "Menu");
  const PageTree tree = MakeTree();
  EXPECT_EQ(tree.FindForm(-1), nullptr);
  const PageForm* const found = tree.FindForm(tree.Find(1)->form);
  ASSERT_TRUE(found);
  EXPECT_THAT(found->buttons, testing::ElementsAre("Pay"));
  EXPECT_FALSE(found->has_card);
  EXPECT_EQ(tree.Find(4)->form, -1);
  EXPECT_EQ(tree.Find(2)->name, "Pay");
  EXPECT_EQ(tree.Find(2)->use, PageElement::Use::kButton);

  EXPECT_TRUE(IsSensitiveToSubmit(tree, *tree.Find(1)));
  EXPECT_FALSE(IsSensitiveToClick(tree, *tree.Find(1)));
  EXPECT_TRUE(IsSensitiveToClick(tree, *tree.Find(2)));
  EXPECT_FALSE(IsSensitiveToClick(tree, *tree.Find(3)));
}

TEST_F(PageTreeTest, KnowsWhatHasTheFocus) {
  AddField(root_, 5, pb::FORM_CONTROL_TYPE_INPUT_TEXT, "");
  AddButton(root_, 6, "Send");
  EXPECT_EQ(MakeTree().FindFocused(), nullptr);
  content_.mutable_page_interaction_info()->set_focused_node_id(6);
  const PageTree tree = MakeTree();
  ASSERT_TRUE(tree.FindFocused());
  EXPECT_EQ(tree.FindFocused()->name, "Send");
}

TEST(PageTreeTextTest, CleansWhatNobodySees) {
  EXPECT_EQ(CleanPageText("  a\n\t b  "), "a b");
  // Letters made to hide text, and marks that change its direction.
  EXPECT_EQ(CleanPageText("a\U000E0069\U000E0067\U000E006Eb"), "ab");
  EXPECT_EQ(CleanPageText("a\u202Eb\u200Bc"), "abc");
  EXPECT_EQ(CleanPageText("Peña ñandú €"), "Peña ñandú €");
}

TEST(PageTreeTextTest, ParsesRefs) {
  EXPECT_EQ(ParsePageRef("e14"), 14);
  for (const std::string_view wrong :
       {"", "e", "14", "e0", "e-1", "e1x", "t1", "e99999999999"}) {
    EXPECT_EQ(ParsePageRef(wrong), std::nullopt);
  }
}

TEST(PageTreeTextTest, SurvivesPagesWithoutAnEnd) {
  pb::AnnotatedPageContent content;
  pb::ContentNode* node = content.mutable_root_node();
  content.mutable_main_frame_data()
      ->mutable_document_identifier()
      ->set_serialized_token("page");
  for (int i = 0; i < 2000; ++i) {
    node = node->add_children_nodes();
    node->mutable_content_attributes()->set_attribute_type(
        pb::CONTENT_ATTRIBUTE_LIST_ITEM);
  }
  PageRefs refs;
  const PageTree tree(content, {{"page", {"one.test", true}}}, refs);
  EXPECT_TRUE(tree.Describe({}, refs));
}

}  // namespace

}  // namespace munkin
