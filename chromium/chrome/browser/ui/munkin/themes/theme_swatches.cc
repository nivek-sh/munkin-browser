// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_swatches.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "cc/paint/paint_flags.h"
#include "chrome/browser/ui/munkin/themes/included_themes.h"
#include "chrome/browser/ui/munkin/themes/theme_painter.h"
#include "chrome/grit/generated_resources.h"
#include "third_party/skia/include/core/SkPath.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/native_theme/native_theme.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/button/button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/layout/table_layout.h"

namespace munkin {

namespace {

constexpr int kColumns = 6;
constexpr int kSize = 40;
constexpr int kSpacing = 8;
constexpr int kRadius = 10;
// Between the theme and the line around the selected one.
constexpr int kGap = 4;
constexpr float kLineWidth = 2;

}  // namespace

// One of the themes to choose from. It works like a radio button.
class ThemeSwatch : public views::Button {
  METADATA_HEADER(ThemeSwatch, views::Button)

 public:
  ThemeSwatch(const std::optional<Theme>& theme, PressedCallback callback)
      : views::Button(std::move(callback)), theme_(theme) {
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    SetPreferredSize(gfx::Size(kSize, kSize));
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(),
                                                  GetCornerRadius(kRadius));
    views::FocusRing::Install(this);
    // Without one, it isn't painted again when the theme changes.
    views::FocusRing::Get(this)->SetColorId(ui::kColorFocusableBorderFocused);
    // The arrow keys move between the views of a group.
    SetGroup(0);
    UpdateAccessibleCheckedState();
  }

  const std::optional<Theme>& theme() const { return theme_; }
  bool selected() const { return selected_; }

  void SetName(const std::u16string& name) {
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
  }
  void SetSelected(bool selected) {
    selected_ = selected;
    UpdateAccessibleCheckedState();
    SchedulePaint();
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
  void PaintButtonContents(gfx::Canvas* canvas) override {
    const ui::ColorProvider* const colors = GetColorProvider();
    gfx::RectF bounds(GetLocalBounds());
    cc::PaintFlags line;
    line.setAntiAlias(true);
    line.setStyle(cc::PaintFlags::kStroke_Style);
    if (selected_) {
      line.setColor(colors->GetColor(ui::kColorSysPrimary));
      line.setStrokeWidth(kLineWidth);
      gfx::RectF around = bounds;
      around.Inset(kLineWidth / 2);
      canvas->DrawRoundRect(around, GetCornerRadius(kRadius), line);
    }

    bounds.Inset(kGap);
    const float radius = std::max(0, GetCornerRadius(kRadius) - kGap / 2);
    if (theme_) {
      gfx::ScopedCanvas scoped_canvas(canvas);
      canvas->ClipPath(SkPath::RRect(SkRRect::MakeRectXY(
                           gfx::RectFToSkRect(bounds), radius, radius)),
                       /*do_anti_alias=*/true);
      PaintTheme(canvas, *theme_, IsDark(), bounds);
    }
    line.setStrokeWidth(1);
    line.setColor(colors->GetColor(ui::kColorSysOutline));
    bounds.Inset(0.5f);
    canvas->DrawRoundRect(bounds, radius, line);
    if (!theme_) {
      const float inset = radius / 2;
      canvas->DrawLine(gfx::PointF(bounds.x() + inset, bounds.bottom() - inset),
                       gfx::PointF(bounds.right() - inset, bounds.y() + inset),
                       line);
    }
  }

 private:
  bool IsDark() const {
    return theme_->mode == Theme::Mode::kDark ||
           (theme_->mode == Theme::Mode::kAuto &&
            GetNativeTheme()->preferred_color_scheme() ==
                ui::NativeTheme::PreferredColorScheme::kDark);
  }

  const std::optional<Theme> theme_;
  bool selected_ = false;
};

BEGIN_METADATA(ThemeSwatch)
END_METADATA

ThemeSwatches::ThemeSwatches(ChosenCallback callback) {
  const base::span<const IncludedTheme> themes = GetIncludedThemes();
  const int rows = (themes.size() + kColumns) / kColumns;
  auto* const layout = SetLayoutManager(std::make_unique<views::TableLayout>());
  for (int i = 0; i < kColumns; ++i) {
    if (i > 0) {
      layout->AddPaddingColumn(1.0f, kSpacing);
    }
    layout->AddColumn(views::LayoutAlignment::kCenter,
                      views::LayoutAlignment::kCenter,
                      views::TableLayout::kFixedSize,
                      views::TableLayout::ColumnSize::kFixed, kSize, 0);
  }
  for (int i = 0; i < rows; ++i) {
    if (i > 0) {
      layout->AddPaddingRow(views::TableLayout::kFixedSize, kSpacing);
    }
    layout->AddRows(1, views::TableLayout::kFixedSize, kSize);
  }

  const auto add = [&](const std::optional<Theme>& theme) {
    swatches_.push_back(AddChildView(std::make_unique<ThemeSwatch>(
        theme, base::BindRepeating(callback, theme))));
  };
  add(std::nullopt);
  for (const IncludedTheme& included : themes) {
    add(included.theme);
    swatches_.back()->SetName(l10n_util::GetStringUTF16(included.name));
  }

  GetViewAccessibility().SetRole(ax::mojom::Role::kRadioGroup);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_THEMES_INCLUDED_ACCNAME));
}

ThemeSwatches::~ThemeSwatches() {
  swatches_.clear();
  RemoveAllChildViews();
}

void ThemeSwatches::SetSelected(const std::optional<Theme>& theme) {
  for (ThemeSwatch* swatch : swatches_) {
    if (swatch->selected() != (swatch->theme() == theme)) {
      swatch->SetSelected(!swatch->selected());
    }
  }
}

void ThemeSwatches::SetNoneName(const std::u16string& name) {
  swatches_.front()->SetName(name);
}

views::View* ThemeSwatches::GetSelectedViewForGroup(int group) {
  for (ThemeSwatch* swatch : swatches_) {
    if (swatch->selected()) {
      return swatch;
    }
  }
  return nullptr;
}

BEGIN_METADATA(ThemeSwatches)
END_METADATA

}  // namespace munkin
