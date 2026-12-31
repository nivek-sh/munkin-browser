// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/page_tree.h"

#include <algorithm>
#include <set>

#include "base/containers/adapters.h"
#include "base/i18n/case_conversion.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "components/optimization_guide/proto/features/common_quality_data.pb.h"
#include "third_party/icu/source/common/unicode/uchar.h"
#include "url/gurl.h"

namespace munkin {

namespace {

namespace pb = optimization_guide::proto;

// Longer names say little about an element, so its parts go apart.
constexpr size_t kMaxNameSize = 200;
constexpr size_t kMaxShortTextSize = 300;
constexpr size_t kMaxValueSize = 300;
constexpr size_t kMaxOptions = 20;
// Pages can nest elements without an end.
constexpr int kMaxDepth = 400;
constexpr int kMaxIndent = 20;

constexpr std::string_view kText = "text";
constexpr std::string_view kCell = "cell";

bool Contains(const auto& values, int value) {
  return std::ranges::contains(values, value);
}

std::string Quote(std::string_view text) {
  std::string escaped;
  base::ReplaceChars(text, "\\", "\\\\", &escaped);
  base::ReplaceChars(escaped, "\"", "\\\"", &escaped);
  return base::StrCat({"\"", escaped, "\""});
}

std::string Shorten(const std::string& text, size_t size) {
  return text.size() <= size
             ? text
             : base::StrCat({base::TruncateUTF8ToByteSize(text, size), "…"});
}

gfx::Rect ToRect(const pb::BoundingRect& rect) {
  return gfx::Rect(rect.x(), rect.y(), rect.width(), rect.height());
}

bool IsSecret(const pb::ContentAttributes& attributes) {
  return attributes.redaction_decision() !=
             pb::REDACTION_DECISION_NO_REDACTION_NECESSARY ||
         attributes.form_control_data().form_control_type() ==
             pb::FORM_CONTROL_TYPE_INPUT_PASSWORD ||
         std::ranges::any_of(
             attributes.form_control_data().coarse_autofill_field_type(),
             [](int type) {
               return type == pb::COARSE_AUTOFILL_FIELD_TYPE_CREDIT_CARD ||
                      type == pb::COARSE_AUTOFILL_FIELD_TYPE_OTP;
             });
}

// Returns the role that the page gives to an element, or nothing if it doesn't
// say much.
std::string GetAriaRole(const pb::ContentAttributes& attributes) {
  if (!attributes.has_aria_role()) {
    return std::string();
  }
  constexpr std::string_view kPrefix = "AX_ROLE_";
  std::string role =
      base::ToLowerASCII(pb::AXRole_Name(attributes.aria_role()));
  if (role.size() <= kPrefix.size()) {
    return std::string();
  }
  role.erase(0, kPrefix.size());
  base::ReplaceChars(role, "_", "", &role);
  static constexpr auto kUseful = std::to_array<std::string_view>(
      {"alert",      "alertdialog",  "button",           "checkbox",
       "combobox",   "dialog",       "gridcell",         "link",
       "listbox",    "menuitem",     "menuitemcheckbox", "menuitemradio",
       "option",     "radio",        "searchbox",        "slider",
       "spinbutton", "status",       "switch",           "tab",
       "textbox",    "togglebutton", "treeitem"});
  return std::ranges::contains(kUseful, role) ? role : std::string();
}

// Whether it's a secret that isn't a password: the number of a card, or a code
// that a bank asks for.
bool IsForCard(const pb::ContentAttributes& attributes) {
  return IsSecret(attributes) &&
         attributes.form_control_data().form_control_type() !=
             pb::FORM_CONTROL_TYPE_INPUT_PASSWORD;
}

bool SendsForm(pb::FormControlType type) {
  return type == pb::FORM_CONTROL_TYPE_BUTTON_SUBMIT ||
         type == pb::FORM_CONTROL_TYPE_INPUT_SUBMIT ||
         type == pb::FORM_CONTROL_TYPE_INPUT_IMAGE;
}

PageElement::Use GetUse(std::string_view role) {
  using Use = PageElement::Use;
  if (role == "link") {
    return Use::kLink;
  }
  static constexpr auto kButtons =
      std::to_array<std::string_view>({"button", "menuitem", "togglebutton"});
  static constexpr auto kFields = std::to_array<std::string_view>(
      {"textbox", "searchbox", "combobox", "listbox", "checkbox", "radio",
       "slider", "spinbutton", "file", "option", "switch", "tab"});
  return std::ranges::contains(kButtons, role)  ? Use::kButton
         : std::ranges::contains(kFields, role) ? Use::kField
                                                : Use::kOther;
}

struct Control {
  std::string_view role;
  // Whether what it has inside is its name, and not its value.
  bool is_named_inside = false;
  // Whether it has a value to show.
  bool has_value = false;
};

Control GetControl(pb::FormControlType type) {
  switch (type) {
    case pb::FORM_CONTROL_TYPE_INPUT_CHECKBOX:
      return {"checkbox"};
    case pb::FORM_CONTROL_TYPE_INPUT_RADIO:
      return {"radio"};
    case pb::FORM_CONTROL_TYPE_SELECT_ONE:
      return {"combobox"};
    case pb::FORM_CONTROL_TYPE_SELECT_MULTIPLE:
      return {"listbox"};
    case pb::FORM_CONTROL_TYPE_BUTTON_BUTTON:
    case pb::FORM_CONTROL_TYPE_BUTTON_SUBMIT:
    case pb::FORM_CONTROL_TYPE_BUTTON_RESET:
    case pb::FORM_CONTROL_TYPE_BUTTON_POPOVER:
      return {"button", /*is_named_inside=*/true};
    case pb::FORM_CONTROL_TYPE_INPUT_BUTTON:
    case pb::FORM_CONTROL_TYPE_INPUT_IMAGE:
    case pb::FORM_CONTROL_TYPE_INPUT_RESET:
    case pb::FORM_CONTROL_TYPE_INPUT_SUBMIT:
      return {"button", /*is_named_inside=*/true, /*has_value=*/true};
    case pb::FORM_CONTROL_TYPE_INPUT_FILE:
      return {"file"};
    case pb::FORM_CONTROL_TYPE_INPUT_RANGE:
      return {"slider", false, /*has_value=*/true};
    case pb::FORM_CONTROL_TYPE_INPUT_SEARCH:
      return {"searchbox", false, /*has_value=*/true};
    case pb::FORM_CONTROL_TYPE_CONTENT_EDITABLE:
      return {"textbox"};
    case pb::FORM_CONTROL_TYPE_OUTPUT:
    case pb::FORM_CONTROL_TYPE_FIELDSET:
    case pb::FORM_CONTROL_TYPE_INPUT_HIDDEN:
      return {};
    default:
      return {"textbox", false, /*has_value=*/true};
  }
}

// Returns the ways to use something that isn't a control or a link.
bool HasOwnUse(const pb::ContentAttributes& attributes) {
  const auto& reasons = attributes.interaction_info().clickability_reasons();
  return Contains(reasons, pb::CLICKABILITY_REASON_CLICKABLE_CONTROL) ||
         Contains(reasons, pb::CLICKABILITY_REASON_CLICK_HANDLER) ||
         Contains(reasons, pb::CLICKABILITY_REASON_MOUSE_CLICK) ||
         Contains(reasons, pb::CLICKABILITY_REASON_EDITABLE) ||
         Contains(reasons, pb::CLICKABILITY_REASON_ARIA_ROLE) ||
         Contains(reasons, pb::CLICKABILITY_REASON_ARIA_HAS_POPUP);
}

bool IsInlineText(const pb::ContentNode& node) {
  return node.content_attributes().attribute_type() ==
         pb::CONTENT_ATTRIBUTE_TEXT;
}

// Returns all the text in `node`, as it's read.
void AppendText(const pb::ContentNode& node, int depth, std::string* text) {
  const pb::ContentAttributes& attributes = node.content_attributes();
  if (depth > kMaxDepth || IsSecret(attributes) ||
      attributes.attribute_type() == pb::CONTENT_ATTRIBUTE_IFRAME) {
    return;
  }
  if (IsInlineText(node)) {
    text->append(attributes.text_data().text_content());
    return;
  }
  if (attributes.attribute_type() == pb::CONTENT_ATTRIBUTE_FORM_CONTROL &&
      !GetControl(attributes.form_control_data().form_control_type())
           .is_named_inside) {
    return;
  }
  const size_t size = text->size();
  for (const pb::ContentNode& child : node.children_nodes()) {
    AppendText(child, depth + 1, text);
  }
  if (text->size() == size) {
    // What it says for the ones that can't see it, like an icon.
    base::StrAppend(text, {" ", attributes.label(),
                           attributes.label().empty()
                               ? attributes.image_data().image_caption()
                               : std::string()});
  }
  text->append(" ");
}

std::string GetText(const pb::ContentNode& node) {
  std::string text;
  AppendText(node, 0, &text);
  return CleanPageText(text);
}

std::string_view GetGroupRole(const pb::ContentAttributes& attributes) {
  switch (attributes.attribute_type()) {
    case pb::CONTENT_ATTRIBUTE_FORM:
      return "form";
    case pb::CONTENT_ATTRIBUTE_LIST_ITEM:
      return "listitem";
    case pb::CONTENT_ATTRIBUTE_TABLE:
      return "table";
    case pb::CONTENT_ATTRIBUTE_TABLE_ROW:
      return "row";
    case pb::CONTENT_ATTRIBUTE_TABLE_CELL:
      return kCell;
    case pb::CONTENT_ATTRIBUTE_DIALOG_MODAL:
    case pb::CONTENT_ATTRIBUTE_DIALOG_MODELESS:
      return "dialog";
    default:
      break;
  }
  for (const int role : attributes.annotated_roles()) {
    switch (role) {
      case pb::ANNOTATED_ROLE_HEADER:
        return "banner";
      case pb::ANNOTATED_ROLE_NAV:
        return "navigation";
      case pb::ANNOTATED_ROLE_SEARCH:
        return "search";
      case pb::ANNOTATED_ROLE_MAIN:
        return "main";
      case pb::ANNOTATED_ROLE_ARTICLE:
        return "article";
      case pb::ANNOTATED_ROLE_ASIDE:
        return "complementary";
      case pb::ANNOTATED_ROLE_FOOTER:
        return "contentinfo";
      default:
        break;
    }
  }
  return {};
}

}  // namespace

PageRefs::PageRefs() = default;
PageRefs::~PageRefs() = default;

int PageRefs::GetOrAdd(const PageNode& node) {
  const auto [it, is_new] = refs_.try_emplace(node, last_ref_ + 1);
  if (is_new) {
    ++last_ref_;
    entries_[last_ref_].node = node;
  }
  return it->second;
}

const PageNode* PageRefs::Find(int ref) const {
  const auto it = entries_.find(ref);
  return it == entries_.end() ? nullptr : &it->second.node;
}

const std::string& PageRefs::GetLabel(int ref) const {
  static const std::string kNone;
  const auto it = entries_.find(ref);
  return it == entries_.end() ? kNone : it->second.label;
}

void PageRefs::SetLabel(int ref, const std::string& label) {
  if (const auto it = entries_.find(ref); it != entries_.end()) {
    it->second.label = label;
  }
}

void PageRefs::KeepOnly(const PageDocuments& documents) {
  std::erase_if(refs_, [&](const auto& entry) {
    if (documents.contains(entry.first.document)) {
      return false;
    }
    entries_.erase(entry.second);
    return true;
  });
}

std::optional<int> ParsePageRef(std::string_view ref) {
  int number = 0;
  return ref.starts_with('e') && base::StringToInt(ref.substr(1), &number) &&
                 number > 0
             ? std::make_optional(number)
             : std::nullopt;
}

std::string FormatPageRef(int ref) {
  return base::StrCat({"e", base::NumberToString(ref)});
}

// A line of the description, with what goes inside.
struct PageTree::Item {
  std::string role;
  // Its name, or the text itself.
  std::string text;
  // What goes after it, already written.
  std::string state;
  // Only for the ones that say all, or for its options when it's the first one.
  std::string full_state;
  // 0 if it can't be used.
  int ref = 0;
  bool is_in_view = false;
  std::vector<Item> children;
};

struct PageTree::Line {
  int depth = 0;
  int ref = 0;
  bool is_in_view = false;
  // The one with the element that it's in, or -1.
  int parent = -1;
  std::string text;
  raw_ptr<const Item> item = nullptr;
};

class PageTree::Builder {
 public:
  Builder(PageTree& tree, const PageDocuments& documents, PageRefs& refs)
      : tree_(tree), documents_(documents), refs_(refs) {}

