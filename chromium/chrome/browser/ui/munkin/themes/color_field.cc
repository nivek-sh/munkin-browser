// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/color_field.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "chrome/grit/generated_resources.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/events/event.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/style/typography_provider.h"

namespace munkin {

namespace {

constexpr int kFieldHeight = 132;
constexpr int kRadius = 8;
constexpr int kDotSize = 24;
constexpr int kDotRadius = 7;
constexpr int kSelectedDotRadius = 10;
constexpr float kKeyStep = 0.02f;
constexpr float kBigKeyStep = 0.1f;

}  // namespace

// One of the colors. It works like a slider with two directions.
class ColorDot : public views::View {
  METADATA_HEADER(ColorDot, views::View)

 public:
  ColorDot(ColorField* field, size_t index) : field_(*field), index_(index) {
    SetFocusBehavior(FocusBehavior::ALWAYS);
    views::InstallCircleHighlightPathGenerator(this);
    views::FocusRing::Install(this);
    // Without one, it isn't painted again when the theme changes.
    views::FocusRing::Get(this)->SetColorId(ui::kColorFocusableBorderFocused);
    GetViewAccessibility().SetRole(ax::mojom::Role::kSlider);
    GetViewAccessibility().SetName(l10n_util::GetStringFUTF16Int(
        IDS_MUNKIN_THEMES_COLOR_ACCNAME, static_cast<int>(index) + 1));
  }

  void Update() {
    GetViewAccessibility().SetValue(
        base::ASCIIToUTF16(FormatColor(field_->colors_[index_].color)));
    SchedulePaint();
  }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    const gfx::PointF center = gfx::RectF(GetLocalBounds()).CenterPoint();
    const float radius =
        index_ == field_->selected_ ? kSelectedDotRadius : kDotRadius;
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    // Visible on any color.
    flags.setColor(SkColorSetA(SK_ColorBLACK, 0x66));
    canvas->DrawCircle(center, radius + 1, flags);
    flags.setColor(SK_ColorWHITE);
    canvas->DrawCircle(center, radius, flags);
    flags.setColor(field_->colors_[index_].color);
    canvas->DrawCircle(center, radius - 2, flags);
  }
  void OnFocus() override {
    views::View::OnFocus();
    if (field_->selected_ != index_) {
      field_->delegate_->OnColorSelected(index_);
    }
  }
  bool OnMousePressed(const ui::MouseEvent& event) override {
    if (!event.IsOnlyLeftMouseButton()) {
      return false;
    }
    RequestFocus();
    return true;
  }
  bool OnMouseDragged(const ui::MouseEvent& event) override {
    gfx::Point point = event.location();
    ConvertPointToTarget(this, &field_.get(), &point);
    field_->MoveTo(point, /*is_dragging=*/true);
    return true;
  }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    field_->EndDrag();
  }
  void OnMouseCaptureLost() override { field_->EndDrag(); }
  void OnGestureEvent(ui::GestureEvent* event) override {
    if (event->type() == ui::EventType::kGestureTapDown) {
      RequestFocus();
    }
    // The field goes on with it.
  }
  bool OnKeyPressed(const ui::KeyEvent& event) override {
    const float step = event.IsShiftDown() ? kBigKeyStep : kKeyStep;
    switch (event.key_code()) {
      case ui::VKEY_LEFT:
        field_->MoveBy(-step, 0);
        return true;
      case ui::VKEY_RIGHT:
        field_->MoveBy(step, 0);
        return true;
      case ui::VKEY_UP:
        field_->MoveBy(0, step);
        return true;
      case ui::VKEY_DOWN:
        field_->MoveBy(0, -step);
        return true;
      case ui::VKEY_DELETE:
        // Deletes this.
        field_->delegate_->OnColorRemoved(index_);
        return true;
      default:
        return false;
    }
  }

 private:
  const raw_ref<ColorField> field_;
  const size_t index_;
};

