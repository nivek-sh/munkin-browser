// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_MUNKIN_AGENTS_PAGE_TREE_H_
#define CHROME_BROWSER_MUNKIN_AGENTS_PAGE_TREE_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ui/gfx/geometry/rect.h"

namespace optimization_guide::proto {
class AnnotatedPageContent;
}  // namespace optimization_guide::proto

namespace munkin {

// A document of a page: the page itself, or a frame in it.
struct PageDocument {
  // The host that it's from, which is its owner's if it has none.
  std::string site;
  // Whether the agent can see what it has.
  bool is_allowed = false;
};

// By the id that the description of the page has for each one.
using PageDocuments = std::map<std::string, PageDocument, std::less<>>;

// Where an element is, for the process of the page.
struct PageNode {
  friend auto operator<=>(const PageNode&, const PageNode&) = default;

  // The id of its document.
  std::string document;
  int id = 0;
};

// Something that the agent can use in a page.
struct PageElement {
  PageNode node;
  // What the agent knows it by, like `button "Send"`. If it changes, it isn't
  // what the agent has chosen anymore.
  std::string label;
  // Whether it's for a password, a card or a code. Agents don't touch them.
  bool is_secret = false;
  // From the corner of the page that is in view.
  gfx::Rect bounds;
};

// The numbers that an agent uses for the elements of a page. An element keeps
// its own while it's there, and no other one takes it later.
class PageRefs {
 public:
  PageRefs();
  PageRefs(const PageRefs&) = delete;
  PageRefs& operator=(const PageRefs&) = delete;
  ~PageRefs();

  int GetOrAdd(const PageNode& node);
  // Returns null if there has never been one, or if its document is gone.
  const PageNode* Find(int ref) const;

  // What the agent has been told that it is. It's empty if it hasn't.
  const std::string& GetLabel(int ref) const;
  void SetLabel(int ref, const std::string& label);

  // Forgets the ones of the documents that aren't in `documents`.
  void KeepOnly(const PageDocuments& documents);

 private:
  struct Entry {
    PageNode node;
    std::string label;
  };

  int last_ref_ = 0;
  std::map<int, Entry> entries_;
  std::map<PageNode, int> refs_;
};

// Returns the number in a ref like "e14".
std::optional<int> ParsePageRef(std::string_view ref);
std::string FormatPageRef(int ref);

struct PageTextOptions {
  // Whether to describe all the text, and where the links go.
  bool is_full = false;
  // The element to start from. Otherwise, it's the first one in view, or the
  // beginning if it's full.
  std::optional<int> start;
  size_t max_chars = 10'000;
};

// What a page has, for an agent. It has nothing of the documents that it can't
// see, nor what's in the fields for secrets.
class PageTree {
 public:
  // `refs` gets the elements that it didn't have.
  PageTree(const optimization_guide::proto::AnnotatedPageContent& content,
           const PageDocuments& documents,
           PageRefs& refs);
  PageTree(PageTree&&);
  PageTree& operator=(PageTree&&);
  ~PageTree();

  // Returns the text for the agent, with an element in each line. `refs`
  // remembers how it calls each one. There's no text if there's no element to
  // start from.
  std::optional<std::string> Describe(const PageTextOptions& options,
                                      PageRefs& refs) const;

  // Returns the element, or null if it isn't there anymore.
  const PageElement* Find(int ref) const;

  // Whether the page has `text`, even if it's in several elements, and without
  // looking at the case or the spaces.
  bool HasText(std::string_view text) const;

  // Returns how many lines of the description aren't in the one of `other`.
  int CountChanges(const PageTree& other) const;

  // The parts of the page in view that a picture of it can't have.
  const std::vector<gfx::Rect>& hidden_bounds() const { return hidden_bounds_; }
  void Hide(const std::vector<gfx::Rect>& bounds) {
    hidden_bounds_.insert(hidden_bounds_.end(), bounds.begin(), bounds.end());
  }

 private:
  struct Item;
  class Builder;
  struct Line;

  static std::vector<Line> GetLines(const Item& root, bool is_full);

  std::unique_ptr<Item> root_;
  std::map<int, PageElement> elements_;
  std::vector<gfx::Rect> hidden_bounds_;
  // Of all the page, with its spaces collapsed and in lower case.
  std::u16string text_;
};

// Returns `text` in a line, without what people can't see in it.
std::string CleanPageText(std::string_view text);

}  // namespace munkin

#endif  // CHROME_BROWSER_MUNKIN_AGENTS_PAGE_TREE_H_