  void Build(const pb::AnnotatedPageContent& content) {
    FindLabels(content.root_node(),
               content.main_frame_data().document_identifier(), 0);
    const pb::PageInteractionInfo& interaction =
        content.page_interaction_info();
    if (interaction.focused_node_id() > 0) {
      focused_ = {interaction.focused_frame().serialized_token().empty()
                      ? content.main_frame_data()
                            .document_identifier()
                            .serialized_token()
                      : interaction.focused_frame().serialized_token(),
                  interaction.focused_node_id()};
    }
    AddDocument(content.root_node(), content.main_frame_data(), *tree_->root_,
                0);
  }

 private:
  struct Place {
    std::string document;
    // Whether an element above has the text in its name already.
    bool is_named = false;
    bool is_in_control = false;
    // As in PageElement.
    int form = -1;
  };

  void FindLabels(const pb::ContentNode& node,
                  const pb::DocumentIdentifier& document,
                  int depth) {
    if (depth > kMaxDepth) {
      return;
    }
    const pb::ContentAttributes& attributes = node.content_attributes();
    if (attributes.attribute_type() == pb::CONTENT_ATTRIBUTE_FORM_CONTROL) {
      controls_.insert({document.serialized_token(),
                        attributes.common_ancestor_dom_node_id()});
    }
    if (attributes.has_label_for_dom_node_id()) {
      labels_.try_emplace(
          {document.serialized_token(), attributes.label_for_dom_node_id()},
          GetText(node));
    }
    const pb::DocumentIdentifier& inside =
        attributes.has_iframe_data()
            ? attributes.iframe_data().frame_data().document_identifier()
            : document;
    for (const pb::ContentNode& child : node.children_nodes()) {
      FindLabels(child, inside, depth + 1);
    }
  }

