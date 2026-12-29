// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/folders/folder_header.h"

#include <algorithm>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/i18n/number_formatting.h"
#include "base/time/time.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/layout_constants.h"
#include "chrome/browser/ui/munkin/folders/folder_list.h"
#include "chrome/browser/ui/munkin/folders/folders.h"
#include "chrome/browser/ui/munkin/icons/vector_icons.h"
#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/strip/strips.h"
#include "chrome/browser/ui/tabs/tab_group_theme.h"
#include "chrome/grit/generated_resources.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/paint_vector_icon.h"
#include "ui/gfx/scoped_canvas.h"
#include "ui/gfx/vector_icon_types.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/layout/flex_layout_types.h"
#include "ui/views/style/typography.h"
#include "ui/views/view.h"
#include "ui/views/view_class_properties.h"
#include "ui/views/widget/widget.h"

namespace munkin {

namespace {

constexpr int kDotSize = 6;
constexpr int kDotGap = 5;
constexpr int kIconSize = 16;
constexpr int kTitleGap = 7;
constexpr int kCountGap = 6;
constexpr int kStripButtonSize = 20;
constexpr SkAlpha kCountAlpha = 0xA0;
constexpr SkAlpha kStripButtonAlpha = 0x24;

// How long the mouse has to stay over a closed folder to open its list.
constexpr base::TimeDelta kShowDelay = base::Milliseconds(350);

bool IsFrameActive(const views::View* view) {
  return view->GetWidget() && view->GetWidget()->ShouldPaintAsActive();
}

}  // namespace

// The icon of a folder after a dot with its colour. Where there isn't room for
// both, the icon has the colour.
class FolderMark : public views::View {
  METADATA_HEADER(FolderMark, views::View)

 public:
  FolderMark() { SetCanProcessEventsWithinSubtree(false); }

  void Update(const gfx::VectorIcon& icon, SkColor color, SkColor foreground) {
    icon_ = &icon;
    color_ = color;
    foreground_ = foreground;
    SchedulePaint();
  }

  // views::View:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(kDotSize + kDotGap + kIconSize, kIconSize);
  }
  gfx::Size GetMinimumSize() const override {
    return gfx::Size(kIconSize, kIconSize);
  }
  void OnPaint(gfx::Canvas* canvas) override {
    views::View::OnPaint(canvas);
    if (!icon_) {
      return;
    }
    const bool has_dot = width() >= kDotSize + kDotGap + kIconSize;
    if (has_dot) {
      cc::PaintFlags flags;
      flags.setAntiAlias(true);
      flags.setColor(color_);
      canvas->DrawCircle(
          gfx::PointF(GetMirroredXInView(0) +
                          (base::i18n::IsRTL() ? -1 : 1) * kDotSize / 2.0f,
                      height() / 2.0f),
          kDotSize / 2.0f, flags);
    }
    gfx::ScopedCanvas scoped_canvas(canvas);
    canvas->Translate(
        {GetMirroredXWithWidthInView(width() - kIconSize, kIconSize),
         (height() - kIconSize) / 2});
    gfx::PaintVectorIcon(canvas, *icon_, kIconSize,
                         has_dot ? foreground_ : color_);
  }

 private:
  raw_ptr<const gfx::VectorIcon> icon_ = nullptr;
  SkColor color_ = SK_ColorTRANSPARENT;
  SkColor foreground_ = SK_ColorTRANSPARENT;
};

BEGIN_METADATA(FolderMark)
END_METADATA

FolderHeader::FolderHeader(BrowserWindowInterface* browser,
                           views::View* header,
                           views::Label* title)
    : browser_(*browser), header_(*header), title_(*title) {
  const size_t index = *header->GetIndexOf(title);
  auto count = std::make_unique<views::Label>(std::u16string(),
                                              views::style::CONTEXT_LABEL,
                                              views::style::STYLE_BODY_5);
  count->SetAutoColorReadabilityEnabled(false);
  count->SetSubpixelRenderingEnabled(false);
  count->SetCanProcessEventsWithinSubtree(false);
  count->SetProperty(views::kMarginsKey, gfx::Insets::TLBR(0, kCountGap, 0, 0));
  count_ = header->AddChildViewAt(std::move(count), index + 1);

  auto strip_button = std::make_unique<views::ImageButton>(
      base::BindRepeating(&FolderHeader::ToggleStrip, base::Unretained(this)));
  strip_button->SetPreferredSize(gfx::Size(kStripButtonSize, kStripButtonSize));
  strip_button->SetImageHorizontalAlignment(views::ImageButton::ALIGN_CENTER);
  strip_button->SetImageVerticalAlignment(views::ImageButton::ALIGN_MIDDLE);
  strip_button->SetProperty(views::kMarginsKey,
                            gfx::Insets::TLBR(0, kCountGap, 0, 0));
  strip_button->SetProperty(
      views::kFlexBehaviorKey,
      views::FlexSpecification(views::MinimumFlexSizeRule::kPreferredSnapToZero,
                               views::MaximumFlexSizeRule::kPreferred));
  views::InstallRoundRectHighlightPathGenerator(
      strip_button.get(), gfx::Insets(),
      GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius) / 2);
  views::FocusRing::Install(strip_button.get());
  strip_button->SetVisible(false);
  strip_button_ = header->AddChildViewAt(std::move(strip_button), index + 2);

  auto mark = std::make_unique<FolderMark>();
  mark->SetProperty(views::kFlexBehaviorKey,
                    views::FlexSpecification(
                        views::MinimumFlexSizeRule::kPreferredSnapToMinimum,
                        views::MaximumFlexSizeRule::kPreferred));
  mark_ = header->AddChildViewAt(std::move(mark), index);
  title->SetProperty(views::kMarginsKey, gfx::Insets::TLBR(0, kTitleGap, 0, 0));
  // Nothing opaque is painted behind it.
  title->SetSubpixelRenderingEnabled(false);
}

