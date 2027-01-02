// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/spaces_bar.h"

#include <algorithm>
#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/bookmarks/window_bookmarks.h"
#include "chrome/browser/ui/munkin/icons/vector_icons.h"
#include "chrome/browser/ui/munkin/spaces/listed_tabs.h"
#include "chrome/browser/ui/munkin/spaces/space_editor.h"
#include "chrome/browser/ui/munkin/spaces/space_header.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/space_slider.h"
#include "chrome/browser/ui/munkin/spaces/spaces_menu.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/tabs/saved_tab_groups/saved_tab_group_utils.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/bookmarks/saved_tab_groups/saved_tab_group_everything_menu.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/common/tab_strip_view.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/menu_source_utils.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/animation/ink_drop.h"
#include "ui/views/controls/button/menu_button_controller.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/menu/menu_types.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"

namespace munkin {

namespace {

constexpr int kGap = 2;
constexpr int kLabelPadding = 6;
// The only space needs this much more than its icon to show its name.
constexpr int kMinLabelWidth = 36;

int GetButtonSize() {
  return GetLayoutConstant(
      LayoutConstant::kVerticalTabStripTopContainerButtonSize);
}

}  // namespace

// Looks like the other buttons of the tab strip, but only the active space and
// what's open have a background. The one that tabs are dragged over looks like
// the pointer were on it.
class SpaceButton : public TabStripFlatEdgeButton {
  METADATA_HEADER(SpaceButton, TabStripFlatEdgeButton)

 public:
  explicit SpaceButton(const gfx::VectorIcon& icon) {
    SetCornerRadius(
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    SetHorizontalAlignment(gfx::ALIGN_CENTER);
    SetImageLabelSpacing(kLabelPadding);
    SetLabelInsets(gfx::Insets::VH(0, kLabelPadding), gfx::Insets());
    SetShouldShowLabel(true);
    UpdateIcon(ui::ImageModel::FromVectorIcon(icon));
    UpdateColors();
  }

  void Update(const Space& space, const std::u16string& name, bool active) {
    space_ = space.id;
    UpdateIcon(ui::ImageModel::FromVectorIcon(*GetSpaceIcon(space.icon).icon));
    SetActive(active);
    SetLabelText(name);
    SetName(name);
    GetViewAccessibility().SetRole(ax::mojom::Role::kRadioButton);
    GetViewAccessibility().SetCheckedState(
        active ? ax::mojom::CheckedState::kTrue
               : ax::mojom::CheckedState::kFalse);
  }

  void SetActive(bool active) {
    active_ = active;
    UpdateColors();
  }

  void SetName(const std::u16string& name) {
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
  }

  void SetHighlighted(bool highlighted) {
    highlighted_ = highlighted;
    UpdateColors();
    views::InkDrop::Get(this)->GetInkDrop()->SetHovered(highlighted);
  }

  const std::string& space() const { return space_; }
  bool active() const { return active_; }

 private:
  void UpdateColors() {
    SetForegroundColorId(active_ || highlighted_
                             ? kColorNewTabButtonCRForegroundFrameActive
                             : kColorToolbarButtonIconDisabled);
    SetPaintTransparent(!active_);
  }

  std::string space_;
  bool active_ = false;
  bool highlighted_ = false;
};

BEGIN_METADATA(SpaceButton)
END_METADATA

SpacesBar::SpacesBar(BrowserWindowInterface* browser, WindowSpaces* spaces)
    : SpacesDropTarget(browser, spaces),
      browser_(*browser),
      spaces_(spaces->GetWeakPtr()) {
  SetProperty(views::kElementIdentifierKey, kSpacesElementId);
  GetViewAccessibility().SetRole(ax::mojom::Role::kToolbar);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_ACCNAME));

  AddBookmarksButton();
  AddTabGroupsButton();
  new_space_button_ =
      AddChildView(std::make_unique<SpaceButton>(vector_icons::kAdd2Icon));
  new_space_button_->SetCallback(base::BindRepeating(
      [](SpacesBar* bar) {
        if (bar->spaces_) {
          bar->spaces_->ShowNewSpaceEditor();
        }
      },
      base::Unretained(this)));
  new_space_button_->SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_SPACES_NEW_TITLE));

  auto* const tab_strip_state =
      tabs::VerticalTabStripStateController::From(browser);
  const auto on_collapse_changed = base::BindRepeating(
      [](SpacesBar* bar, tabs::VerticalTabStripCollapseState state) {
        bar->SetStacked(state !=
                        tabs::VerticalTabStripCollapseState::kExpanded);
      },
      base::Unretained(this));
  on_collapse_changed.Run(tab_strip_state->GetCollapseState());
  collapse_subscription_ =
      tab_strip_state->RegisterOnCollapseChanged(on_collapse_changed);
  // The vertical tab strip makes new views every time it replaces the
  // horizontal one.
  mode_subscription_ =
      tab_strip_state->RegisterOnModeChanged(base::BindRepeating(
          [](SpacesBar* bar, tabs::VerticalTabStripStateController*) {
            bar->UpdateTabsSoon();
          },
          base::Unretained(this)));

  changed_subscription_ = spaces->RegisterChanged(
      base::BindRepeating(&SpacesBar::OnSpacesChanged, base::Unretained(this)));
  OnSpacesChanged();
}