BEGIN_METADATA(ColorDot)
END_METADATA

ColorField::ColorField(Delegate* delegate) : delegate_(*delegate) {
  GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_THEMES_COLORS_ACCNAME));
}

ColorField::~ColorField() {
  dots_.clear();
  RemoveAllChildViews();
}

void ColorField::SetColors(const std::vector<SkColor>& colors,
                           size_t selected) {
  selected_ = selected;
  colors_.resize(colors.size());
  for (size_t i = 0; i < colors.size(); ++i) {
    Color& color = colors_[i];
    if (color.color == colors[i]) {
      continue;
    }
    color.color = colors[i];
    SkScalar hsv[3];
    SkColorToHSV(colors[i], hsv);
    color.brightness = hsv[2];
    if (color.brightness > 0) {
      color.saturation = hsv[1];
    }
    if (color.brightness > 0 && color.saturation > 0) {
      color.hue = hsv[0] / 360;
    }
  }
  while (dots_.size() > colors.size()) {
    ColorDot* const dot = dots_.back();
    dots_.pop_back();
    RemoveChildViewT(dot);
  }
  while (dots_.size() < colors.size()) {
    dots_.push_back(
        AddChildView(std::make_unique<ColorDot>(this, dots_.size())));
  }
  for (ColorDot* dot : dots_) {
    dot->Update();
  }
  InvalidateLayout();
  SchedulePaint();
}

float ColorField::GetBrightness() const {
  return colors_.empty() ? 1 : colors_[selected_].brightness;
}

void ColorField::SetBrightness(float brightness, bool is_dragging) {
  colors_[selected_].brightness = brightness;
  Update(is_dragging);
}

gfx::Size ColorField::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(available_size.width().value_or(0), kFieldHeight);
}

void ColorField::Layout(PassKey) {
  const gfx::Rect field = GetFieldBounds();
  for (size_t i = 0; i < dots_.size(); ++i) {
    const int x = field.x() + colors_[i].hue * field.width();
    const int y = field.y() + (1 - colors_[i].saturation) * field.height();
    const gfx::Rect bounds(x - kDotSize / 2, y - kDotSize / 2, kDotSize,
                           kDotSize);
    // The colors don't change sides with the language.
    dots_[i]->SetBoundsRect(GetMirroredRect(bounds));
  }
}

bool ColorField::OnMousePressed(const ui::MouseEvent& event) {
  if (!event.IsOnlyLeftMouseButton()) {
    return false;
  }
  MoveTo(event.location(), /*is_dragging=*/true);
  dots_[selected_]->RequestFocus();
  return true;
}

bool ColorField::OnMouseDragged(const ui::MouseEvent& event) {
  MoveTo(event.location(), /*is_dragging=*/true);
  return true;
}

void ColorField::OnMouseReleased(const ui::MouseEvent& event) {
  EndDrag();
}

void ColorField::OnMouseCaptureLost() {
  EndDrag();
}

void ColorField::OnGestureEvent(ui::GestureEvent* event) {
  switch (event->type()) {
    case ui::EventType::kGestureTapDown:
    case ui::EventType::kGestureScrollBegin:
    case ui::EventType::kGestureScrollUpdate:
      MoveTo(event->location(), /*is_dragging=*/true);
      event->SetHandled();
      break;
    case ui::EventType::kGestureEnd:
      EndDrag();
      event->SetHandled();
      break;
    default:
      break;
  }
}

