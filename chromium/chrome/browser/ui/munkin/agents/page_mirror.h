// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#ifndef CHROME_BROWSER_UI_MUNKIN_AGENTS_PAGE_MIRROR_H_
#define CHROME_BROWSER_UI_MUNKIN_AGENTS_PAGE_MIRROR_H_

#include <memory>
#include <string>

#include "base/memory/raw_ptr.h"
#include "base/scoped_observation.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "components/viz/host/client_frame_sink_video_capturer.h"
#include "content/public/browser/web_contents_observer.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/views/view.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_observer.h"

namespace munkin {

// A live copy of a page. The page doesn't notice it: it has the same size, and
// it doesn't get anything of what the person does here. Nothing is copied when
// it can't be seen.
class PageMirror : public views::View,
                   public views::WidgetObserver,
                   public content::WebContentsObserver,
                   public viz::mojom::FrameSinkVideoConsumer {
  METADATA_HEADER(PageMirror, views::View)

 public:
  // It copies the page once in each `period` at most.
  explicit PageMirror(base::TimeDelta period);
  PageMirror(const PageMirror&) = delete;
  PageMirror& operator=(const PageMirror&) = delete;
  ~PageMirror() override;

  // What it's a copy of, or null.
  void SetContents(content::WebContents* contents);

  // Marks a part of the page for a while. `bounds` is from the corner of the
  // page in view, without the scale of the screen.
  void Mark(const gfx::Rect& bounds, base::TimeDelta time);
  void ClearMark();

  // views::View:
  void OnPaint(gfx::Canvas* canvas) override;
  void OnBoundsChanged(const gfx::Rect& previous_bounds) override;
  void AddedToWidget() override;
  void RemovedFromWidget() override;
  void VisibilityChanged(views::View* starting_from, bool is_visible) override;

  // views::WidgetObserver:
  void OnWidgetShowStateChanged(views::Widget* widget) override;
  void OnWidgetDestroying(views::Widget* widget) override;

  // content::WebContentsObserver:
  void RenderFrameHostChanged(content::RenderFrameHost* old_host,
                              content::RenderFrameHost* new_host) override;
  void PrimaryMainFrameRenderProcessGone(
      base::TerminationStatus status) override;
  void WebContentsDestroyed() override;

  // viz::mojom::FrameSinkVideoConsumer:
  void OnFrameCaptured(
      media::mojom::VideoBufferHandlePtr data,
      media::mojom::VideoFrameInfoPtr info,
      const gfx::Rect& content_rect,
      mojo::PendingRemote<viz::mojom::FrameSinkVideoConsumerFrameCallbacks>
          callbacks) override;
  void OnNewCaptureVersion(const media::CaptureVersion& version) override {}
  void OnFrameWithEmptyRegionCapture() override {}
  void OnStopped() override {}
  void OnLog(const std::string& message) override {}

 private:
  // Starts or stops to copy it, as it has to be now.
  void Update();
  // Where the copy goes, as big as it fits.
  gfx::RectF GetPictureBounds() const;

  const base::TimeDelta period_;
  // The page in view, without the scale of the screen.
  gfx::Size page_size_;
  gfx::Size copy_size_;
  std::unique_ptr<viz::ClientFrameSinkVideoCapturer> capturer_;
  gfx::ImageSkia picture_;
  gfx::Rect mark_;
  base::OneShotTimer mark_timer_;
  base::ScopedObservation<views::Widget, views::WidgetObserver>
      widget_observation_{this};
};

}  // namespace munkin

#endif  // CHROME_BROWSER_UI_MUNKIN_AGENTS_PAGE_MIRROR_H_
