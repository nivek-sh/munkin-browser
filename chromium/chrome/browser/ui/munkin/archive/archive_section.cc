// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/archive/archive_section.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/number_formatting.h"
#include "base/strings/strcat.h"
#include "base/time/time.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/archive/archive_icon.h"
#include "chrome/browser/ui/munkin/archive/archive_menu.h"
#include "chrome/browser/ui/munkin/archive/archive_service.h"
#include "chrome/browser/ui/munkin/spaces/space_slider.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/munkin/spaces/window_spaces.h"
#include "chrome/browser/ui/tabs/vertical_tab_strip_state_controller.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/tabs/shared/tab_strip_flat_edge_button.h"
#include "chrome/grit/generated_resources.h"
#include "components/url_formatter/url_formatter.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/l10n/time_format.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/base/mojom/menu_source_type.mojom.h"
#include "ui/base/window_open_disposition.h"
#include "ui/base/window_open_disposition_utils.h"
#include "ui/compositor/layer.h"
#include "ui/events/event.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/size.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/menu/menu_runner.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/view_utils.h"

namespace munkin {

namespace {

constexpr int kGap = 2;
constexpr int kBottomGap = 6;
constexpr int kRowGap = 1;
constexpr int kIconSize = 16;
constexpr int kIconPadding = 7;

constexpr size_t kFirstRows = 10;
constexpr size_t kMoreRows = 25;
// The ones that are always in sight, however many tabs there are.
constexpr size_t kMinVisibleRows = 5;

// What's archived stands out less than the tabs.
constexpr float kTextOpacity = 0.75f;
constexpr float kIconOpacity = 0.6f;

enum MenuCommand { kReopen, kDelete };

int GetRowHeight() {
  return GetLayoutConstant(LayoutConstant::kBookmarkBarButtonHeight);
}

int GetHeightOf(size_t rows) {
  return static_cast<int>(rows) * (GetRowHeight() + kRowGap);
}

// Its rows have the same height, so there's no need for a layout manager.
class RowList : public views::View {
  METADATA_HEADER(RowList, views::View)

 public:
  void OnRowsChanged() {
    PreferredSizeChanged();
    InvalidateLayout();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        available_size.width().value_or(0),
        GetHeightOf(std::ranges::count_if(children(), &View::GetVisible)));
  }
  void Layout(PassKey) override {
    size_t index = 0;
    for (views::View* child : children()) {
      if (child->GetVisible()) {
        child->SetBounds(0, GetHeightOf(index++), width(), GetRowHeight());
      }
    }
  }
};

BEGIN_METADATA(RowList)
END_METADATA

}  // namespace

// A line of the section, with something short at the end, like how old it is.
class ArchiveRow : public TabStripFlatEdgeButton {
  METADATA_HEADER(ArchiveRow, TabStripFlatEdgeButton)

 public:
  ArchiveRow() {
    SetCornerRadius(
        GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius));
    SetForegroundColorId(kColorNewTabButtonCRForegroundFrameActive);
    SetHorizontalAlignment(gfx::ALIGN_LEFT);
    SetIconSize(kIconSize);
    SetImageLabelSpacing(kIconPadding);
    SetShouldShowLabel(true);
    SetPaintTransparent(true);
    label()->layer()->SetOpacity(kTextOpacity);