  void AddDocument(const pb::ContentNode& root,
                   const pb::FrameData& data,
                   Item& parent,
                   int depth) {
    const std::string& id = data.document_identifier().serialized_token();
    const auto document = documents_->find(id);
    if (document == documents_->end() || !document->second.is_allowed) {
      return;
    }
    base::StrAppend(
        &tree_->text_,
        {base::i18n::FoldCase(base::UTF8ToUTF16(GetText(root))), u" "});
    AddChildren(root, {.document = id}, parent, depth);
  }

  void AddFrame(const pb::ContentNode& node,
                const std::string& parent_document,
                Item& parent,
                int depth) {
    const pb::ContentAttributes& attributes = node.content_attributes();
    const pb::FrameData& data = attributes.iframe_data().frame_data();
    const auto document =
        documents_->find(data.document_identifier().serialized_token());
    const bool is_known = document != documents_->end();
    const std::string site = is_known ? document->second.site : std::string();
    Item frame{.role = "iframe",
               .state = site.empty() ? std::string()
                                     : base::StrCat({" [site=", site, "]"}),
               .is_in_view = IsInView(attributes)};
    if (is_known && document->second.is_allowed) {
      for (const pb::ContentNode& child : node.children_nodes()) {
        AddDocument(child, data, frame, depth);
      }
      if (frame.children.empty()) {
        return;
      }
    } else {
      const gfx::Rect bounds =
          ToRect(attributes.geometry().visible_bounding_box());
      if (is_known && document->second.is_captcha) {
        frame.state +=
            " (it checks that there's a person: only they can do it. Use "
            "user_help)";
        tree_->has_captcha_ |= !bounds.IsEmpty();
      } else if (is_known && document->second.can_ask &&
                 attributes.common_ancestor_dom_node_id() > 0) {
        PageElement element{
            .node = {parent_document, attributes.common_ancestor_dom_node_id()},
            .label = base::StrCat({"iframe ", site}),
            .site = site,
            .bounds = bounds};
        frame.ref = refs_->GetOrAdd(element.node);
        tree_->elements_.insert_or_assign(frame.ref, std::move(element));
        frame.state +=
            " (you can't see what it has yet: click it to ask the person)";
      } else {
        frame.state += " (not allowed: you can't see or use what it has)";
      }
      if (!bounds.IsEmpty()) {
        tree_->hidden_bounds_.push_back(bounds);
      }
    }
    parent.children.push_back(std::move(frame));
  }

