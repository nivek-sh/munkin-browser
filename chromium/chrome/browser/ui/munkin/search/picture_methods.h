// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_METHODS_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_METHODS_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "chrome/browser/ui/munkin/search/picture_engines.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/layout/box_layout_view.h"

class BrowserWindowInterface;

namespace munkin {

class ActionRow;

// What can be done with a picture and what has been typed about it, in place of
// the suggestions: to send it to one of the search engines that take them, or
// to ask the AI. The person chooses each time, and the last one is the first
// the next time.
class PictureMethods : public views::BoxLayoutView {
  METADATA_HEADER(PictureMethods, views::BoxLayoutView)

 public:
  class Delegate {
   public:
    // These may delete the view.
    virtual void SearchPicture(const PictureEngine& engine) = 0;
    virtual void AskAboutPicture() = 0;
    // Searches only the text, with the default engine.
    virtual void SearchText() = 0;

   protected:
    virtual ~Delegate() = default;
  };

  PictureMethods(BrowserWindowInterface* browser, Delegate* delegate);
  PictureMethods(const PictureMethods&) = delete;
  PictureMethods& operator=(const PictureMethods&) = delete;
  ~PictureMethods() override;

  // Whether something has been typed. What the rows say depends on it.
  void SetHasText(bool has_text);
  // Selects the next one, or the previous one if `offset` is -1.
  void MoveSelection(int offset);
  // What Enter does.
  void ChooseSelected();
  // Returns whether there's an AI to ask.
  bool ChooseAi();

 private:
  struct Method {
    enum class Kind { kEngine, kAi, kText };
    Kind kind;
    // The one of `engines_`, if it's of an engine.
    size_t engine = 0;
  };

  void Build();
  void Choose(size_t index);

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<Delegate> delegate_;
  const std::vector<PictureEngine> engines_;
  std::vector<Method> methods_;
  std::vector<raw_ptr<ActionRow>> rows_;
  size_t selected_ = 0;
  bool has_text_ = false;
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_METHODS_H_
