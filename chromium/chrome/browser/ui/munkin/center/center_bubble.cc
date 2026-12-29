// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/center/center_bubble.h"

#include <algorithm>
#include <utility>

#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/mojom/dialog_button.mojom.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/bubble/bubble_border.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

constexpr int kWidth = 640;
constexpr int kMinWidth = 320;
constexpr int kMargin = 32;
constexpr int kRadius = 16;
constexpr int kPadding = 8;
// How far down the page it is, so that it has room to grow.
constexpr float kTop = 0.2f;

class CenterBubble : public views::BubbleDialogDelegate {
 public:
  CenterBubble(views::View* page, const std::u16string& title)
      : views::BubbleDialogDelegate(page,
                                    views::BubbleBorder::NONE,
                                    views::BubbleBorder::DIALOG_SHADOW,
                                    /*autosize=*/true) {
    SetButtons(static_cast<int>(ui::mojom::DialogButton::kNone));
    SetShowTitle(false);
    SetShowCloseButton(false);
    SetAccessibleTitle(title);
    SetBackgroundColor(kColorOmniboxResultsBackground);
    set_corner_radius(munkin::GetCornerRadius(kRadius));
    set_margins(gfx::Insets());
  }

  // views::BubbleDialogDelegate:
  gfx::Rect GetAnchorRect() const override {
    gfx::Rect page = views::BubbleDialogDelegate::GetAnchorRect();
    page.set_height(page.height() * kTop);
    return page;
  }
};

}  // namespace

DEFINE_USER_DATA(CenterBubbleView);

CenterBubbleView::CenterBubbleView(BrowserWindowInterface* browser)
    : browser_(*browser) {
  if (CenterBubbleView* const open = From(browser)) {
    open->Discard();
  }
  scoped_unowned_user_data_.emplace(browser->GetUnownedUserDataHost(), *this);
  SetOrientation(views::BoxLayout::Orientation::kVertical);
  SetInsideBorderInsets(gfx::Insets(kPadding));
}

CenterBubbleView::~CenterBubbleView() = default;

// static
CenterBubbleView* CenterBubbleView::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

// static
void CenterBubbleView::Show(std::unique_ptr<CenterBubbleView> owned_view,
                            const std::u16string& title,
                            bool closes_on_deactivate) {
  CenterBubbleView* const view = owned_view.get();
  auto bubble = std::make_unique<CenterBubble>(
      BrowserView::GetBrowserViewForBrowser(&view->browser())
          ->contents_container(),
      title);
  bubble->set_close_on_deactivate(closes_on_deactivate);
  bubble->set_fixed_width(view->GetPreferredSize().width());
  bubble->SetInitiallyFocusedView(view->GetInitiallyFocused());
  bubble->SetContentsView(std::move(owned_view));
  views::Widget* const widget =
      views::BubbleDialogDelegate::CreateBubbleDeprecated(
          bubble.get(), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET);
  view->bubble_ = std::move(bubble);
  widget->Show();
}

void CenterBubbleView::Close() {
  if (GetWidget()) {
    GetWidget()->CloseWithReason(views::Widget::ClosedReason::kUnspecified);
  }
}

void CenterBubbleView::Discard() {
  scoped_unowned_user_data_.reset();
  Close();
}

gfx::Size CenterBubbleView::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int page_width = BrowserView::GetBrowserViewForBrowser(&browser_.get())
                             ->contents_container()
                             ->width();
  const int width = std::clamp(page_width - 2 * kMargin, kMinWidth, kWidth);
  return gfx::Size(width,
                   GetLayoutManager()->GetPreferredHeightForWidth(this, width));
}

void CenterBubbleView::ResetBubble() {
  bubble_.reset();
}

BEGIN_METADATA(CenterBubbleView)
END_METADATA

}  // namespace munkin