  static bool IsInView(const pb::ContentAttributes& attributes) {
    return !ToRect(attributes.geometry().visible_bounding_box()).IsEmpty();
  }

  void AddText(const std::string& text, bool is_in_view, Item& parent) {
    if (std::string clean = CleanPageText(text); !clean.empty()) {
      parent.children.push_back({.role = std::string(kText),
                                 .text = std::move(clean),
                                 .is_in_view = is_in_view});
    }
  }

  // The parts of a sentence go together.
  void AddChildren(const pb::ContentNode& node,
                   const Place& place,
                   Item& parent,
                   int depth) {
    std::string text;
    bool is_in_view = false;
    const auto flush = [&] {
      if (!place.is_named) {
        AddText(text, is_in_view, parent);
      }
      text.clear();
      is_in_view = false;
    };
    for (const pb::ContentNode& child : node.children_nodes()) {
      if (IsInlineText(child)) {
        text += child.content_attributes().text_data().text_content();
        is_in_view |= IsInView(child.content_attributes());
        continue;
      }
      flush();
      Add(child, place, parent, depth + 1);
    }
    flush();
  }

  std::string GetName(const pb::ContentNode& node,
                      const Place& place,
                      bool is_named_inside) {
    const pb::ContentAttributes& attributes = node.content_attributes();
    std::string name = CleanPageText(attributes.label());
    if (name.empty()) {
      const auto label = labels_.find(
          {place.document, attributes.common_ancestor_dom_node_id()});
      name = label == labels_.end() ? std::string() : label->second;
    }
    if (name.empty() && is_named_inside) {
      name = GetText(node);
    }
    return name;
  }

