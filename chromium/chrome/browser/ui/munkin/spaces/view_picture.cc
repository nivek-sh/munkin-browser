// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/view_picture.h"

#include <utility>

#include "base/memory/scoped_refptr.h"
#include "cc/paint/display_item_list.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkShader.h"
#include "third_party/skia/include/effects/SkGradient.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/compositor/compositor.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/paint_context.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/linear_gradient.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_conversions.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/geometry/vector2d.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/paint_info.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

class PicturesView : public views::View {
  METADATA_HEADER(PicturesView, views::View)

 public:
  explicit PicturesView(std::vector<ViewPicture> pictures)
      : pictures_(std::move(pictures)) {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    SetCanProcessEventsWithinSubtree(false);
    GetViewAccessibility().SetIsIgnored(true);
  }

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override {
    gfx::ScopedCanvas scoped_canvas(canvas);
    canvas->UndoDeviceScaleFactor();
    for (const ViewPicture& picture : pictures_) {
      canvas->DrawImageInt(picture.image, picture.origin.x(),
                           picture.origin.y());
    }
  }

 private:
  const std::vector<ViewPicture> pictures_;
};

BEGIN_METADATA(PicturesView)
END_METADATA

// Returns where the pixels of `rect`, in `view`, are in `ancestor`.
gfx::Rect GetPixels(const views::View* view,
                    const views::View* ancestor,
                    const gfx::Rect& rect,
                    float scale) {
  return gfx::ScaleToEnclosingRect(
      ancestor->GetMirroredRect(
          views::View::ConvertRectToTarget(view, ancestor, rect)),
      scale);
}

// Fades what `canvas` has like the compositor does. The tab strip only does it
// from the top to the bottom.
void ApplyMask(SkCanvas& canvas,
               const gfx::LinearGradient& mask,
               const gfx::Size& size) {
  std::vector<SkColor4f> colors;
  std::vector<float> positions;
  for (size_t i = 0; i < mask.step_count(); ++i) {
    colors.push_back({0, 0, 0, mask.steps()[i].alpha / 255.f});
    positions.push_back(mask.steps()[i].fraction);
  }
  const SkPoint ends[] = {{0, 0}, {0, static_cast<float>(size.height())}};
  SkPaint paint;
  paint.setBlendMode(SkBlendMode::kDstIn);
  paint.setShader(SkShaders::LinearGradient(
      ends, {{colors, positions, SkTileMode::kClamp}, {}}));
  canvas.drawRect(SkRect::MakeWH(size.width(), size.height()), paint);
}

// Paints what can be seen of `view` and of its children. `canvas` has the
// origin of `ancestor`.
void PaintOn(SkCanvas& canvas,
             views::View* view,
             const views::View* ancestor,
             float scale) {
  const gfx::Rect visible = view->GetVisibleBounds();
  const float opacity = view->layer() ? view->layer()->opacity() : 1;
  if (visible.IsEmpty() || opacity == 0) {
    return;
  }

  // A view only paints from its own origin if it has a layer.
  const gfx::Vector2d offset =
      view->layer() ? gfx::Vector2d()
                    : view->GetMirroredPosition().OffsetFromOrigin();
  const gfx::Rect pixels =
      gfx::ScaleToEnclosingRect(view->GetMirroredRect(visible) + offset, scale);
  const auto list = base::MakeRefCounted<cc::DisplayItemList>();
  view->Paint(views::PaintInfo::CreateRootPaintInfo(
      ui::PaintContext(list.get(), scale, pixels, /*is_pixel_canvas=*/true),
      view->layer() ? view->size() : view->parent()->size()));
  list->Finalize();

  const SkAutoCanvasRestore restore(&canvas, /*doSave=*/true);
  const gfx::Rect placed = GetPixels(view, ancestor, visible, scale);
  canvas.clipRect(gfx::RectToSkRect(placed));
  canvas.saveLayerAlphaf(nullptr, opacity);
  canvas.save();
  canvas.translate(placed.x() - pixels.x(), placed.y() - pixels.y());
  list->Raster(&canvas);
  canvas.restore();

  // It hasn't painted the ones that have a layer.
  const auto paint_layers = [&](const auto& self, views::View* parent) -> void {
    for (views::View* child : parent->children()) {
      if (!child->GetVisible()) {
        continue;
      }
      if (child->layer()) {
        PaintOn(canvas, child, ancestor, scale);
      } else {
        self(self, child);
      }
    }
  };
  paint_layers(paint_layers, view);

  if (view->layer() && view->layer()->HasGradientMask()) {
    canvas.translate(placed.x() - pixels.x(), placed.y() - pixels.y());
    ApplyMask(canvas, view->layer()->gradient_mask(),
              gfx::ScaleToCeiledSize(view->size(), scale));
  }
}

}  // namespace

ViewPicture TakePicture(views::View* view, const views::View* ancestor) {
  const float scale = view->GetWidget()->GetCompositor()->device_scale_factor();
  const gfx::Rect pixels =
      GetPixels(view, ancestor, view->GetVisibleBounds(), scale);
  SkBitmap bitmap;
  if (pixels.IsEmpty() ||
      !bitmap.tryAllocN32Pixels(pixels.width(), pixels.height())) {
    return ViewPicture();
  }
  SkCanvas canvas(bitmap, SkSurfaceProps());
  canvas.clear(SK_ColorTRANSPARENT);
  canvas.translate(-pixels.x(), -pixels.y());
  PaintOn(canvas, view, ancestor, scale);
  bitmap.setImmutable();
  return {.image = gfx::ImageSkia::CreateFrom1xBitmap(bitmap),
          .origin = pixels.origin()};
}

std::unique_ptr<views::View> CreatePicturesView(
    std::vector<ViewPicture> pictures) {
  return std::make_unique<PicturesView>(std::move(pictures));
}

}  // namespace munkin
