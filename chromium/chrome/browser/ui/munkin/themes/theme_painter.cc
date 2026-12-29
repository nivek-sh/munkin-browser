// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/themes/theme_painter.h"

#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/rand_util.h"
#include "cc/paint/paint_flags.h"
#include "cc/paint/paint_image.h"
#include "cc/paint/paint_shader.h"
#include "chrome/browser/ui/munkin/themes/theme.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"

namespace munkin {

namespace {

const cc::PaintImage& GetGrain() {
  static const base::NoDestructor<cc::PaintImage> image([] {
    constexpr int kSize = 256;
    constexpr int kMaxAlpha = 40;
    SkBitmap bitmap;
    bitmap.allocN32Pixels(kSize, kSize);
    for (int y = 0; y < kSize; ++y) {
      for (int x = 0; x < kSize; ++x) {
        const int value = base::RandIntInclusive(-kMaxAlpha, kMaxAlpha);
        bitmap.erase(SkColorSetA(value > 0 ? SK_ColorWHITE : SK_ColorBLACK,
                                 std::abs(value)),
                     SkIRect::MakeXYWH(x, y, 1, 1));
      }
    }
    bitmap.setImmutable();
    return cc::PaintImage::CreateFromBitmap(std::move(bitmap));
  }());
  return *image;
}

// Returns a gradient that goes from side to side of `bounds`.
sk_sp<cc::PaintShader> CreateGradient(const std::vector<SkColor>& colors,
                                      int angle,
                                      const gfx::RectF& bounds) {
  const double radians = angle * std::numbers::pi / 180;
  const double x = std::sin(radians);
  const double y = -std::cos(radians);
  const double half =
      (std::abs(bounds.width() * x) + std::abs(bounds.height() * y)) / 2;
  const gfx::PointF center = bounds.CenterPoint();
  const SkPoint points[] = {
      SkPoint::Make(center.x() - x * half, center.y() - y * half),
      SkPoint::Make(center.x() + x * half, center.y() + y * half)};
  std::vector<SkColor4f> stops;
  for (SkColor color : colors) {
    stops.push_back(SkColor4f::FromColor(color));
  }
  return cc::PaintShader::MakeLinearGradient(points, stops.data(), nullptr,
                                             stops.size(), SkTileMode::kClamp);
}

}  // namespace

void PaintTheme(gfx::Canvas* canvas,
                const Theme& theme,
                bool dark_mode,
                const gfx::RectF& bounds) {
  gfx::Rect clip;
  if (!canvas->GetClipBounds(&clip)) {
    return;
  }

  const std::vector<SkColor> colors =
      GetThemeBackgroundColors(theme, dark_mode);
  cc::PaintFlags flags;
  if (colors.size() > 1) {
    flags.setShader(CreateGradient(colors, theme.angle, bounds));
    flags.setDither(true);
  } else {
    flags.setColor(colors.front());
  }
  canvas->DrawRect(clip, flags);

  if (theme.grain > 0) {
    // Each point of the grain is a pixel of the screen.
    const float scale = 1 / canvas->image_scale();
    SkMatrix matrix = SkMatrix::Translate(bounds.x(), bounds.y());
    matrix.preScale(scale, scale);
    cc::PaintFlags grain;
    grain.setShader(cc::PaintShader::MakeImage(GetGrain(), SkTileMode::kRepeat,
                                               SkTileMode::kRepeat, &matrix));
    grain.setAlphaf(static_cast<float>(theme.grain));
    canvas->DrawRect(clip, grain);
  }
}

}  // namespace munkin
