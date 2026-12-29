// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CHOICES_H_
#define CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CHOICES_H_

#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "third_party/skia/include/core/SkColor.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/views/layout/box_layout_view.h"

namespace munkin {

class BoostChoice;

// A row of buttons, of which one at most is selected.
class BoostChoices : public views::BoxLayoutView {
  METADATA_HEADER(BoostChoices, views::BoxLayoutView)

 public:
  ~BoostChoices() override;

  // views::BoxLayoutView:
  views::View* GetSelectedViewForGroup(int group) override;

 protected:
  explicit BoostChoices(const std::u16string& name);

  void Add(std::unique_ptr<BoostChoice> choice);
  void Select(std::optional<size_t> index);

 private:
  std::vector<raw_ptr<BoostChoice>> choices_;
};

// The colors to tint the pages with, and none.
class BoostColors : public BoostChoices {
  METADATA_HEADER(BoostColors, BoostChoices)

 public:
  explicit BoostColors(
      base::RepeatingCallback<void(std::optional<SkColor>)> chosen);
  ~BoostColors() override;

  void SetColor(const std::optional<SkColor>& color);
};

class BoostFonts : public BoostChoices {
  METADATA_HEADER(BoostFonts, BoostChoices)

 public:
  explicit BoostFonts(base::RepeatingCallback<void(Boost::Font)> chosen);
  ~BoostFonts() override;

  void SetFont(Boost::Font font);
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_BOOSTS_BOOST_CHOICES_H_
