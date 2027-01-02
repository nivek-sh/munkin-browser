// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_QUESTION_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_QUESTION_H_

#include <string>

#include "base/memory/weak_ptr.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"
#include "url/gurl.h"

namespace munkin {

// Adds a text to a picture that has been sent to Google. It only takes one in
// the address of the results, and that one isn't known until it has the
// picture.
class PictureQuestion : public content::WebContentsObserver,
                        public content::WebContentsUserData<PictureQuestion> {
 public:
  PictureQuestion(const PictureQuestion&) = delete;
  PictureQuestion& operator=(const PictureQuestion&) = delete;
  ~PictureQuestion() override;

  // `page` is the one that is sending the picture.
  static void Ask(content::WebContents* page, const std::u16string& question);

  // Returns the results of `url` with `question` too, or an empty one if they
  // aren't the ones of a picture on its own.
  static GURL AddTo(const GURL& url, const std::u16string& question);

 private:
  friend class content::WebContentsUserData<PictureQuestion>;

  PictureQuestion(content::WebContents* page, const std::u16string& question);

  // content::WebContentsObserver:
  void DidRedirectNavigation(content::NavigationHandle* navigation) override;
  void DidFinishNavigation(content::NavigationHandle* navigation) override;

  // Goes to `url` instead, and ends.
  void Load(const GURL& url, bool replaces_entry);

  const std::u16string question_;
  base::WeakPtrFactory<PictureQuestion> weak_factory_{this};

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_QUESTION_H_
