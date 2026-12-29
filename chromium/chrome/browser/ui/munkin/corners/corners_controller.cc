// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/corners/corners_controller.h"

#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/global_browser_collection.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/corners/corners_prefs.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "components/prefs/pref_service.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/view.h"
#include "ui/views/view_utils.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

void Refresh(views::View* view) {
  // These don't ask for the radius again.
  if (auto* const button = views::AsViewClass<TabStripFlatEdgeButton>(view)) {
    button->SetCornerRadius(
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
  }
  view->InvalidateLayout();
  for (views::View* child : view->children()) {
    Refresh(child);
  }
}

}  // namespace

CornersController::CornersController(PrefService* local_state) {
  registrar_.Init(local_state);
  registrar_.Add(kCornersPref,
                 base::BindRepeating(&CornersController::OnPrefChanged,
                                     base::Unretained(this)));
  Apply();
}

CornersController::~CornersController() = default;

void CornersController::Apply() {
  const int value = registrar_.prefs()->GetInteger(kCornersPref);
  SetCorners(value >= 0 && value <= std::to_underlying(Corners::kMaxValue)
                 ? static_cast<Corners>(value)
                 : Corners::kSoft);
}

void CornersController::OnPrefChanged() {
  Apply();
  GlobalBrowserCollection::GetInstance()->ForEach(
      [](BrowserWindowInterface* browser) {
        BrowserView* const browser_view =
            BrowserView::GetBrowserViewForBrowser(browser);
        if (browser_view && browser_view->GetWidget()) {
          Refresh(browser_view->GetWidget()->GetRootView());
          // Makes the backgrounds again, and paints everything.
          browser_view->GetWidget()->ThemeChanged();
        }
        return true;
      });
}

}  // namespace munkin
