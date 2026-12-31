// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/agents/page_mirror.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/read_only_shared_memory_region.h"
#include "base/numerics/checked_math.h"
#include "cc/paint/paint_flags.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "media/base/video_types.h"
#include "media/capture/mojom/video_capture_buffer.mojom.h"
#include "media/capture/mojom/video_capture_types.mojom.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/compositor/compositor.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/size_f.h"

namespace munkin {

namespace {

constexpr float kMarkWidth = 3;
constexpr float kMarkMargin = 3;
constexpr float kMarkRadius = 5;

}  // namespace

PageMirror::PageMirror(base::TimeDelta period) : period_(period) {}

PageMirror::~PageMirror() = default;

void PageMirror::SetContents(content::WebContents* contents) {
  if (contents == web_contents()) {
    return;
  }
  Observe(contents);
  capturer_.reset();
  picture_ = gfx::ImageSkia();
  ClearMark();
  Update();
  SchedulePaint();
}

void PageMirror::Mark(const gfx::Rect& bounds, base::TimeDelta time) {
  mark_ = bounds;
  mark_timer_.Start(
      FROM_HERE, time,
      base::BindOnce(&PageMirror::ClearMark, base::Unretained(this)));
  SchedulePaint();
}

void PageMirror::ClearMark() {
  mark_ = gfx::Rect();
  mark_timer_.Stop();
  SchedulePaint();
}

void PageMirror::Update() {
  content::RenderWidgetHostView* const view =
      web_contents() ? web_contents()->GetRenderWidgetHostView() : nullptr;
  if (!view || !GetWidget() || !IsDrawn() || GetWidget()->IsMinimized() ||
      !GetWidget()->IsVisible() || GetContentsBounds().IsEmpty()) {
    capturer_.reset();
    copy_size_ = gfx::Size();
    return;
  }
  page_size_ = view->GetViewBounds().size();
  // As many pixels as they are seen in, and not more than the page has.
  gfx::SizeF size(GetPictureBounds().size());
  size.Scale(GetWidget()->GetCompositor()->device_scale_factor());
  gfx::Size limit =
      gfx::ScaleToCeiledSize(page_size_, view->GetDeviceScaleFactor());
  limit.SetToMin(gfx::ToCeiledSize(size));
  limit.SetToMax(gfx::Size(2, 2));
  if (capturer_ && limit == copy_size_) {
    return;
  }
  copy_size_ = limit;
  const bool is_new = !capturer_;
  if (is_new) {
    capturer_ = view->CreateVideoCapturer();
    capturer_->SetFormat(media::PIXEL_FORMAT_ARGB);
    capturer_->SetMinCapturePeriod(period_);
    capturer_->SetMinSizeChangePeriod(base::TimeDelta());
    capturer_->SetAutoThrottlingEnabled(false);
  }
  capturer_->SetResolutionConstraints(copy_size_, copy_size_,
                                      /*use_fixed_aspect_ratio=*/false);
  if (is_new) {
    capturer_->Start(this, viz::mojom::BufferFormatPreference::kDefault);
  }
}

gfx::RectF PageMirror::GetPictureBounds() const {
  const gfx::RectF bounds(GetContentsBounds());
  if (page_size_.IsEmpty() || bounds.IsEmpty()) {
    return bounds;
  }
  const float scale = std::min(bounds.width() / page_size_.width(),
                               bounds.height() / page_size_.height());
  gfx::RectF picture = bounds;
  picture.ClampToCenteredSize(gfx::ScaleSize(gfx::SizeF(page_size_), scale));
  return picture;
}

void PageMirror::OnPaint(gfx::Canvas* canvas) {
  views::View::OnPaint(canvas);
  const gfx::RectF bounds = GetPictureBounds();
  if (picture_.isNull()) {
    return;
  }
  cc::PaintFlags picture_flags;
  picture_flags.setFilterQuality(cc::PaintFlags::FilterQuality::kLow);
  canvas->DrawImageInt(picture_, 0, 0, picture_.width(), picture_.height(),
                       bounds.x(), bounds.y(), bounds.width(), bounds.height(),
                       /*filter=*/true, picture_flags);
  if (mark_.IsEmpty() || page_size_.IsEmpty()) {
    return;
  }
  gfx::RectF mark =
      gfx::ScaleRect(gfx::RectF(mark_), bounds.width() / page_size_.width());
  mark.Offset(bounds.OffsetFromOrigin());
  mark.Outset(kMarkMargin);
  mark.Intersect(bounds);
  cc::PaintFlags flags;
  flags.setAntiAlias(true);
  flags.setStyle(cc::PaintFlags::kStroke_Style);
  flags.setStrokeWidth(kMarkWidth);
  flags.setColor(GetColorProvider()->GetColor(ui::kColorSysPrimary));
  canvas->DrawRoundRect(mark, kMarkRadius, flags);
}

void PageMirror::OnBoundsChanged(const gfx::Rect& previous_bounds) {
  Update();
}

void PageMirror::AddedToWidget() {
  widget_observation_.Observe(GetWidget());
  Update();
}

void PageMirror::RemovedFromWidget() {
  widget_observation_.Reset();
  Update();
}

void PageMirror::VisibilityChanged(views::View* starting_from,
                                   bool is_visible) {
  Update();
}

void PageMirror::OnWidgetShowStateChanged(views::Widget* widget) {
  Update();
}

void PageMirror::OnWidgetDestroying(views::Widget* widget) {
  widget_observation_.Reset();
  capturer_.reset();
}

void PageMirror::RenderFrameHostChanged(content::RenderFrameHost* old_host,
                                        content::RenderFrameHost* new_host) {
  if (new_host->IsInPrimaryMainFrame()) {
    // It's another surface.
    capturer_.reset();
    Update();
  }
}

void PageMirror::PrimaryMainFrameRenderProcessGone(
    base::TerminationStatus status) {
  capturer_.reset();
  picture_ = gfx::ImageSkia();
  SchedulePaint();
}

void PageMirror::WebContentsDestroyed() {
  SetContents(nullptr);
}

void PageMirror::OnFrameCaptured(
    media::mojom::VideoBufferHandlePtr data,
    media::mojom::VideoFrameInfoPtr info,
    const gfx::Rect& content_rect,
    mojo::PendingRemote<viz::mojom::FrameSinkVideoConsumerFrameCallbacks>
        callbacks) {
  // Its buffer can be used again after this.
  const mojo::Remote<viz::mojom::FrameSinkVideoConsumerFrameCallbacks> remote(
      std::move(callbacks));
  if (!data->is_read_only_shmem_region() ||
      info->pixel_format != media::PIXEL_FORMAT_ARGB ||
      !gfx::Rect(info->coded_size).Contains(content_rect) ||
      content_rect.IsEmpty()) {
    return;
  }
  const base::ReadOnlySharedMemoryMapping mapping =
      data->get_read_only_shmem_region().Map();
  const SkImageInfo source_info =
      SkImageInfo::Make(info->coded_size.width(), info->coded_size.height(),
                        kBGRA_8888_SkColorType, kOpaque_SkAlphaType);
  if (!mapping.IsValid() || mapping.size() < source_info.computeMinByteSize()) {
    return;
  }
  const SkPixmap source(source_info, mapping.memory(),
                        source_info.minRowBytes());
  SkBitmap copy;
  if (!copy.tryAllocPixels(
          source_info.makeWH(content_rect.width(), content_rect.height())) ||
      !source.readPixels(copy.pixmap(), content_rect.x(), content_rect.y())) {
    return;
  }
  copy.setImmutable();
  picture_ = gfx::ImageSkia::CreateFrom1xBitmap(copy);
  SchedulePaint();
}

BEGIN_METADATA(PageMirror)
END_METADATA

}  // namespace munkin