  // Adds something that the agent can use.
  Item& AddElement(const pb::ContentNode& node,
                   const Place& place,
                   std::string role,
                   std::string name,
                   Item& parent) {
    const pb::ContentAttributes& attributes = node.content_attributes();
    const pb::InteractionInfo& interaction = attributes.interaction_info();
    Item item{.role = std::move(role),
              .text = Shorten(name, kMaxNameSize),
              .is_in_view = IsInView(attributes)};
    PageElement element{
        .node = {place.document, attributes.common_ancestor_dom_node_id()},
        .label = item.role,
        .name = name,
        .use = GetUse(item.role),
        .form = place.form,
        .is_secret = IsSecret(attributes),
        .is_disabled = interaction.is_disabled(),
        .bounds = ToRect(attributes.geometry().visible_bounding_box())};
    if (!item.text.empty()) {
      // All of it, and not only what fits.
      base::StrAppend(&element.label, {" ", Quote(name)});
    }
    if (element.is_secret) {
      item.state += " [secret: only the person can fill it]";
    }
    if (interaction.is_disabled()) {
      item.state += " [disabled]";
    }
    const auto& reasons = interaction.clickability_reasons();
    if (Contains(reasons, pb::CLICKABILITY_REASON_ARIA_EXPANDED_TRUE)) {
      item.state += " [expanded]";
    } else if (Contains(reasons, pb::CLICKABILITY_REASON_ARIA_EXPANDED_FALSE)) {
      item.state += " [collapsed]";
    }
    if (element.node.id > 0) {
      item.ref = refs_->GetOrAdd(element.node);
      if (element.node == focused_) {
        tree_->focused_ = item.ref;
      }
      tree_->elements_.insert_or_assign(item.ref, std::move(element));
    }
    parent.children.push_back(std::move(item));
    return parent.children.back();
  }

  void AddControl(const pb::ContentNode& node,
                  const Place& place,
                  const Control& control,
                  Item& parent,
                  int depth) {
    const pb::ContentAttributes& attributes = node.content_attributes();
    const pb::FormControlData& data = attributes.form_control_data();
    const bool is_secret = IsSecret(attributes);
    const std::string value =
        is_secret ? std::string() : CleanPageText(data.field_value());
    std::string role = GetAriaRole(attributes);
    std::string name = GetName(node, place, control.is_named_inside);
    if (control.is_named_inside && control.has_value && name.empty()) {
      name = value;
    }
    const std::string placeholder = CleanPageText(data.placeholder());
    if (name.empty()) {
      name =
          placeholder.empty() ? CleanPageText(data.field_name()) : placeholder;
    }
    if (IsForCard(attributes)) {
      tree_->has_card_ = true;
      if (place.form >= 0) {
        tree_->forms_[place.form].has_card = true;
      }
    }
    if (place.form >= 0 && SendsForm(data.form_control_type())) {
      tree_->forms_[place.form].buttons.push_back(name);
    }
    Item& item =
        AddElement(node, place, role.empty() ? std::string(control.role) : role,
                   std::move(name), parent);
    if (control.role == "checkbox" || control.role == "radio") {
      item.state += data.is_checked() ? " [checked]" : " [not checked]";
    }
    if (data.is_required()) {
      item.state += " [required]";
    }
    if (data.is_readonly()) {
      item.state += " [read only]";
    }
    if (!data.select_options().empty()) {
      AddOptions(data, item);
      return;
    }
    if (control.has_value && !control.is_named_inside && !value.empty()) {
      base::StrAppend(&item.state,
                      {" value=", Quote(Shorten(value, kMaxValueSize))});
    } else if (!placeholder.empty() && placeholder != item.text) {
      base::StrAppend(&item.state, {" placeholder=", Quote(placeholder)});
    }
    if (data.form_control_type() == pb::FORM_CONTROL_TYPE_CONTENT_EDITABLE &&
        !is_secret) {
      AddChildren(node, place, item, depth);
    } else if (control.is_named_inside) {
      AddChildren(node,
                  {.document = place.document,
                   .is_named = true,
                   .is_in_control = true,
                   .form = place.form},
                  item, depth);
    }
  }

  static void AddOptions(const pb::FormControlData& data, Item& item) {
    std::vector<std::string> selected;
    std::vector<std::string> options;
    for (const pb::SelectOption& option : data.select_options()) {
      std::string text = CleanPageText(option.text());
      text = Quote(text.empty() ? CleanPageText(option.value()) : text);
      if (option.is_selected()) {
        selected.push_back(text);
      }
      if (option.is_disabled()) {
        text += " (disabled)";
      }
      options.push_back(std::move(text));
    }
    if (!selected.empty()) {
      base::StrAppend(&item.state,
                      {" value=", base::JoinString(selected, ", ")});
    }
    item.full_state =
        base::StrCat({" options: ", base::JoinString(options, ", ")});
    if (options.size() > kMaxOptions) {
      const size_t rest = options.size() - kMaxOptions;
      options.resize(kMaxOptions);
      base::StrAppend(
          &item.state,
          {" options: ", base::JoinString(options, ", "), " and ",
           base::NumberToString(rest), " more: start from it to see them"});
    } else {
      item.state += std::exchange(item.full_state, std::string());
    }
  }

