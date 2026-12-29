// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boost_choices.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "cc/paint/paint_flags.h"
#include "chrome/grit/generated_resources.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/font_list.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/layout/munkin_corners.h"

namespace munkin {

namespace {

constexpr int kSpacing = 8;
constexpr int kColorSize = 32;
constexpr int kFontHeight = 32;
constexpr int kFontSize = 15;
constexpr int kRadius = 8;
// Between the color and the line around the selected one.
constexpr int kGap = 4;
constexpr float kLineWidth = 2;

struct NamedColor {
  int name;
  std::optional<SkColor> color;
};
constexpr auto kColors = std::to_array<NamedColor>(
    {{IDS_MUNKIN_BOOSTS_COLOR_NONE, std::nullopt},
     {IDS_MUNKIN_BOOSTS_COLOR_VIOLET, SkColorSetRGB(0x8B, 0x5C, 0xF6)},
     {IDS_MUNKIN_BOOSTS_COLOR_BLUE, SkColorSetRGB(0x3B, 0x82, 0xF6)},
     {IDS_MUNKIN_BOOSTS_COLOR_TEAL, SkColorSetRGB(0x0E, 0xA5, 0xA0)},
     {IDS_MUNKIN_BOOSTS_COLOR_GREEN, SkColorSetRGB(0x4F, 0x8A, 0x3D)},
     {IDS_MUNKIN_BOOSTS_COLOR_ORANGE, SkColorSetRGB(0xE0, 0x79, 0x3A)},
     {IDS_MUNKIN_BOOSTS_COLOR_PINK, SkColorSetRGB(0xD9, 0x46, 0x7F)}});

struct NamedFont {
  int name;
  Boost::Font font;
  const char* family;
};
constexpr auto kFonts = std::to_array<NamedFont>(
    {{IDS_MUNKIN_BOOSTS_FONT_ORIGINAL, Boost::Font::kOriginal, nullptr},
     {IDS_MUNKIN_BOOSTS_FONT_SERIF, Boost::Font::kSerif, "Georgia"},
     {IDS_MUNKIN_BOOSTS_FONT_ROUND, Boost::Font::kRound, "Trebuchet MS"},
     {IDS_MUNKIN_BOOSTS_FONT_MONO, Boost::Font::kMono, "Consolas"}});

}  // namespace

// It works like a radio button.
class BoostChoice : public views::Button {
  METADATA_HEADER(BoostChoice, views::Button)

 public:
  BoostChoice(int name, PressedCallback callback)
      : views::Button(std::move(callback)) {
    const std::u16string text = l10n_util::GetStringUTF16(name);
    SetTooltipText(text);
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    GetViewAccessibility().SetName(text);
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  GetCornerRadius(kRadius));
    views::FocusRing::Install(this);
    // The arrow keys move between the views of a group.
    SetGroup(0);
    UpdateAccessibleCheckedState();
  }

  bool selected() const { return selected_; }
  void SetSelected(bool selected) {
    if (selected_ != selected) {
      selected_ = selected;
      UpdateAccessibleCheckedState();
      SchedulePaint();
    }
  }

  // views::Button:
  void UpdateAccessibleCheckedState() override {
    GetViewAccessibility().SetCheckedState(
        selected_ ? ax::mojom::CheckedState::kTrue
                  : ax::mojom::CheckedState::kFalse);
  }
  bool IsGroupFocusTraversable() const override { return false; }
  views::View* GetSelectedViewForGroup(int group) override {
    return parent()->GetSelectedViewForGroup(group);
  }

 protected:
  void DrawOutline(gfx::Canvas* canvas,
                   gfx::RectF bounds,
                   ui::ColorId color,
                   float width) {
    cc::PaintFlags line;
    line.setAntiAlias(true);
    line.setStyle(cc::PaintFlags::kStroke_Style);
    line.setColor(GetColorProvider()->GetColor(color));
    line.setStrokeWidth(width);
    bounds.Inset(width / 2);
    canvas->DrawRoundRect(bounds, GetCornerRadius(kRadius), line);
  }

 private:
  bool selected_ = false;
};

BEGIN_METADATA(BoostChoice)
END_METADATA

namespace {

class ColorChoice : public BoostChoice {
  METADATA_HEADER(ColorChoice, BoostChoice)

 public:
  ColorChoice(const NamedColor& color, PressedCallback callback)
      : BoostChoice(color.name, std::move(callback)), color_(color.color) {
    SetPreferredSize(gfx::Size(kColorSize, kColorSize));
  }