SpacesBar::~SpacesBar() = default;

// static
views::View* SpacesBar::AddTo(views::View* parent,
                              BrowserWindowInterface* browser) {
  SpacesService* const service =
      SpacesServiceFactory::GetForProfile(browser->GetProfile());
  WindowSpaces* const spaces =
      service ? service->GetOrCreate(browser) : nullptr;
  if (!spaces) {
    return nullptr;
  }
  auto bar = std::make_unique<SpacesBar>(browser, spaces);
  const int padding =
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
  bar->SetProperty(views::kMarginsKey,
                   gfx::Insets::TLBR(kGap, padding, 0, padding));
  SpacesBar* const bar_ptr = parent->AddChildView(std::move(bar));
  bar_ptr->slider_ =
      std::make_unique<SpaceSlider>(browser, spaces, parent, bar_ptr);
  return bar_ptr;
}

gfx::Size SpacesBar::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  const int size = GetButtonSize();
  const int count = GetButtonCount();
  const int columns =
      available_size.width().is_bounded()
          ? std::min(GetColumns(available_size.width().value()), count)
          : count;
  const int rows = (count + columns - 1) / columns;
  return gfx::Size(columns * (size + kGap) - kGap, rows * (size + kGap) - kGap);
}

void SpacesBar::Layout(PassKey) {
  const int size = GetButtonSize();
  const int count = GetButtonCount();
  const int columns = GetColumns(width());

  // The width that's left goes after the spaces, or to the name of the space if
  // there's only one.
  const int extra = width() - (count * (size + kGap) - kGap);
  const bool show_name =
      !stacked_ && buttons_.size() == 1 && extra >= kMinLabelWidth;
  const bool has_one_row = !stacked_ && extra >= 0;
  // A collapsed tab strip only has room for a column, which fills it.
  const int cell_width = columns == 1 ? width() : size;

  int x = 0;
  int y = 0;
  int column = 0;
  int spaces_left = buttons_.size();
  for (views::View* button : children()) {
    if (!button->GetVisible()) {
      continue;
    }
    int button_width = cell_width;
    if (show_name && button == buttons_[0]) {
      button_width += extra;
    } else if (has_one_row && !show_name && spaces_left == 0) {
      x += extra;
    }
    --spaces_left;
    if (column == columns) {
      column = 0;
      x = 0;
      y += size + kGap;
    }
    button->SetBounds(x, y, button_width, size);
    x += button_width + kGap;
    ++column;
  }
}

void SpacesBar::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  if (spaces_) {
    auto* const button = views::AsViewClass<SpaceButton>(source);
    ShowMenu(button ? button->space() : spaces_->active_space(),
             gfx::Rect(point, gfx::Size()), source_type);
  }
}

void SpacesBar::ShowMenu(const std::string& space,
                         const gfx::Rect& anchor,
                         ui::mojom::MenuSourceType source_type) {
  menu_runner_.reset();
  menu_ = std::make_unique<SpacesMenu>(
      &browser_.get(), spaces_.get(), space,
      stacked_ ? SpacesMenu::Order::kColumn : SpacesMenu::Order::kRow);
  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_.get(), views::MenuRunner::CONTEXT_MENU,
      base::BindRepeating(&SpacesBar::OnMenuClosed, base::Unretained(this)));
  tab_strip_lock_ =
      BrowserView::GetBrowserViewForBrowser(&browser_.get())
          ->tab_strip_view()
          ->GetExpandOnHoverLock(ExpandOnHoverLockType::kKeepCurrentState);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, anchor,
                          views::MenuAnchorPosition::kTopLeft, source_type);
}

gfx::Rect SpacesBar::GetDropArea() const {
  // The tabs pass over the margins on their way to the bar, which is at the
  // foot of the tab strip.
  const gfx::Rect tab_strip = parent()->GetBoundsInScreen();
  const int top =
      GetBoundsInScreen().y() - GetProperty(views::kMarginsKey)->top();
  return gfx::Rect(tab_strip.x(), top, tab_strip.width(),
                   tab_strip.bottom() - top);
}