    detail_ = AddChildView(std::make_unique<views::Label>());
    detail_->SetCanProcessEventsWithinSubtree(false);
    detail_->SetEnabledColor(kColorNewTabButtonCRForegroundFrameActive);
    detail_->SetAutoColorReadabilityEnabled(false);
    detail_->SetSubpixelRenderingEnabled(false);
    detail_->SetPaintToLayer();
    detail_->SetSkipSubpixelRenderingOpacityCheck(true);
    detail_->layer()->SetFillsBoundsOpaquely(false);
    detail_->layer()->SetOpacity(kTextOpacity);
    detail_->GetViewAccessibility().SetIsIgnored(true);
  }

  void SetTexts(const std::u16string& text, const std::u16string& detail) {
    detail_->SetText(detail);
    const int padding =
        GetLayoutConstant(LayoutConstant::kTabHorizontalPadding);
    const int detail_width = detail_->GetPreferredSize().width();
    const auto insets = gfx::Insets::TLBR(
        0, padding, 0,
        detail.empty() ? padding : padding + detail_width + kIconPadding);
    SetLabelInsets(insets, insets);
    SetLabelText(text);
    accessible_name_ =
        detail.empty() ? text : base::StrCat({text, u", ", detail});
    GetViewAccessibility().SetName(accessible_name_);
    InvalidateLayout();
  }

  void SetIcon(const ui::ImageModel& icon) {
    // It may have been a vector icon, which has an image for each state.
    for (const auto state :
         {views::Button::STATE_NORMAL, views::Button::STATE_HOVERED,
          views::Button::STATE_PRESSED, views::Button::STATE_DISABLED}) {
      SetImageModel(state, icon);
    }
    SetIconOpacity(kIconOpacity);
  }

  void set_item(const std::string& item) { item_ = item; }
  const std::string& item() const { return item_; }

  // views::View:
  void Layout(PassKey) override {
    LayoutSuperclass<TabStripFlatEdgeButton>(this);
    const gfx::Size size = detail_->GetPreferredSize();
    const int padding =
        GetLayoutConstant(LayoutConstant::kTabHorizontalPadding);
    detail_->SetBounds(width() - padding - size.width(),
                       (height() - size.height()) / 2, size.width(),
                       size.height());
    // The button gives its text as the name when there's room to show it.
    GetViewAccessibility().SetName(accessible_name_);
  }

 private:
  std::u16string accessible_name_;
  std::string item_;
  raw_ptr<views::Label> detail_ = nullptr;
};

BEGIN_METADATA(ArchiveRow)
END_METADATA

ArchiveSection::ArchiveSection(BrowserWindowInterface* browser,
                               ArchiveService* service,
                               WindowSpaces* spaces)
    : browser_(*browser),
      service_(service->GetWeakPtr()),
      spaces_(spaces ? spaces->GetWeakPtr() : nullptr),
      max_rows_(kFirstRows) {
  SetProperty(kSlidesWithSpacesKey, true);

  header_ = AddChildView(std::make_unique<ArchiveRow>());
  header_->SetCallback(
      base::BindRepeating(&ArchiveSection::ToggleOpen, base::Unretained(this)));
  header_->set_context_menu_controller(this);

  scroll_view_ = AddChildView(std::make_unique<views::ScrollView>(
      views::ScrollView::ScrollWithLayers::kEnabled));
  scroll_view_->SetBackgroundColor(std::nullopt);
  scroll_view_->SetDrawOverflowIndicator(false);
  scroll_view_->ClipHeightTo(0, std::numeric_limits<int>::max());
  scroll_view_->SetHorizontalScrollBarMode(
      views::ScrollView::ScrollBarMode::kDisabled);
  // Over the rows, and only while it's in use.
  scroll_view_->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
      views::ScrollBar::Orientation::kVertical));
  list_ = scroll_view_->SetContents(std::make_unique<RowList>());

  more_row_ = list_->AddChildView(std::make_unique<ArchiveRow>());
  more_row_->SetCallback(
      base::BindRepeating(&ArchiveSection::ShowMore, base::Unretained(this)));

  auto* const tab_strip_state =
      tabs::VerticalTabStripStateController::From(browser);
  const auto on_collapse_changed = base::BindRepeating(
      [](ArchiveSection* section, tabs::VerticalTabStripCollapseState state) {
        section->is_strip_expanded_ =
            state == tabs::VerticalTabStripCollapseState::kExpanded;
        section->Update();
      },
      base::Unretained(this));
  on_collapse_changed.Run(tab_strip_state->GetCollapseState());
  collapse_subscription_ =
      tab_strip_state->RegisterOnCollapseChanged(on_collapse_changed);
  archive_subscription_ = service->RegisterChanged(
      base::BindRepeating(&ArchiveSection::Update, base::Unretained(this)));
  if (spaces) {
    spaces_subscription_ = spaces->RegisterChanged(
        base::BindRepeating(&ArchiveSection::Update, base::Unretained(this)));
  }
}

