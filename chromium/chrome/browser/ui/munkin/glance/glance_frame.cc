// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/glance/glance_frame.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "base/functional/bind.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "chrome/browser/ui/exclusive_access/exclusive_access_manager.h"
#include "chrome/browser/ui/exclusive_access/fullscreen_controller.h"
#include "chrome/browser/ui/munkin/strip/strip_layout.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "chrome/grit/generated_resources.h"
#include "components/tabs/public/split_tab_data.h"
#include "components/tabs/public/tab_interface.h"
#include "components/url_formatter/elide_url.h"
#include "components/vector_icons/vector_icons.h"
#include "content/public/browser/web_contents.h"
#include "third_party/skia/include/core/SkRRect.h"
#include "ui/accessibility/ax_enums.mojom.h"
#include "ui/aura/scoped_window_event_targeting_blocker.h"
#include "ui/base/accelerators/accelerator.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/image_model.h"
#include "ui/compositor/layer.h"
#include "ui/compositor/layer_solid_color.h"
#include "ui/compositor/scoped_layer_animation_settings.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/animation/animation.h"
#include "ui/gfx/canvas.h"
#include "ui/gfx/geometry/insets.h"
#include "ui/gfx/geometry/rrect_f.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "ui/gfx/shadow_value.h"
#include "ui/gfx/skia_paint_util.h"
#include "ui/gfx/text_constants.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/background.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/focus_ring.h"
#include "ui/views/controls/highlight_path_generator.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/native/native_view_host.h"
#include "ui/views/controls/webview/webview.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/munkin_corners.h"
#include "ui/views/style/typography.h"
#include "ui/views/widget/widget.h"
#include "url/origin.h"

namespace munkin {

namespace {

constexpr int kHeaderHeight = 34;
constexpr int kHeaderPadding = 14;
constexpr int kCornerRadius = 12;

constexpr int kButtonSize = 36;
constexpr int kButtonIconSize = 18;
constexpr int kButtonGap = 8;
// Between the buttons and the page, and the edge of the window.
constexpr int kButtonMargin = 10;

// The space around the glance, as a part of the one that it could take.
constexpr float kSideMargin = 0.1f;
constexpr int kMinSideMargin = kButtonSize + 2 * kButtonMargin;
constexpr float kEndMargin = 0.04f;
constexpr int kMinEndMargin = 16;
constexpr int kMaxEndMargin = 40;

constexpr int kShadowElevation = 16;
// What the shadow takes around the card.
constexpr int kShadowSize = 48;

constexpr float kDimOpacity = 0.45f;
constexpr base::TimeDelta kDimDuration = base::Milliseconds(120);

gfx::Rect GetCardBounds(const gfx::Rect& bounds) {
  const int side =
      std::max(kMinSideMargin,
               static_cast<int>(std::round(bounds.width() * kSideMargin)));
  const int end =
      std::clamp(static_cast<int>(std::round(bounds.height() * kEndMargin)),
                 kMinEndMargin, kMaxEndMargin);
  gfx::Rect card = bounds;
  card.Inset(gfx::Insets::VH(std::min(end, bounds.height() / 4),
                             std::min(side, bounds.width() / 4)));
  return card;
}

// The page of a base. It's only to look at.
class BaseView : public views::WebView {
  METADATA_HEADER(BaseView, views::WebView)

 public:
  BaseView() { SetVisible(false); }

  // views::WebView:
  void SetWebContents(content::WebContents* contents) override {
    views::WebView::SetWebContents(contents);
    SetFocusBehavior(FocusBehavior::NEVER);
  }
};

BEGIN_METADATA(BaseView)
END_METADATA

// One of the buttons next to the glance.
class RoundButton : public views::ImageButton {
  METADATA_HEADER(RoundButton, views::ImageButton)

 public:
  RoundButton(const gfx::VectorIcon& icon,
              int name_id,
              PressedCallback callback)
      : views::ImageButton(std::move(callback)) {
    const std::u16string name = l10n_util::GetStringUTF16(name_id);
    SetTooltipText(name);
    GetViewAccessibility().SetName(name);
    SetPreferredSize(gfx::Size(kButtonSize, kButtonSize));
    SetImageHorizontalAlignment(ALIGN_CENTER);
    SetImageVerticalAlignment(ALIGN_MIDDLE);
    SetImageModel(STATE_NORMAL,
                  ui::ImageModel::FromVectorIcon(icon, kColorToolbarButtonIcon,
                                                 kButtonIconSize));
    const int radius = GetFullCornerRadius(gfx::Size(kButtonSize, kButtonSize));
    views::InstallRoundRectHighlightPathGenerator(this, gfx::Insets(), radius);
    views::FocusRing::Install(this);
    UpdateLook();
  }

