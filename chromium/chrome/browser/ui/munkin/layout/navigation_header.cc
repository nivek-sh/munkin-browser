// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/layout/navigation_header.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

#include "base/check.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/layout/full_height_tabs.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/view_class_properties.h"

namespace munkin {

namespace {

void MoveTo(views::View* parent, views::View* child, size_t index) {
  if (child && child->parent() != parent) {
    parent->AddChildViewAt(child->parent()->RemoveChildViewT(child), index);
  }
}

}  // namespace

DEFINE_USER_DATA(NavigationHeader);

NavigationHeader::NavigationHeader(BrowserWindowInterface* browser)
    : browser_(*browser),
      scoped_unowned_user_data_(browser->GetUnownedUserDataHost(), *this) {
  SetOrientation(views::LayoutOrientation::kHorizontal);
  SetCrossAxisAlignment(views::LayoutAlignment::kCenter);

  SetProperty(views::kFlexBehaviorKey,
              views::FlexSpecification(views::LayoutOrientation::kVertical,
                                       views::MinimumFlexSizeRule::kPreferred,
                                       views::MaximumFlexSizeRule::kPreferred));

  // As in the toolbar, so that both rows of buttons line up.
  const gfx::Insets margin =
      GetLayoutInsets(LayoutInset::TOOLBAR_INTERIOR_MARGIN);
  SetInteriorMargin(margin);

  spacer_ = AddChildView(std::make_unique<views::View>());
  spacer_->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kHorizontal,
                               views::MinimumFlexSizeRule::kScaleToZero,
                               views::MaximumFlexSizeRule::kUnbounded));
  SetVisible(false);
}

NavigationHeader::~NavigationHeader() = default;

// static
NavigationHeader* NavigationHeader::AddTo(views::View* parent,
                                          BrowserWindowInterface* browser) {
  return parent->AddChildViewAt(std::make_unique<NavigationHeader>(browser), 0);
}

// static
NavigationHeader* NavigationHeader::From(BrowserWindowInterface* browser) {
  return Get(browser->GetUnownedUserDataHost());
}

void NavigationHeader::Update(const ToolbarViews& views) {
  if (ShouldHaveButtons()) {
    TakeButtons(views);
  } else {
    ReturnButtons(views);
  }
  PlaceExtensions(views);
}

void NavigationHeader::TakeButtons(const ToolbarViews& views) {
  size_t index = 0;
  for (views::View* const button : {views.menu.get(), views.collapse.get()}) {
    if (button) {
      MoveTo(this, button, index++);
    }
  }
  CHECK(GetIndexOf(spacer_) == index);
  for (views::View* const button :
       {views.back.get(), views.forward.get(), views.reload.get()}) {
    if (button) {
      MoveTo(this, button, ++index);
    }
  }
  SetVisible(true);
}

void NavigationHeader::ReturnButtons(const ToolbarViews& views) {
  if (!GetVisible()) {
    return;
  }
  // The order that the toolbar creates them in.
  size_t index = 0;
  for (views::View* const button : {views.collapse.get(), views.back.get(),
                                    views.forward.get(), views.reload.get()}) {
    if (button) {
      MoveTo(views.toolbar, button, index++);
    }
  }
  const std::optional<size_t> overflow =
      views.overflow ? views.toolbar->GetIndexOf(views.overflow) : std::nullopt;
  MoveTo(views.toolbar, views.menu,
         overflow ? *overflow + 1 : views.toolbar->children().size());
  SetVisible(false);
}

void NavigationHeader::PlaceExtensions(const ToolbarViews& views) {
  if (!views.extensions || views.extensions->parent() != views.toolbar) {
    return;
  }
  // Where it would be without counting itself.
  const auto index_of = [&views](views::View* view) {
    size_t index = 0;
    for (const views::View* const child : views.toolbar->children()) {
      if (child == view) {
        break;
      }
      index += child != views.extensions;
    }
    return index;
  };
  size_t index = 0;
  if (!HasFullHeightTabs(&browser_.get())) {
    index = index_of(views.before_extensions) + 1;
  } else if (tabs::VerticalTabStripStateController::From(&browser_.get())
                 ->IsTabStripRightAligned()) {
    index = index_of(views.overflow);
  } else if (views.reload && views.reload->parent() == views.toolbar) {
    index = index_of(views.reload) + 1;
  }
  if (views.toolbar->GetIndexOf(views.extensions) != index) {
    views.toolbar->ReorderChildView(views.extensions, index);
  }
}

bool NavigationHeader::ShouldHaveButtons() const {
  return HasFullHeightTabs(&browser_.get()) &&
         tabs::VerticalTabStripStateController::From(&browser_.get())
                 ->GetCollapseState() ==
             tabs::VerticalTabStripCollapseState::kExpanded;
}

bool NavigationHeader::IsPositionInWindowCaption(
    const gfx::Point& point) const {
  return std::ranges::none_of(children(), [this, &point](views::View* child) {
    return child != spacer_ && child->GetVisible() &&
           child->GetMirroredBounds().Contains(point);
  });
}

BEGIN_METADATA(NavigationHeader)
END_METADATA

}  // namespace munkin