ArchiveSection::~ArchiveSection() = default;

// static
void ArchiveSection::AddTo(views::View* parent,
                           BrowserWindowInterface* browser) {
  ArchiveService* const service =
      ArchiveServiceFactory::GetForProfile(browser->GetProfile());
  if (!service ||
      browser->GetType() != BrowserWindowInterface::Type::TYPE_NORMAL) {
    return;
  }
  SpacesService* const spaces =
      SpacesServiceFactory::GetForProfile(browser->GetProfile());
  auto section = std::make_unique<ArchiveSection>(
      browser, service, spaces ? spaces->GetOrCreate(browser) : nullptr);
  const int padding =
      GetLayoutConstant(LayoutConstant::kVerticalTabStripHorizontalPadding);
  section->SetProperty(views::kMarginsKey,
                       gfx::Insets::TLBR(kGap, padding, kBottomGap, padding));
  // It leaves room for the tabs, and scrolls by itself.
  section->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::LayoutOrientation::kVertical,
                               views::MinimumFlexSizeRule::kScaleToMinimum,
                               views::MaximumFlexSizeRule::kPreferred));
  parent->AddChildView(std::move(section));
}

gfx::Size ArchiveSection::CalculatePreferredSize(
    const views::SizeBounds& available_size) const {
  return gfx::Size(
      available_size.width().value_or(0),
      GetRowHeight() +
          (is_open_ ? kRowGap + list_->GetPreferredSize().height() : 0));
}

gfx::Size ArchiveSection::GetMinimumSize() const {
  const size_t rows = is_open_ ? std::min(rows_.size(), kMinVisibleRows) : 0;
  return gfx::Size(0, GetRowHeight() + kRowGap + GetHeightOf(rows));
}

void ArchiveSection::Layout(PassKey) {
  header_->SetBounds(0, 0, width(), GetRowHeight());
  const int top = GetRowHeight() + kRowGap;
  scroll_view_->SetBounds(0, top, width(), std::max(0, height() - top));
}

void ArchiveSection::ShowContextMenuForViewImpl(
    views::View* source,
    const gfx::Point& point,
    ui::mojom::MenuSourceType source_type) {
  if (!service_) {
    return;
  }
  menu_runner_.reset();
  if (source == header_) {
    menu_ =
        std::make_unique<ArchiveMenu>(&browser_.get(), service_.get(),
                                      GetSpace(), ArchiveMenu::Items::kHidden);
  } else {
    menu_item_ = views::AsViewClass<ArchiveRow>(source)->item();
    menu_ = std::make_unique<ui::SimpleMenuModel>(this);
    menu_->AddItemWithStringId(kReopen, IDS_MUNKIN_ARCHIVE_REOPEN);
    menu_->AddSeparator(ui::NORMAL_SEPARATOR);
    menu_->AddItemWithStringId(kDelete, IDS_MUNKIN_ARCHIVE_DELETE);
  }
  menu_runner_ = std::make_unique<views::MenuRunner>(
      menu_.get(), views::MenuRunner::CONTEXT_MENU,
      base::BindRepeating(&ArchiveSection::OnMenuClosed,
                          base::Unretained(this)));
  tab_strip_lock_ =
      BrowserView::GetBrowserViewForBrowser(&browser_.get())
          ->tab_strip_view()
          ->GetExpandOnHoverLock(ExpandOnHoverLockType::kKeepCurrentState);
  menu_runner_->RunMenuAt(GetWidget(), nullptr, gfx::Rect(point, gfx::Size()),
                          views::MenuAnchorPosition::kTopLeft, source_type);
}

void ArchiveSection::ExecuteCommand(int command_id, int event_flags) {
  if (!service_) {
    return;
  }
  // The item may be gone by now, and then nothing happens.
  if (command_id == kReopen) {
    service_->Open(menu_item_, &browser_.get(), ArchiveService::Show::kNow);
  } else {
    service_->Delete(menu_item_);
  }
}

std::string ArchiveSection::GetSpace() const {
  return spaces_ ? spaces_->active_space() : std::string();
}