void ColorField::OnPaint(gfx::Canvas* canvas) {
  const gfx::RectF bounds(GetLocalBounds());
  // Beyond where the dots can go, the colors are those of its edges.
  const gfx::RectF field(GetFieldBounds());
  const auto gradient = [&field](bool is_horizontal,
                                 const std::vector<SkColor4f>& colors) {
    const SkPoint points[] = {SkPoint::Make(field.x(), field.y()),
                              is_horizontal
                                  ? SkPoint::Make(field.right(), field.y())
                                  : SkPoint::Make(field.x(), field.bottom())};
    return cc::PaintShader::MakeLinearGradient(
        points, colors.data(), nullptr, colors.size(), SkTileMode::kClamp);
  };
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setShader(gradient(
      true,
      {SkColors::kRed, SkColors::kYellow, SkColors::kGreen, SkColors::kCyan,
       SkColors::kBlue, SkColors::kMagenta, SkColors::kRed}));
  canvas->DrawRoundRect(bounds, GetCornerRadius(kRadius), flags);
  flags.setShader(
      gradient(false, {SkColor4f{1, 1, 1, 0}, SkColor4f{1, 1, 1, 1}}));
  canvas->DrawRoundRect(bounds, GetCornerRadius(kRadius), flags);
  flags.setShader(nullptr);
  flags.setColor(SkColor4f{0, 0, 0, 1 - GetBrightness()});
  canvas->DrawRoundRect(bounds, GetCornerRadius(kRadius), flags);

  if (colors_.empty()) {
    // The text is on any color.
    flags.setColor(SkColorSetA(SK_ColorBLACK, 0xA0));
    canvas->DrawRoundRect(bounds, GetCornerRadius(kRadius), flags);
    canvas->DrawStringRectWithFlags(
        l10n_util::GetStringUTF16(IDS_MUNKIN_THEMES_CHOOSE_COLOR),
        views::TypographyProvider::Get().GetFont(views::style::CONTEXT_LABEL,
                                                 views::style::STYLE_PRIMARY),
        SK_ColorWHITE, GetLocalBounds(), gfx::Canvas::TEXT_ALIGN_CENTER);
  }

  // Its colors can be the same as those of the bubble.
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeWidth(1);
  flags.setColor(
      SkColorSetA(GetColorProvider()->GetColor(ui::kColorSysOutline), 0x80));
  gfx::RectF outline = bounds;
  outline.Inset(0.5f);
  canvas->DrawRoundRect(outline, GetCornerRadius(kRadius), flags);
}

gfx::Rect ColorField::GetFieldBounds() const {
  gfx::Rect bounds = GetLocalBounds();
  bounds.Inset(kSelectedDotRadius);
  return bounds;
}

void ColorField::MoveTo(const gfx::Point& point, bool is_dragging) {
  const gfx::Rect field = GetFieldBounds();
  const float hue = std::clamp(
      static_cast<float>(point.x() - field.x()) / field.width(), 0.0f, 1.0f);
  const float saturation =
      std::clamp(1 - static_cast<float>(point.y() - field.y()) / field.height(),
                 0.0f, 1.0f);
  if (colors_.empty()) {
    const SkScalar hsv[] = {hue * 360, saturation, 1};
    delegate_->OnColorAdded(SkHSVToColor(hsv));
  }
  colors_[selected_].hue = hue;
  colors_[selected_].saturation = saturation;
  Update(is_dragging);
}

void ColorField::MoveBy(float hue, float saturation) {
  Color& color = colors_[selected_];
  color.hue = std::clamp(color.hue + hue, 0.0f, 1.0f);
  color.saturation = std::clamp(color.saturation + saturation, 0.0f, 1.0f);
  Update(/*is_dragging=*/false);
}

void ColorField::Update(bool is_dragging) {
  is_dragging_ = is_dragging;
  Color& color = colors_[selected_];
  const SkScalar hsv[] = {color.hue * 360, color.saturation, color.brightness};
  color.color = SkHSVToColor(hsv);
  InvalidateLayout();
  delegate_->OnColorChanged(selected_, color.color, is_dragging);
}

void ColorField::EndDrag() {
  if (is_dragging_) {
    Update(/*is_dragging=*/false);
  }
}

BEGIN_METADATA(ColorField)
END_METADATA

}  // namespace munkin
