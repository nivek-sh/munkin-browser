// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_ENGINES_H_
#define CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_ENGINES_H_

#include <memory>
#include <string>
#include <vector>

#include "ui/base/models/image_model.h"

class Profile;
class TemplateURL;

namespace munkin {

// A search engine that can search with a picture.
struct PictureEngine {
  PictureEngine();
  PictureEngine(PictureEngine&&);
  PictureEngine& operator=(PictureEngine&&);
  ~PictureEngine();

  // For kPictureMethodPref.
  std::string id;
  std::unique_ptr<TemplateURL> engine;
  ui::ImageModel icon;
  bool is_google = false;
};

// The ones that `profile` can use, whether or not the person has them: first
// the default one, if it can, and then the others.
std::vector<PictureEngine> GetPictureEngines(Profile* profile);

// The icon of `engine`, or a generic one.
ui::ImageModel GetEngineIcon(const TemplateURL& engine);

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_SEARCH_PICTURE_ENGINES_H_
