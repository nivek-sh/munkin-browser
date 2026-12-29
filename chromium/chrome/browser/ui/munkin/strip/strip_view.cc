// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/strip/strip_view.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/containers/map_util.h"
#include "base/functional/bind.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/strip/strip_layout.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/compositor/layer.h"
#include "ui/gfx/animation/tween.h"
#include "ui/views/controls/native/native_view_host.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kSlideDuration = base::Milliseconds(300);

// A page that's leaving. It's only to look at.
class LeavingView : public views::WebView {
  METADATA_HEADER(LeavingView, views::WebView)

 public:
  LeavingView() { SetCanProcessEventsWithinSubtree(false); }

  // views::WebView:
  void SetWebContents(content::WebContents* contents) override {
    views::WebView::SetWebContents(contents);
    SetFocusBehavior(FocusBehavior::NEVER);
  }
};

BEGIN_METADATA(LeavingView)
END_METADATA

}  // namespace

std::optional<size_t> StripView::Layout::Find(tabs::TabHandle tab) const {
  const auto it = std::ranges::find(tabs, tab);
  return it == tabs.end() ? std::nullopt
                          : std::optional<size_t>(it - tabs.begin());
}

StripView::StripView(BrowserWindowInterface* browser,
                     base::RepeatingClosure changed_callback,
                     base::RepeatingClosure moved_callback)
    : views::AnimationDelegateViews(this),
      browser_(*browser),
      changed_callback_(std::move(changed_callback)),
      moved_callback_(std::move(moved_callback)),
      strips_(browser),
      animation_(kSlideDuration, this) {
  SetVisible(false);
  changed_subscription_ = strips_.RegisterChanged(changed_callback_);
}

StripView::~StripView() = default;

// static
StripView* StripView::AddTo(views::View* contents_area,
                            size_t index,
                            BrowserWindowInterface* browser,
                            base::RepeatingClosure changed_callback,
                            base::RepeatingClosure moved_callback) {
  return browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL
             ? contents_area->AddChildViewAt(
                   std::make_unique<StripView>(browser,
                                               std::move(changed_callback),
                                               std::move(moved_callback)),
                   index)
             : nullptr;
}

std::vector<content::WebContents*> StripView::Update() {
  const std::optional<WindowStrips::Shown> shown = strips_.GetShown();
  strips_.SetShown(shown);
  if (input_) {
    input_->SetIsEnabled(shown && !shown->is_covered && !shown->is_fullscreen);
  }
  if (!shown || shown->is_covered) {
    Release();
    return {};
  }

  Layout layout = {.group = shown->group,
                   .pages = shown->pages,
                   .in_view = shown->in_view,
                   .offset = shown->offset,
                   .is_fullscreen = shown->is_fullscreen};
  for (const tabs::TabInterface* tab : shown->tabs) {
    layout.tabs.push_back(tab->GetHandle());
  }
  StartSlide(layout);
  layout_ = std::move(layout);

  std::vector<content::WebContents*> contents;
  for (const size_t index : shown->in_view) {
    contents.push_back(shown->tabs[index]->GetContents());
  }
  return contents;
}

bool StripView::IsStripOfActiveTab() const {
  if (!layout_) {
    return false;
  }
  const std::optional<WindowStrips::Shown> shown = strips_.GetShown();
  return shown && !shown->is_covered && shown->group == layout_->group;
}

gfx::Rect StripView::GetPageBounds(size_t index, const gfx::Rect& space) const {
  if (!layout_ || index >= layout_->in_view.size()) {
    return gfx::Rect();
  }
  if (layout_->is_fullscreen) {
    return space;
  }
  const size_t page = layout_->in_view[index];
  const StripPlace place =
      GetStripPlace(layout_->pages, page, layout_->offset, space.width());
  const int* const distance = base::FindOrNull(distances_, layout_->tabs[page]);
  return gfx::Rect(
      space.x() + place.x + (distance ? GetDisplacement(*distance) : 0),
      space.y(), place.width, space.height());
}

void StripView::ShowLeaving(content::WebContents* contents,
                            const gfx::Rect& bounds,
                            const gfx::RoundedCornersF& corners) {
  const tabs::TabInterface* const tab =
      tabs::TabInterface::MaybeGetFromContents(contents);
  const int* const distance =
      tab ? base::FindOrNull(distances_, tab->GetHandle()) : nullptr;
  if (!distance || !animation_.is_animating()) {
    return;
  }
  LeavingView* const view = AddChildView(std::make_unique<LeavingView>());
  view->SetBoundsRect(bounds);
  view->SetWebContents(contents);
  view->holder()->SetNativeViewCornerRadii(corners);
  leaving_.push_back({.tab = tab->GetHandle(),
                      .view = view,
                      .bounds = bounds,
                      .distance = *distance});
}

void StripView::Release() {
  EndSlide();
  layout_.reset();
}

void StripView::Release(content::WebContents* contents) {
  std::erase_if(leaving_, [&](Leaving& leaving) {
    if (leaving.view->web_contents() != contents) {
      return false;
    }
    RemoveChildViewT(std::exchange(leaving.view, nullptr).get());
    return true;
  });
}