  // BoostChoice:
  void PaintButtonContents(gfx::Canvas* canvas) override {
    gfx::RectF bounds(GetLocalBounds());
    if (selected()) {
      DrawOutline(canvas, bounds, ui::kColorSysPrimary, kLineWidth);
    }
    bounds.Inset(kGap);
    const float radius = std::max(0, GetCornerRadius(kRadius) - kGap / 2);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    if (color_) {
      flags.setColor(*color_);
      canvas->DrawRoundRect(bounds, radius, flags);
      return;
    }
    flags.setStyle(cc::PaintFlags::kStroke_Style);
    flags.setStrokeWidth(1);
    flags.setColor(GetColorProvider()->GetColor(ui::kColorSysOutline));
    bounds.Inset(0.5f);
    canvas->DrawRoundRect(bounds, radius, flags);
    const float inset = radius / 2;
    canvas->DrawLine(gfx::PointF(bounds.x() + inset, bounds.bottom() - inset),
                     gfx::PointF(bounds.right() - inset, bounds.y() + inset),
                     flags);
  }

 private:
  const std::optional<SkColor> color_;
};

BEGIN_METADATA(ColorChoice)
END_METADATA

class FontChoice : public BoostChoice {
  METADATA_HEADER(FontChoice, BoostChoice)

 public:
  FontChoice(const NamedFont& font, PressedCallback callback)
      : BoostChoice(font.name, std::move(callback)) {
    const gfx::FontList base;
    font_list_ = font.family
                     ? gfx::FontList({font.family}, gfx::Font::NORMAL,
                                     kFontSize, gfx::Font::Weight::NORMAL)
                     : base.DeriveWithSizeDelta(kFontSize - base.GetFontSize());
    SetPreferredSize(gfx::Size(kFontHeight, kFontHeight));
  }

  // BoostChoice:
  void PaintButtonContents(gfx::Canvas* canvas) override {
    DrawOutline(canvas, gfx::RectF(GetLocalBounds()),
                selected() ? ui::kColorSysPrimary : ui::kColorSysOutline,
                selected() ? kLineWidth : 1);
    canvas->DrawStringRectWithFlags(
        u"Aa", font_list_,
        GetColorProvider()->GetColor(ui::kColorLabelForeground),
        GetLocalBounds(), gfx::Canvas::TEXT_ALIGN_CENTER);
  }

 private:
  gfx::FontList font_list_;
};

BEGIN_METADATA(FontChoice)
END_METADATA

}  // namespace

BoostChoices::BoostChoices(const std::u16string& name) {
  SetBetweenChildSpacing(kSpacing);
  GetViewAccessibility().SetRole(ax::mojom::Role::kRadioGroup);
  GetViewAccessibility().SetName(name);
}

BoostChoices::~BoostChoices() {
  choices_.clear();
  RemoveAllChildViews();
}

views::View* BoostChoices::GetSelectedViewForGroup(int group) {
  const auto selected = std::ranges::find_if(
      choices_, [](BoostChoice* choice) { return choice->selected(); });
  return selected == choices_.end() ? nullptr : selected->get();
}

void BoostChoices::Add(std::unique_ptr<BoostChoice> choice) {
  choices_.push_back(AddChildView(std::move(choice)));
}

void BoostChoices::Select(std::optional<size_t> index) {
  for (size_t i = 0; i < choices_.size(); ++i) {
    choices_[i]->SetSelected(i == index);
  }
}

BEGIN_METADATA(BoostChoices)
END_METADATA

BoostColors::BoostColors(
    base::RepeatingCallback<void(std::optional<SkColor>)> chosen)
    : BoostChoices(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_COLOR)) {
  SetMainAxisAlignment(views::BoxLayout::MainAxisAlignment::kStart);
  for (const NamedColor& color : kColors) {
    Add(std::make_unique<ColorChoice>(
        color, base::BindRepeating(chosen, color.color)));
  }
}

BoostColors::~BoostColors() = default;

void BoostColors::SetColor(const std::optional<SkColor>& color) {
  const auto found = std::ranges::find(kColors, color, &NamedColor::color);
  Select(found == kColors.end()
             ? std::nullopt
             : std::make_optional<size_t>(found - kColors.begin()));
}

BEGIN_METADATA(BoostColors)
END_METADATA

BoostFonts::BoostFonts(base::RepeatingCallback<void(Boost::Font)> chosen)
    : BoostChoices(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_FONT)) {
  SetDefaultFlex(1);
  for (const NamedFont& font : kFonts) {
    Add(std::make_unique<FontChoice>(font,
                                     base::BindRepeating(chosen, font.font)));
  }
}

BoostFonts::~BoostFonts() = default;

void BoostFonts::SetFont(Boost::Font font) {
  Select(std::ranges::find(kFonts, font, &NamedFont::font) - kFonts.begin());
}

BEGIN_METADATA(BoostFonts)
END_METADATA

}  // namespace munkin