  void Add(const pb::ContentNode& node,
           const Place& place,
           Item& parent,
           int depth) {
    if (node.content_attributes().attribute_type() ==
            pb::CONTENT_ATTRIBUTE_FORM &&
        place.form < 0) {
      Place inside = place;
      inside.form = static_cast<int>(tree_->forms_.size());
      tree_->forms_.emplace_back();
      Add(node, inside, parent, depth);
      return;
    }
    const pb::ContentAttributes& attributes = node.content_attributes();
    if (depth > kMaxDepth || Contains(attributes.annotated_roles(),
                                      pb::ANNOTATED_ROLE_CONTENT_HIDDEN)) {
      return;
    }
    switch (attributes.attribute_type()) {
      case pb::CONTENT_ATTRIBUTE_IFRAME:
        AddFrame(node, place.document, parent, depth);
        return;
      case pb::CONTENT_ATTRIBUTE_FORM_CONTROL: {
        const Control control =
            GetControl(attributes.form_control_data().form_control_type());
        if (!control.role.empty()) {
          AddControl(node, place, control, parent, depth);
          return;
        }
        break;
      }
      case pb::CONTENT_ATTRIBUTE_ANCHOR: {
        const std::string aria = GetAriaRole(attributes);
        Item& link =
            AddNamed(node, place, aria.empty() ? "link" : aria, parent, depth);
        AddTarget(attributes.anchor_data().url(), place, link);
        return;
      }
      default:
        break;
    }

    if (!place.is_in_control && HasOwnUse(attributes) &&
        !(place.is_named && GetAriaRole(attributes).empty())) {
      std::string role = GetAriaRole(attributes);
      if (role.empty()) {
        role = Contains(attributes.interaction_info().clickability_reasons(),
                        pb::CLICKABILITY_REASON_EDITABLE)
                   ? "textbox"
                   : "clickable";
      }
      AddNamed(node, place, std::move(role), parent, depth);
      return;
    }

    switch (attributes.attribute_type()) {
      case pb::CONTENT_ATTRIBUTE_HEADING:
        AddHeading(node, place, parent, depth);
        return;
      case pb::CONTENT_ATTRIBUTE_IMAGE:
      case pb::CONTENT_ATTRIBUTE_SVG_ROOT:
      case pb::CONTENT_ATTRIBUTE_CANVAS:
      case pb::CONTENT_ATTRIBUTE_VIDEO:
        if (!place.is_named) {
          AddPicture(attributes, parent);
        }
        return;
      default:
        break;
    }

    if (attributes.has_label_for_dom_node_id() &&
        controls_.contains(
            {place.document, attributes.label_for_dom_node_id()})) {
      // The control has it as its name.
      Place inside = place;
      inside.is_named = true;
      AddChildren(node, inside, parent, depth);
      return;
    }

    const std::string aria = GetAriaRole(attributes);
    const std::string group =
        aria.empty() ? std::string(GetGroupRole(attributes)) : aria;
    if (group.empty() || place.is_named) {
      AddChildren(node, place, parent, depth);
      return;
    }
    Item item{.role = group,
              .text = Shorten(CleanPageText(attributes.label()), kMaxNameSize),
              .is_in_view = IsInView(attributes)};
    AddChildren(node, place, item, depth);
    AddGroup(std::move(item), parent);
  }

  // Adds an element that has its name inside. If it's too long to be one, it
  // has no name, and what's inside says what it is.
  Item& AddNamed(const pb::ContentNode& node,
                 const Place& place,
                 std::string role,
                 Item& parent,
                 int depth) {
    std::string name = GetName(node, place, /*is_named_inside=*/true);
    const bool fits = name.size() <= kMaxNameSize;
    if (!fits && role == "clickable") {
      // It's most of the page: it only listens to what happens in it.
      name.clear();
    }
    const size_t position = parent.children.size();
    AddElement(node, place, std::move(role), std::move(name), parent);
    // Its children can move it.
    Item item = std::move(parent.children[position]);
    if (!fits) {
      item.text.clear();
    }
    AddChildren(
        node,
        {.document = place.document, .is_named = fits, .form = place.form},
        item, depth);
    parent.children[position] = std::move(item);
    return parent.children[position];
  }