FolderHeader::~FolderHeader() {
  HideList();
}

void FolderHeader::Update(const tab_groups::TabGroupId& group,
                          tab_groups::TabGroupColorId color,
                          bool is_closed,
                          bool is_button_shown,
                          SkColor foreground) {
  const ui::ColorProvider* const colors = header_->GetColorProvider();
  if (!colors) {
    return;
  }
  group_ = group;
  is_closed_ = is_closed;
  if (!is_closed) {
    HideList();
  }

  const std::string icon = Folders::GetIcon(group);
  mark_->Update(!icon.empty() ? *GetSpaceIcon(icon).icon
                : is_closed   ? vector_icons::kFolderFlippableIcon
                              : vector_icons::kFolderOpenIcon,
                colors->GetColor(GetTabGroupTabStripColorId(
                    color, IsFrameActive(&header_.get()))),
                foreground);

  if (title_->GetText().empty()) {
    title_->SetText(l10n_util::GetStringUTF16(IDS_MUNKIN_FOLDERS_UNNAMED));
  }
  count_->SetText(base::FormatNumber(Folders::GetLook(group).tab_count));
  count_->SetEnabledColor(SkColorSetA(foreground, kCountAlpha));
  count_->SetVisible(is_closed && !is_button_shown);

  const bool is_strip = Folders::IsStrip(group);
  strip_button_->SetVisible(Strips::AreEnabled(&browser_.get()) &&
                            (is_strip || is_button_shown));
  strip_button_->SetImageModel(
      views::Button::STATE_NORMAL,
      ui::ImageModel::FromVectorIcon(
          kStripIcon,
          is_strip ? foreground : SkColorSetA(foreground, kCountAlpha),
          kIconSize));
  strip_button_->SetBackground(
      is_strip
          ? views::CreateRoundedRectBackground(
                SkColorSetA(foreground, kStripButtonAlpha),
                GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius) / 2)
          : nullptr);
  const std::u16string strip_name = l10n_util::GetStringUTF16(
      is_strip ? IDS_MUNKIN_STRIP_STOP : IDS_MUNKIN_STRIP_SHOW);
  strip_button_->SetTooltipText(strip_name);
  strip_button_->GetViewAccessibility().SetName(strip_name);
}

void FolderHeader::OnMouseEntered() {
  if (list_) {
    list_->KeepOpen();
  } else if (is_closed_ && !show_timer_.IsRunning()) {
    show_timer_.Start(
        FROM_HERE, kShowDelay,
        base::BindOnce(&FolderHeader::ShowList, base::Unretained(this)));
  }
}

void FolderHeader::OnMouseExited() {
  show_timer_.Stop();
  if (list_) {
    list_->CloseSoon();
  }
}

void FolderHeader::HideList() {
  show_timer_.Stop();
  if (list_) {
    std::exchange(list_, nullptr)->Close();
  }
}

void FolderHeader::ShowList() {
  if (is_closed_ && group_ && header_->GetWidget() && !list_) {
    list_ = FolderList::Show(&browser_.get(), &header_.get(), *group_);
  }
}

void FolderHeader::ToggleStrip() {
  if (group_) {
    HideList();
    Strips::Toggle(&browser_.get(), *group_);
  }
}

SkColor GetFolderTextColor(const views::View* view) {
  return view->GetColorProvider()->GetColor(
      IsFrameActive(view) ? kColorTabForegroundInactiveFrameActive
                          : kColorTabForegroundInactiveFrameInactive);
}

void SetFolderBackground(views::View* view, bool is_highlighted) {
  view->SetBackground(
      is_highlighted
          ? views::CreateRoundedRectBackground(
                IsFrameActive(view)
                    ? kColorTabBackgroundInactiveHoverFrameActive
                    : kColorTabBackgroundInactiveHoverFrameInactive,
                GetLayoutConstant(LayoutConstant::kVerticalTabCornerRadius))
          : nullptr);
}

}  // namespace munkin