bool SpacesBar::HighlightAt(const std::optional<gfx::Point>& point_in_screen) {
  SpaceButton* target = nullptr;
  if (point_in_screen) {
    for (views::View* child : children()) {
      auto* const button = views::AsViewClass<SpaceButton>(child);
      if (button != bookmarks_button_ && button != tab_groups_button_ &&
          !button->active() &&
          button->GetBoundsInScreen().Contains(*point_in_screen)) {
        target = button;
      }
    }
  }
  if (drop_button_ != target) {
    if (drop_button_) {
      drop_button_->SetHighlighted(false);
    }
    drop_button_ = target;
    if (target) {
      target->SetHighlighted(true);
    }
  }
  return target != nullptr;
}

base::OnceClosure SpacesBar::TakeTabs(std::vector<tabs::TabHandle> tabs) {
  if (drop_button_ == new_space_button_) {
    return base::BindOnce(&WindowSpaces::ShowNewSpaceEditor, spaces_,
                          std::move(tabs));
  }
  return base::BindOnce(&WindowSpaces::MoveTabsTo, spaces_,
                        drop_button_->space(), std::move(tabs));
}

void SpacesBar::OnSpacesChanged() {
  UpdateButtons();
  UpdateHeader();
  // The views of the tabs may not have followed the model yet.
  UpdateTabs();
  UpdateTabsSoon();
  if (slider_) {
    slider_->Prepare();
  }
}

void SpacesBar::OnMenuClosed() {
  tab_strip_lock_.reset();
}

void SpacesBar::SetStacked(bool stacked) {
  if (stacked_ != stacked) {
    stacked_ = stacked;
    UpdateHeader();
    PreferredSizeChanged();
  }
}

void SpacesBar::AddBookmarksButton() {
  auto* const bookmarks = WindowBookmarks::From(&browser_.get());
  if (!bookmarks) {
    return;
  }
  bookmarks_button_ =
      AddChildView(std::make_unique<SpaceButton>(kBookmarkIcon));
  bookmarks_button_->SetCallback(base::BindRepeating(
      base::IgnoreResult(&ToggleBookmarks), base::Unretained(&browser_.get())));
  bookmarks_button_->GetViewAccessibility().SetRole(
      ax::mojom::Role::kToggleButton);
  bookmarks_subscription_ = bookmarks->RegisterChanged(base::BindRepeating(
      &SpacesBar::UpdateBookmarksButton, base::Unretained(this)));
  UpdateBookmarksButton();
}

void SpacesBar::UpdateBookmarksButton() {
  const auto* const bookmarks = WindowBookmarks::From(&browser_.get());
  const bool is_open = bookmarks->IsOpen();
  bookmarks_button_->SetActive(is_open);
  bookmarks_button_->SetName(l10n_util::GetStringUTF16(
      is_open ? IDS_MUNKIN_BOOKMARKS_HIDE : IDS_MUNKIN_BOOKMARKS_SHOW));
  bookmarks_button_->GetViewAccessibility().SetCheckedState(
      is_open ? ax::mojom::CheckedState::kTrue
              : ax::mojom::CheckedState::kFalse);
  if (bookmarks_button_->GetVisible() != bookmarks->HasButton()) {
    bookmarks_button_->SetVisible(bookmarks->HasButton());
    PreferredSizeChanged();
  }
}

void SpacesBar::AddTabGroupsButton() {
  if (!tab_groups::SavedTabGroupUtils::IsEnabledForProfile(
          browser_->GetProfile())) {
    return;
  }
  tab_groups_button_ =
      AddChildView(std::make_unique<SpaceButton>(kGridViewIcon));
  tab_groups_button_->SetButtonController(
      std::make_unique<views::MenuButtonController>(
          tab_groups_button_,
          base::BindRepeating(&SpacesBar::ShowTabGroups,
                              base::Unretained(this)),
          std::make_unique<views::Button::DefaultButtonControllerDelegate>(
              tab_groups_button_)));
  tab_groups_button_->SetName(
      l10n_util::GetStringUTF16(IDS_SAVED_TAB_GROUPS_MENU));
}

void SpacesBar::ShowTabGroups() {
  if (tab_groups_menu_ && tab_groups_menu_->IsShowing()) {
    return;
  }
  tab_groups_menu_ = std::make_unique<tab_groups::STGEverythingMenu>(
      static_cast<views::MenuButtonController*>(
          tab_groups_button_->button_controller()),
      &browser_.get(),
      tab_groups::STGEverythingMenu::MenuContext::kVerticalTabStrip);
  tab_groups_menu_->RunMenu();
}