  void AddTarget(const std::string& url, const Place& place, Item& link) {
    const GURL target(url);
    if (!target.is_valid()) {
      return;
    }
    const auto document = documents_->find(place.document);
    if (target.SchemeIsHTTPOrHTTPS() && document != documents_->end() &&
        target.host() != document->second.site) {
      base::StrAppend(&link.state, {" [to=", target.host(), "]"});
    }
    link.full_state = base::StrCat({" url=", Quote(Shorten(url, 500))});
  }

  void AddHeading(const pb::ContentNode& node,
                  const Place& place,
                  Item& parent,
                  int depth) {
    if (place.is_named) {
      AddChildren(node, place, parent, depth);
      return;
    }
    Item item{.role = "heading",
              .text = GetText(node),
              .is_in_view = IsInView(node.content_attributes())};
    AddChildren(
        node,
        {.document = place.document, .is_named = true, .form = place.form},
        item, depth);
    if (!item.text.empty() || !item.children.empty()) {
      parent.children.push_back(std::move(item));
    }
  }

  void AddPicture(const pb::ContentAttributes& attributes, Item& parent) {
    std::string name = CleanPageText(attributes.label());
    if (name.empty()) {
      name = CleanPageText(attributes.image_data().image_caption());
    }
    const auto type = attributes.attribute_type();
    if (name.empty() && type != pb::CONTENT_ATTRIBUTE_CANVAS &&
        type != pb::CONTENT_ATTRIBUTE_VIDEO) {
      return;
    }
    parent.children.push_back(
        {.role = type == pb::CONTENT_ATTRIBUTE_CANVAS  ? "canvas"
                 : type == pb::CONTENT_ATTRIBUTE_VIDEO ? "video"
                                                       : "image",
         .text = Shorten(name, kMaxNameSize),
         .is_in_view = IsInView(attributes)});
  }

  static bool IsOnlyText(const Item& item) {
    return item.children.empty() && !item.ref && item.state.empty() &&
           (item.role == kText || item.role == kCell);
  }

  // The groups with only text are a line.
  static void AddGroup(Item item, Item& parent) {
    if (item.children.empty()) {
      return;
    }
    if (item.text.empty() && std::ranges::all_of(item.children, &IsOnlyText)) {
      std::vector<std::string_view> texts;
      for (const Item& child : item.children) {
        texts.push_back(child.text);
      }
      item.text = base::JoinString(texts, item.role == "row" ? " | " : " ");
      item.children.clear();
    } else if (item.role == kCell) {
      // The row is enough.
      std::ranges::move(item.children, std::back_inserter(parent.children));
      return;
    }
    parent.children.push_back(std::move(item));
  }