  // views::ImageButton:
  void StateChanged(ButtonState old_state) override {
    views::ImageButton::StateChanged(old_state);
    UpdateLook();
  }

 private:
  void UpdateLook() {
    const bool is_hovered =
        GetState() == STATE_HOVERED || GetState() == STATE_PRESSED;
    SetBackground(views::CreateRoundedRectBackground(
        is_hovered ? kColorToolbarButtonBackgroundHighlightedDefault
                   : kColorToolbar,
        GetFullCornerRadius(gfx::Size(kButtonSize, kButtonSize))));
  }
};

BEGIN_METADATA(RoundButton)
END_METADATA

}  // namespace

// Darkens the page of the base, and closes the glance when it's clicked.
class GlanceFrame::Dim : public views::View {
  METADATA_HEADER(Dim, views::View)

 public:
  explicit Dim(base::RepeatingClosure clicked_callback)
      : clicked_callback_(std::move(clicked_callback)) {
    SetPaintToLayer(ui::LayerType::LAYER_SOLID_COLOR);
    layer()->AsSolidColor()->SetColor(SkColors::kBlack);
    layer()->SetOpacity(kDimOpacity);
  }

  void FadeIn() {
    if (!gfx::Animation::ShouldRenderRichAnimation()) {
      return;
    }
    layer()->SetOpacity(0.f);
    ui::ScopedLayerAnimationSettings settings(layer()->GetAnimator());
    settings.SetTransitionDuration(kDimDuration);
    layer()->SetOpacity(kDimOpacity);
  }

  // views::View:
  bool OnMousePressed(const ui::MouseEvent& event) override { return true; }
  void OnMouseReleased(const ui::MouseEvent& event) override {
    if (event.IsOnlyLeftMouseButton() &&
        GetLocalBounds().Contains(event.location())) {
      clicked_callback_.Run();
    }
  }
  void OnGestureEvent(ui::GestureEvent* event) override {
    if (event->type() == ui::EventType::kGestureTap) {
      event->SetHandled();
      clicked_callback_.Run();
    }
  }

 private:
  const base::RepeatingClosure clicked_callback_;
};

BEGIN_METADATA(GlanceFrame, Dim)
END_METADATA

// What's behind the page of the glance, with its address above. Its bounds have
// room for the shadow.
class GlanceFrame::Card : public views::View {
  METADATA_HEADER(Card, views::View)

 public:
  Card() {
    SetPaintToLayer();
    layer()->SetFillsBoundsOpaquely(false);
    address_ = AddChildView(std::make_unique<views::Label>(
        std::u16string(), views::style::CONTEXT_LABEL,
        views::style::STYLE_BODY_4_MEDIUM));
    address_->SetHorizontalAlignment(gfx::ALIGN_CENTER);
    // The end of a domain says whose it is.
    address_->SetElideBehavior(gfx::ELIDE_HEAD);
    address_->SetBackgroundColor(kColorToolbar);
    address_->SetEnabledColor(kColorToolbarText);
    // The layer isn't opaque because of the shadow, but the header is.
    address_->SetSkipSubpixelRenderingOpacityCheck(true);
  }

  void SetAddress(const std::u16string& address) { address_->SetText(address); }

  // views::View:
  void Layout(PassKey) override {
    gfx::Rect header = GetContentsBounds();
    header.Inset(kShadowSize);
    header.set_height(kHeaderHeight);
    header.Inset(gfx::Insets::VH(0, kHeaderPadding));
    address_->SetBoundsRect(header);
  }
  void OnPaint(gfx::Canvas* canvas) override {
    gfx::Rect card = GetLocalBounds();
    card.Inset(kShadowSize);
    cc::PaintFlags flags;
    flags.setAntiAlias(true);
    flags.setColor(GetColorProvider()->GetColor(kColorToolbar));
    flags.setLooper(gfx::CreateShadowDrawLooper(
        gfx::ShadowValue::MakeMdShadowValues(kShadowElevation)));
    canvas->DrawRoundRect(gfx::RectF(card), GetCornerRadius(kCornerRadius),
                          flags);
  }