// static
void StripView::ClipPage(views::View& page, const views::View& area) {
  for (views::View* child : page.children()) {
    if (!child->layer()) {
      continue;
    }
    const gfx::Rect bounds = child->GetLocalBounds();
    gfx::Rect clip =
        views::View::ConvertRectToTarget(&area, child, area.GetLocalBounds());
    clip =
        clip.Contains(bounds) ? gfx::Rect() : gfx::IntersectRects(clip, bounds);
    if (child->layer()->clip_rect() != clip) {
      child->layer()->SetClipRect(clip);
    }
  }
}

void StripView::AddedToWidget() {
  input_ = std::make_unique<StripInput>(
      GetWidget()->GetNativeWindow(), *parent(),
      base::BindRepeating(&WindowStrips::MoveView, base::Unretained(&strips_)),
      base::BindRepeating(&StripView::OnPressed, base::Unretained(this)));
  input_->SetIsEnabled(layout_.has_value());
}

void StripView::RemovedFromWidget() {
  input_.reset();
}

void StripView::AnimationProgressed(const gfx::Animation* animation) {
  PlaceLeaving();
  moved_callback_.Run();
}

void StripView::AnimationEnded(const gfx::Animation* animation) {
  EndSlide();
  moved_callback_.Run();
}

void StripView::AnimationCanceled(const gfx::Animation* animation) {}

void StripView::StartSlide(const Layout& layout) {
  const int space = width();
  if (!layout_ || layout_->group != layout.group || layout_->is_fullscreen ||
      layout.is_fullscreen || space == 0 || !GetVisible() ||
      !SteadyAnimation::IsWanted()) {
    EndSlide();
    return;
  }

  // The same slide goes on if nothing has changed meanwhile.
  if (animation_.is_animating() && layout_->tabs == layout.tabs &&
      layout_->offset == layout.offset && layout_->in_view == layout.in_view &&
      std::ranges::equal(layout_->pages, layout.pages, {}, &StripPage::is_whole,
                         &StripPage::is_whole)) {
    return;
  }

  // Where each page is now, and where it goes. What's in sight never has to go
  // further than the edge.
  const int farthest = space + kStripGap;
  std::map<tabs::TabHandle, int> distances;
  bool leaves_forward = false;
  std::vector<tabs::TabHandle> new_tabs;
  const auto add = [&](size_t index) {
    const tabs::TabHandle tab = layout.tabs[index];
    const int x = GetStripPlace(layout.pages, index, layout.offset, space).x;
    std::optional<int> old_x = GetShownX(tab);
    if (old_x) {
      leaves_forward |= x >= space;
    } else if (const std::optional<size_t> old_index = layout_->Find(tab)) {
      old_x =
          GetStripPlace(layout_->pages, *old_index, layout_->offset, space).x;
    }
    if (old_x) {
      distances[tab] = std::clamp(*old_x - x, -farthest, farthest);
    } else {
      new_tabs.push_back(tab);
    }
  };
  for (size_t i = 0; i < layout.tabs.size(); ++i) {
    if (std::ranges::contains(layout.in_view, i) || GetShownX(layout.tabs[i])) {
      add(i);
    }
  }
  // The ones that weren't in the strip come from the end, unless the one that
  // was in their place goes there.
  for (const tabs::TabHandle tab : new_tabs) {
    const size_t index = *layout.Find(tab);
    if (!leaves_forward && index > 0) {
      distances[tab] =
          farthest - GetStripPlace(layout.pages, index, layout.offset, space).x;
    }
  }

  // The pages that were leaving either come back, or keep going from where they
  // are.
  std::vector<Leaving> leaving = std::exchange(leaving_, {});
  for (Leaving& page : leaving) {
    const std::optional<size_t> index = layout.Find(page.tab);
    if (!index || std::ranges::contains(layout.in_view, *index)) {
      RemoveChildViewT(std::exchange(page.view, nullptr).get());
      continue;
    }
    page.bounds.set_x(page.view->x());
    page.distance = distances[page.tab];
    leaving_.push_back(std::move(page));
  }

  if (std::ranges::all_of(distances, [](const auto& distance) {
        return distance.second == 0;
      })) {
    EndSlide();
    return;
  }
  distances_ = std::move(distances);
  animation_.Stop();
  animation_.Start();
}

void StripView::EndSlide() {
  distances_.clear();
  for (Leaving& page : std::exchange(leaving_, {})) {
    RemoveChildViewT(std::exchange(page.view, nullptr).get());
  }
  animation_.Stop();
}

int StripView::GetDisplacement(int distance) const {
  return std::lround(distance * (1 - gfx::Tween::CalculateValue(
                                         gfx::Tween::FAST_OUT_SLOW_IN,
                                         animation_.GetCurrentValue())));
}

std::optional<int> StripView::GetShownX(tabs::TabHandle tab) const {
  const std::optional<size_t> index = layout_->Find(tab);
  const int* const distance = base::FindOrNull(distances_, tab);
  if (!index ||
      (!distance && !std::ranges::contains(layout_->in_view, *index))) {
    return std::nullopt;
  }
  return GetStripPlace(layout_->pages, *index, layout_->offset, width()).x +
         (distance ? GetDisplacement(*distance) : 0);
}

void StripView::PlaceLeaving() {
  for (const Leaving& page : leaving_) {
    page.view->SetX(page.bounds.x() + GetDisplacement(page.distance) -
                    page.distance);
  }
}

void StripView::OnPressed() {
  strips_.SetIsHeld(input_->is_pressed());
  if (!input_->is_pressed()) {
    changed_callback_.Run();
  }
}

BEGIN_METADATA(StripView)
END_METADATA

}  // namespace munkin