  const raw_ref<PageTree> tree_;
  const raw_ref<const PageDocuments> documents_;
  const raw_ref<PageRefs> refs_;
  std::map<PageNode, std::string> labels_;
  std::set<PageNode> controls_;
  // It has no document if nothing has the focus.
  PageNode focused_;
};

PageTree::PageTree(const pb::AnnotatedPageContent& content,
                   const PageDocuments& documents,
                   PageRefs& refs)
    : root_(std::make_unique<Item>()) {
  refs.KeepOnly(documents);
  Builder(*this, documents, refs).Build(content);
}

PageTree::PageTree(PageTree&&) = default;
PageTree& PageTree::operator=(PageTree&&) = default;
PageTree::~PageTree() = default;

// static
std::vector<PageTree::Line> PageTree::GetLines(const Item& root, bool is_full) {
  std::vector<Line> lines;
  const auto add = [&](const auto& self, const Item& item, int depth,
                       int parent) -> void {
    for (const Item& child : item.children) {
      const bool is_text = child.role == kText || child.role == kCell;
      std::string text;
      if (!is_text) {
        text = child.role;
      }
      if (!child.text.empty()) {
        base::StrAppend(
            &text, {is_text ? "" : " ",
                    Quote(is_full ? child.text
                                  : Shorten(child.text, kMaxShortTextSize))});
      }
      if (child.ref) {
        base::StrAppend(&text, {" [ref=", FormatPageRef(child.ref), "]"});
      }
      text += child.state;
      if (is_full) {
        text += child.full_state;
      }
      const int position = lines.size();
      lines.push_back({.depth = depth,
                       .ref = child.ref,
                       .is_in_view = child.is_in_view,
                       .parent = parent,
                       .text = std::move(text),
                       .item = &child});
      self(self, child, depth + 1, position);
    }
  };
  add(add, root, 0, -1);
  return lines;
}

std::optional<std::string> PageTree::Describe(const PageTextOptions& options,
                                              PageRefs& refs) const {
  const std::vector<Line> lines = GetLines(*root_, options.is_full);
  auto first = lines.begin();
  if (options.start) {
    first = std::ranges::find(lines, *options.start, &Line::ref);
    if (first == lines.end()) {
      return std::nullopt;
    }
  } else if (!options.is_full) {
    first = std::ranges::find_if(lines, [](const Line& line) {
      return line.is_in_view && line.item->children.empty();
    });
    if (first == lines.end()) {
      first = lines.begin();
    }
  }

  std::string description;
  const auto write = [&](const Line& line, const std::string& extra) {
    std::string text =
        base::StrCat({std::string(std::min(line.depth, kMaxIndent) * 2, ' '),
                      "- ", line.text, extra, "\n"});
    if (!description.empty() &&
        description.size() + text.size() > options.max_chars) {
      return false;
    }
    if (text.size() > options.max_chars) {
      text = base::StrCat(
          {base::TruncateUTF8ToByteSize(text, options.max_chars), "…\n"});
    }
    description += text;
    if (const PageElement* const element = Find(line.ref)) {
      refs.SetLabel(line.ref, element->label);
    }
    return true;
  };

  // Where it starts is inside of something.
  std::vector<const Line*> above;
  if (first != lines.end()) {
    for (int i = first->parent; i >= 0; i = lines[i].parent) {
      above.push_back(&lines[i]);
    }
  }
  const auto count = [&](auto begin, auto end) {
    return std::ranges::count_if(begin, end, [&](const Line& line) {
      return line.ref && !std::ranges::contains(above, &line);
    });
  };
  const auto say_rest = [](auto elements, auto begin, auto end,
                           std::string_view where) {
    const auto next = std::ranges::find_if(
        begin, end, [](const Line& line) { return line.ref; });
    return elements && next != end
               ? base::StrCat({"(", base::NumberToString(elements),
                               " more elements ", where, ": use start=",
                               FormatPageRef(next->ref), " to see them)\n"})
               : std::string();
  };
  const std::string before =
      say_rest(count(lines.begin(), first), lines.begin(), first, "before");
  for (const Line* const line : base::Reversed(above)) {
    write(*line, std::string());
  }
  auto line = first;
  while (line != lines.end() &&
         write(*line, line == first && options.start && !options.is_full
                          ? line->item->full_state
                          : std::string())) {
    ++line;
  }
  std::string after =
      say_rest(count(line, lines.end()), line, lines.end(), "after");
  if (after.empty() && line != lines.end()) {
    after = "(more text after: use page_text to read it)\n";
  }
  if (lines.empty()) {
    description = "(there's nothing in the page)\n";
  }
  return base::StrCat({before, description, after});
}

const PageElement* PageTree::Find(int ref) const {
  const auto it = elements_.find(ref);
  return it == elements_.end() ? nullptr : &it->second;
}

const PageElement* PageTree::FindFocused() const {
  return Find(focused_);
}

const PageForm* PageTree::FindForm(int form) const {
  return form >= 0 && form < static_cast<int>(forms_.size()) ? &forms_[form]
                                                             : nullptr;
}

bool PageTree::HasText(std::string_view text) const {
  return text_.contains(
      base::i18n::FoldCase(base::UTF8ToUTF16(CleanPageText(text))));
}

int PageTree::CountChanges(const PageTree& other) const {
  std::multiset<std::string> old;
  for (Line& line : GetLines(*other.root_, /*is_full=*/true)) {
    old.insert(std::move(line.text));
  }
  int changes = 0;
  for (const Line& line : GetLines(*root_, /*is_full=*/true)) {
    if (const auto it = old.find(line.text); it != old.end()) {
      old.erase(it);
    } else {
      ++changes;
    }
  }
  // What's gone has changed too, unless something else has taken its place.
  return std::max(changes, static_cast<int>(old.size()));
}

std::string CleanPageText(std::string_view text) {
  const std::u16string wide = base::UTF8ToUTF16(text);
  std::u16string clean;
  clean.reserve(wide.size());
  for (size_t i = 0; i < wide.size(); ++i) {
    base_icu::UChar32 character = 0;
    if (!base::ReadUnicodeCharacter(wide, &i, &character)) {
      continue;
    }
    // Text can hide instructions in characters that nobody sees.
    constexpr base_icu::UChar32 kNonJoiner = 0x200C;
    constexpr base_icu::UChar32 kJoiner = 0x200D;
    const bool is_hidden_selector =
        character >= 0xE0100 && character <= 0xE01EF;
    const bool is_format = u_charType(character) == U_FORMAT_CHAR &&
                           character != kNonJoiner && character != kJoiner;
    if (is_hidden_selector || is_format) {
      continue;
    }
    base::WriteUnicodeCharacter(
        u_charType(character) == U_CONTROL_CHAR ? ' ' : character, &clean);
  }
  return base::UTF16ToUTF8(
      base::CollapseWhitespace(clean, /*trim_sequences_with_line_breaks=*/
                               false));
}

}  // namespace munkin