void SpacesBar::UpdateButtons() {
  if (!spaces_) {
    return;
  }
  const SpacesService& service = spaces_->service();
  const std::vector<Space>& spaces = service.spaces();
  const size_t old_count = buttons_.size();
  if (buttons_.size() > spaces.size()) {
    HighlightAt(std::nullopt);
  }
  while (buttons_.size() > spaces.size()) {
    RemoveChildViewT(std::exchange(buttons_.back(), nullptr).get());
    buttons_.pop_back();
  }
  while (buttons_.size() < spaces.size()) {
    auto* const button =
        AddChildViewAt(std::make_unique<SpaceButton>(vector_icons::kHomeIcon),
                       buttons_.size());
    button->SetCallback(base::BindRepeating(
        [](SpacesBar* bar, SpaceButton* button) {
          if (bar->spaces_) {
            // The button may be reused for another space meanwhile.
            const std::string space = button->space();
            bar->spaces_->SwitchTo(space);
          }
        },
        base::Unretained(this), base::Unretained(button)));
    button->set_context_menu_controller(this);
    buttons_.push_back(button);
  }
  for (size_t i = 0; i < spaces.size(); ++i) {
    buttons_[i]->Update(spaces[i], service.GetDisplayName(i),
                        spaces[i].id == spaces_->active_space());
  }
  if (old_count != buttons_.size()) {
    PreferredSizeChanged();
  }
  InvalidateLayout();
}

void SpacesBar::UpdateHeader() {
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(&browser_.get());
  TabStripRegionView* const region =
      browser_view ? browser_view->tab_strip_view() : nullptr;
  auto* const tab_strip =
      region && region->Contains(this)
          ? views::AsViewClass<TabStripView>(region->GetTabStripView())
          : nullptr;
  if (!spaces_ || !tab_strip) {
    return;
  }
  SpaceHeader* header = SpaceHeader::FindIn(tab_strip);
  if (!header) {
    // The focus goes through it before the tabs.
    header = tab_strip->AddChildViewAt(
        std::make_unique<SpaceHeader>(base::BindRepeating(
            [](SpacesBar* bar, const gfx::Rect& anchor,
               const ui::Event& event) {
              if (bar->spaces_) {
                bar->ShowMenu(bar->spaces_->active_space(), anchor,
                              ui::GetMenuSourceTypeForEvent(event));
              }
            },
            base::Unretained(this))),
        tab_strip->GetIndexOf(tab_strip->unpinned_tabs_scroll_view()).value());
    header->SetDoubleClickCallback(base::BindRepeating(
        [](SpacesBar* bar) {
          if (bar->spaces_) {
            bar->spaces_->ShowSpaceEditor(bar->spaces_->active_space());
          }
        },
        base::Unretained(this)));
    header->set_context_menu_controller(this);
  }
  const SpacesService& service = spaces_->service();
  const size_t index = service.GetIndex(spaces_->active_space()).value_or(0);
  header->SetTitle(service.GetDisplayName(index));
  header->SetVisible(!stacked_ && service.spaces().size() > 1);
}

void SpacesBar::UpdateTabs() {
  UpdateListedTabs(&browser_.get());
}

void SpacesBar::UpdateTabsSoon() {
  weak_factory_.InvalidateWeakPtrs();
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<SpacesBar> bar) {
                       if (bar) {
                         bar->UpdateHeader();
                         bar->UpdateTabs();
                         bar->ScrollToActiveTab();
                         if (bar->slider_) {
                           bar->slider_->Start();
                         }
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

void SpacesBar::ScrollToActiveTab() {
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(&browser_.get());
  TabStripRegionView* const region =
      browser_view ? browser_view->tab_strip_view() : nullptr;
  if (!spaces_ || scrolled_space_ == spaces_->active_space() || !region ||
      !region->Contains(this)) {
    return;
  }
  scrolled_space_ = spaces_->active_space();
  if (auto* const tab_strip =
          views::AsViewClass<TabStripView>(region->GetTabStripView())) {
    tab_strip->OnActiveTabChanged(browser_->GetTabStripModel()->GetActiveTab());
  }
}

int SpacesBar::GetButtonCount() const {
  return std::ranges::count_if(children(), &views::View::GetVisible);
}

int SpacesBar::GetColumns(int width) const {
  const int columns = (width + kGap) / (GetButtonSize() + kGap);
  return stacked_ ? 1 : std::clamp(columns, 1, GetButtonCount());
}

BEGIN_METADATA(SpacesBar)
END_METADATA

}  // namespace munkin