 private:
  raw_ptr<views::Label> address_ = nullptr;
};

BEGIN_METADATA(GlanceFrame, Card)
END_METADATA

GlanceFrame::GlanceFrame(BrowserWindowInterface* browser)
    : browser_(*browser), glances_(browser) {
  GetViewAccessibility().SetRole(ax::mojom::Role::kGroup);
  GetViewAccessibility().SetName(
      l10n_util::GetStringUTF16(IDS_MUNKIN_GLANCE_TITLE));
  SetVisible(false);

  for (int i = 0; i < 2; ++i) {
    base_views_.push_back(AddChildView(std::make_unique<BaseView>()));
  }
  dim_ = AddChildView(std::make_unique<Dim>(
      base::BindRepeating(&WindowGlances::Close, base::Unretained(&glances_))));
  card_ = AddChildView(std::make_unique<Card>());

  auto buttons = std::make_unique<views::BoxLayoutView>();
  buttons->SetOrientation(views::BoxLayout::Orientation::kVertical);
  buttons->SetBetweenChildSpacing(kButtonGap);
  buttons->SetPaintToLayer();
  buttons->layer()->SetFillsBoundsOpaquely(false);
  buttons->AddChildView(std::make_unique<RoundButton>(
      vector_icons::kCloseIcon, IDS_MUNKIN_GLANCE_CLOSE,
      base::BindRepeating(&WindowGlances::Close, base::Unretained(&glances_))));
  buttons->AddChildView(std::make_unique<RoundButton>(
      kOpenInFullIcon, IDS_MUNKIN_GLANCE_OPEN_AS_TAB,
      base::BindRepeating(&WindowGlances::Release, base::Unretained(&glances_),
                          WindowGlances::Place::kInOwnTab)));
  beside_button_ = buttons->AddChildView(std::make_unique<RoundButton>(
      kSplitSceneIcon, IDS_MUNKIN_GLANCE_PUT_BESIDE,
      base::BindRepeating(&WindowGlances::Release, base::Unretained(&glances_),
                          WindowGlances::Place::kBesideBase)));
  buttons_ = AddChildView(std::move(buttons));

  changed_subscription_ = glances_.RegisterChanged(base::BindRepeating(
      &GlanceFrame::OnGlancesChanged, base::Unretained(this)));
}

GlanceFrame::~GlanceFrame() {
  // The pages may outlive the views, and have to be able to go elsewhere.
  base_blockers_.clear();
}

// static
GlanceFrame* GlanceFrame::AddTo(views::View* contents_area,
                                size_t index,
                                BrowserWindowInterface* browser) {
  return browser->GetType() == BrowserWindowInterface::Type::TYPE_NORMAL
             ? contents_area->AddChildViewAt(
                   std::make_unique<GlanceFrame>(browser), index)
             : nullptr;
}

void GlanceFrame::Update() {
  tabs::TabInterface* const glance = glances_.GetShownGlance();
  split_look_.reset();
  strip_pages_.clear();
  if (!glance) {
    SetBases({});
    Observe(nullptr);
    return;
  }
  tabs::TabInterface* const base = Glances::GetBase(glance);
  std::vector<content::WebContents*> bases;
  if (base->IsSplit()) {
    split_tabs::SplitTabData* const split =
        browser_->GetTabStripModel()->GetSplitData(*base->GetSplit());
    split_look_ = *split->visual_data();
    for (const tabs::TabInterface* tab : split->ListTabs()) {
      bases.push_back(tab->GetContents());
    }
  } else {
    strip_pages_ = Strips::GetBehindGlance(&browser_.get());
    for (const Strips::PageInView& page : strip_pages_) {
      bases.push_back(page.tab->GetContents());
    }
    if (bases.empty()) {
      bases.push_back(base->GetContents());
    }
  }
  const bool is_new = web_contents() != glance->GetContents();
  SetBases(bases);
  beside_button_->SetVisible(!base->IsSplit());
  Observe(glance->GetContents());
  UpdateAddress();
  if (is_new) {
    dim_->FadeIn();
  }
  InvalidateLayout();
}

bool GlanceFrame::IsNeeded() const {
  return web_contents() && !ExclusiveAccessManager::From(&browser_.get())
                                ->fullscreen_controller()
                                ->IsTabFullscreen();
}

// static
gfx::Rect GlanceFrame::GetPageBounds(const gfx::Rect& bounds) {
  gfx::Rect page = GetCardBounds(bounds);
  page.Inset(gfx::Insets().set_top(std::min(kHeaderHeight, page.height())));
  return page;
}

// static
gfx::RoundedCornersF GlanceFrame::GetPageCorners() {
  const float radius = GetCornerRadius(kCornerRadius);
  return gfx::RoundedCornersF(0, 0, radius, radius);
}

split_tabs::SplitTabLayout GlanceFrame::GetSplitLayout() const {
  return split_look_ ? split_look_->split_layout()
                     : split_tabs::SplitTabLayout::kSideBySide;
}

void GlanceFrame::SetBaseLook(int split_gap,
                              const gfx::RoundedCornersF& corners) {
  if (split_gap_ != split_gap) {
    split_gap_ = split_gap;
    InvalidateLayout();
  }
  if (base_corners_ != corners) {
    base_corners_ = corners;
    dim_->layer()->SetRoundedCornerRadius(corners);
    InvalidateLayout();
  }
}

void GlanceFrame::AddedToWidget() {
  link_clicks_ =
      std::make_unique<LinkClicks>(GetWidget()->GetNativeWindow(), &glances_);
}

void GlanceFrame::RemovedFromWidget() {
  link_clicks_.reset();
}

void GlanceFrame::Layout(PassKey) {
  const gfx::Rect bounds = GetContentsBounds();
  gfx::Rect first = bounds;
  gfx::Rect second;
  if (split_look_) {
    const bool is_side_by_side =
        GetSplitLayout() == split_tabs::SplitTabLayout::kSideBySide;
    const int size =
        (is_side_by_side ? bounds.width() : bounds.height()) - split_gap_;
    const int first_size =
        static_cast<int>(std::round(size * split_look_->split_ratio()));
    second = bounds;
    if (is_side_by_side) {
      first.set_width(first_size);
      second.Inset(gfx::Insets().set_left(first_size + split_gap_));
    } else {
      first.set_height(first_size);
      second.Inset(gfx::Insets().set_top(first_size + split_gap_));
    }
  }
  if (CoversSplit() && !split_look_) {
    const auto get_bounds = [&](const Strips::PageInView& page) {
      const StripPlace place =
          GetStripPlace(page.start, page.is_whole, bounds.width(), split_gap_);
      return gfx::Rect(bounds.x() + place.x, bounds.y(), place.width,
                       bounds.height());
    };
    first = get_bounds(strip_pages_[0]);
    second = get_bounds(strip_pages_[1]);
  }
  base_views_[0]->SetBoundsRect(first);
  base_views_[1]->SetBoundsRect(second);
  for (views::WebView* view : base_views_) {
    view->holder()->SetNativeViewCornerRadii(base_corners_);
  }
  dim_->SetBoundsRect(bounds);

  const gfx::Rect card = GetCardBounds(bounds);
  gfx::Rect with_shadow = card;
  with_shadow.Outset(kShadowSize);
  card_->SetBoundsRect(with_shadow);

  buttons_->SetSize(buttons_->GetPreferredSize());
  buttons_->SetPosition(gfx::Point(
      std::max(0, card.x() - kButtonMargin - buttons_->width()), card.y()));
}

void GlanceFrame::VisibilityChanged(views::View* starting_from,
                                    bool is_visible) {
  UpdateAccelerator();
}

bool GlanceFrame::AcceleratorPressed(const ui::Accelerator& accelerator) {
  glances_.Close();
  return true;
}

void GlanceFrame::DidStartNavigation(content::NavigationHandle* handle) {
  UpdateAddress();
}

void GlanceFrame::DidFinishNavigation(content::NavigationHandle* handle) {
  UpdateAddress();
}

void GlanceFrame::SetBases(const std::vector<content::WebContents*>& bases) {
  base_blockers_.clear();
  for (size_t i = 0; i < base_views_.size(); ++i) {
    content::WebContents* const contents =
        i < bases.size() ? bases[i] : nullptr;
    base_views_[i]->SetWebContents(contents);
    base_views_[i]->SetVisible(contents);
    if (contents) {
      base_blockers_.push_back(
          std::make_unique<aura::ScopedWindowEventTargetingBlocker>(
              contents->GetNativeView()));
    }
  }
}

void GlanceFrame::UpdateAddress() {
  card_->SetAddress(url_formatter::FormatOriginForSecurityDisplay(
      url::Origin::Create(web_contents()->GetVisibleURL()),
      url_formatter::SchemeDisplay::OMIT_CRYPTOGRAPHIC));
}

void GlanceFrame::UpdateAccelerator() {
  const bool needs_accelerator = GetWidget() && IsDrawn();
  if (has_accelerator_ == needs_accelerator) {
    return;
  }
  has_accelerator_ = needs_accelerator;
  // The page gets the key first.
  const ui::Accelerator escape(ui::VKEY_ESCAPE, ui::EF_NONE);
  if (needs_accelerator) {
    AddAccelerator(escape);
  } else {
    RemoveAccelerator(escape);
  }
}

void GlanceFrame::OnGlancesChanged() {
  // Only the end of a glance is told this way, so it doesn't take the pages
  // from the views that show them.
  if (web_contents() && !glances_.GetShownGlance()) {
    Update();
    if (parent()) {
      parent()->InvalidateLayout();
    }
  }
}

BEGIN_METADATA(GlanceFrame)
END_METADATA

}  // namespace munkin