void ArchiveSection::Update() {
  if (!service_) {
    return;
  }
  const std::string space = GetSpace();
  if (space != shown_space_) {
    shown_space_ = space;
    max_rows_ = kFirstRows;
    scroll_view_->ScrollToOffset(gfx::PointF());
  }
  const std::vector<const ArchivedItem*> items = service_->GetItems(space);
  SetVisible(is_strip_expanded_ && !items.empty());

  const std::u16string count =
      base::FormatNumber(static_cast<int64_t>(items.size()));
  header_->SetTexts(l10n_util::GetStringUTF16(IDS_MUNKIN_ARCHIVE_TITLE), count);
  header_->UpdateIcon(ui::ImageModel::FromVectorIcon(
      is_open_ ? vector_icons::kKeyboardArrowDownIcon
               : vector_icons::kKeyboardArrowRightFlippableIcon));
  if (is_open_) {
    header_->GetViewAccessibility().SetIsExpanded();
  } else {
    header_->GetViewAccessibility().SetIsCollapsed();
  }

  const size_t row_count = is_open_ ? std::min(items.size(), max_rows_) : 0;
  while (rows_.size() > row_count) {
    list_->RemoveChildViewT(std::exchange(rows_.back(), nullptr).get());
    rows_.pop_back();
  }
  while (rows_.size() < row_count) {
    // The one that shows more stays at the end.
    ArchiveRow* const row =
        list_->AddChildViewAt(std::make_unique<ArchiveRow>(), rows_.size());
    row->SetCallback(base::BindRepeating(&ArchiveSection::OnRowPressed,
                                         base::Unretained(this),
                                         base::Unretained(row)));
    row->SetTriggerableEventFlags(ui::EF_LEFT_MOUSE_BUTTON |
                                  ui::EF_MIDDLE_MOUSE_BUTTON);
    row->set_context_menu_controller(this);
    rows_.push_back(row);
  }
  const base::Time now = base::Time::Now();
  for (size_t i = 0; i < row_count; ++i) {
    const ArchivedItem& item = *items[i];
    const std::u16string name = GetArchivedItemName(item);
    rows_[i]->set_item(item.id);
    rows_[i]->SetTexts(
        name, ui::TimeFormat::Simple(
                  ui::TimeFormat::FORMAT_DURATION, ui::TimeFormat::LENGTH_SHORT,
                  std::max(now - item.last_used, base::Minutes(1))));
    rows_[i]->SetIcon(GetArchivedItemIcon(item));
    rows_[i]->SetTooltipText(
        item.type == ArchivedItem::Type::kTab
            ? base::StrCat({name, u"\n", url_formatter::FormatUrl(item.url)})
            : name);
  }
  const size_t hidden_rows = items.size() - row_count;
  more_row_->SetVisible(is_open_ && hidden_rows > 0);
  more_row_->SetTexts(
      l10n_util::GetStringFUTF16(IDS_MUNKIN_ARCHIVE_SHOW_MORE,
                                 base::FormatNumber(static_cast<int64_t>(
                                     std::min(hidden_rows, kMoreRows)))),
      std::u16string());

  static_cast<RowList*>(list_)->OnRowsChanged();
  PreferredSizeChanged();
}

void ArchiveSection::ToggleOpen() {
  is_open_ = !is_open_;
  max_rows_ = kFirstRows;
  Update();
}

void ArchiveSection::ShowMore() {
  max_rows_ += kMoreRows;
  Update();
}

void ArchiveSection::OnRowPressed(ArchiveRow* row, const ui::Event& event) {
  if (service_) {
    // Opening it removes the row.
    const std::string item = row->item();
    service_->Open(item, &browser_.get(),
                   ui::DispositionFromEventFlags(event.flags()) ==
                           WindowOpenDisposition::kNewBackgroundTab
                       ? ArchiveService::Show::kInBackground
                       : ArchiveService::Show::kNow);
  }
}

void ArchiveSection::OnMenuClosed() {
  tab_strip_lock_.reset();
}

BEGIN_METADATA(ArchiveSection)
END_METADATA

}  // namespace munkin
