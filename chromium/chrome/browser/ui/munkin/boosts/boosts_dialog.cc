// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/boosts/boosts_dialog.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/munkin/boosts/boost.h"
#include "chrome/browser/ui/munkin/boosts/boost_file.h"
#include "chrome/browser/ui/munkin/boosts/boost_store.h"
#include "chrome/browser/ui/munkin/dialogs/error_dialog.h"
#include "chrome/browser/ui/munkin/dialogs/file_chooser.h"
#include "chrome/browser/ui/munkin/spaces/site_rules.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/grit/generated_resources.h"
#include "components/constrained_window/constrained_window_views.h"
#include "components/prefs/pref_change_registrar.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/base_window.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/gfx/text_constants.h"
#include "ui/shell_dialogs/select_file_dialog.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/toggle_button.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/scroll_view.h"
#include "ui/views/controls/scrollbar/overlay_scroll_bar.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/style/typography.h"

namespace munkin {

namespace {

constexpr int kWidth = 400;
constexpr int kSpacing = 8;
constexpr int kRowHeight = 44;
// The last one is cut in half, to tell that there are more.
constexpr int kMaxHeight = kRowHeight * 13 / 2;
constexpr int kIconSize = 20;

void ShowDialog(BrowserWindowInterface* browser,
                std::unique_ptr<ui::DialogModel> dialog) {
  constrained_window::ShowBrowserModal(std::move(dialog),
                                       browser->GetWindow()->GetNativeWindow());
}

void SaveImported(base::WeakPtr<BrowserWindowInterface> browser,
                  const SharedBoost& shared) {
  if (!browser) {
    return;
  }
  ReplaceBoost(*browser->GetProfile()->GetPrefs(),
               {.site = shared.site, .boost = shared.boost});
  if (shared.is_cut) {
    ShowErrorDialog(browser.get(), IDS_MUNKIN_BOOSTS_IMPORT_CUT);
  }
}

void OnImported(base::WeakPtr<BrowserWindowInterface> browser,
                std::optional<SharedBoost> shared) {
  if (!browser) {
    return;
  }
  if (!shared) {
    ShowErrorDialog(browser.get(), IDS_MUNKIN_BOOSTS_IMPORT_ERROR);
    return;
  }
  // The one that there is may have taken a while to make.
  if (GetBoost(*browser->GetProfile()->GetPrefs(), shared->site, "")
          .IsEmpty()) {
    SaveImported(browser, *shared);
    return;
  }
  const std::u16string title = l10n_util::GetStringFUTF16(
      IDS_MUNKIN_BOOSTS_REPLACE_TITLE, GetSiteForDisplay(shared->site));
  ShowDialog(browser.get(),
             ui::DialogModel::Builder()
                 .SetInternalName("MunkinReplaceBoost")
                 .SetTitle(title)
                 .AddParagraph(ui::DialogModelLabel(
                     l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_REPLACE_BODY)))
                 .AddOkButton(
                     base::BindOnce(&SaveImported, browser, *shared),
                     ui::DialogModel::Button::Params().SetLabel(
                         l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_REPLACE)))
                 .AddCancelButton(base::DoNothing())
                 .Build());
}

void Import(BrowserWindowInterface* browser) {
  ChooseJsonFile(browser, ui::SelectFileDialog::SELECT_OPEN_FILE,
                 IDS_MUNKIN_BOOSTS_IMPORT, std::u16string(),
                 base::BindOnce(
                     [](base::WeakPtr<BrowserWindowInterface> browser,
                        const base::FilePath& path) {
                       base::ThreadPool::PostTaskAndReplyWithResult(
                           FROM_HERE,
                           {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
                           base::BindOnce(&ReadBoost, path),
                           base::BindOnce(&OnImported, std::move(browser)));
                     },
                     browser->GetWeakPtr()));
}

class BoostList : public views::BoxLayoutView {
  METADATA_HEADER(BoostList, views::BoxLayoutView)

 public:
  explicit BoostList(BrowserWindowInterface* browser)
      : browser_(*browser), prefs_(*browser->GetProfile()->GetPrefs()) {
    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    auto* const scroll = AddChildView(std::make_unique<views::ScrollView>());
    scroll->SetBackgroundColor(std::nullopt);
    scroll->SetDrawOverflowIndicator(false);
    scroll->SetVerticalScrollBar(std::make_unique<views::OverlayScrollBar>(
        views::ScrollBar::Orientation::kVertical));
    scroll->SetHorizontalScrollBarMode(
        views::ScrollView::ScrollBarMode::kDisabled);
    scroll->ClipHeightTo(0, kMaxHeight);
    auto rows = std::make_unique<views::BoxLayoutView>();
    rows->SetOrientation(views::BoxLayout::Orientation::kVertical);
    rows_ = scroll->SetContents(std::move(rows));

    pref_registrar_.Init(&prefs_.get());
    pref_registrar_.Add(
        kBoostsPref,
        base::BindRepeating(&BoostList::Update, base::Unretained(this)));
    Update();
  }

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        kWidth, GetLayoutManager()->GetPreferredHeightForWidth(this, kWidth));
  }

 private:
  std::u16string GetPlace(const std::string& space) const {
    if (space.empty()) {
      return l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_EVERY_SPACE);
    }
    const SpacesService* const service =
        SpacesServiceFactory::GetForProfile(browser_->GetProfile());
    const std::optional<size_t> index =
        service ? service->GetIndex(space) : std::nullopt;
    return index ? l10n_util::GetStringFUTF16(IDS_MUNKIN_BOOSTS_ONE_SPACE,
                                              service->GetDisplayName(*index))
                 : l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_DELETED_SPACE);
  }

  void AddRow(const StoredBoost& stored) {
    const std::u16string site = GetSiteForDisplay(stored.site);
    const std::u16string place = GetPlace(stored.space);
    auto* const row =
        rows_->AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetMinimumCrossAxisSize(kRowHeight);
    row->SetBetweenChildSpacing(kSpacing);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);

    auto* const names =
        row->AddChildView(std::make_unique<views::BoxLayoutView>());
    names->SetOrientation(views::BoxLayout::Orientation::kVertical);
    row->SetFlexForView(names, 1);
    const auto add_label = [&](const std::u16string& text, int style) {
      auto* const label = names->AddChildView(std::make_unique<views::Label>(
          text, views::style::CONTEXT_LABEL, style));
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
      // The end of the host is what tells whose site it is.
      label->SetElideBehavior(gfx::ELIDE_MIDDLE);
      // What's under it isn't opaque.
      label->SetSubpixelRenderingEnabled(false);
    };
    add_label(site, views::style::STYLE_PRIMARY);
    add_label(place, views::style::STYLE_SECONDARY);

    const auto add_button = [&](int name, const gfx::VectorIcon& icon,
                                base::RepeatingClosure pressed) {
      auto* const button =
          row->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
              std::move(pressed), icon, kIconSize));
      button->SetTooltipText(l10n_util::GetStringUTF16(name));
      button->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(name) +
                                             u" (" + site + u", " + place +
                                             u")");
    };
    add_button(IDS_MUNKIN_BOOSTS_EXPORT, kFileSaveIcon,
               base::BindRepeating(&BoostList::Export, base::Unretained(this),
                                   stored.site, stored.space));
    add_button(IDS_MUNKIN_BOOSTS_DELETE, kDeleteIcon,
               base::BindRepeating(&RemoveBoost, std::ref(prefs_.get()),
                                   stored.site, stored.space));

    auto* const toggle =
        row->AddChildView(std::make_unique<views::ToggleButton>());
    toggle->SetCallback(base::BindRepeating(
        &BoostList::OnTogglePressed, base::Unretained(this),
        base::Unretained(toggle), stored.site, stored.space));
    toggle->SetIsOn(stored.boost.is_on);
    toggle->GetViewAccessibility().SetName(site + u", " + place);
  }

  // Another window may have changed it since it was listed.
  std::optional<StoredBoost> Find(const std::string& site,
                                  const std::string& space) const {
    for (StoredBoost& stored : GetAllBoosts(*prefs_)) {
      if (stored.site == site && stored.space == space) {
        return std::move(stored);
      }
    }
    return std::nullopt;
  }

  void OnTogglePressed(const views::ToggleButton* toggle,
                       const std::string& site,
                       const std::string& space) {
    if (std::optional<StoredBoost> stored = Find(site, space)) {
      stored->boost.is_on = toggle->GetIsOn();
      ReplaceBoost(*prefs_, *stored);
    }
  }

  void Export(const std::string& site, const std::string& space) {
    if (const std::optional<StoredBoost> stored = Find(site, space)) {
      ExportBoost(&browser_.get(), site, stored->boost);
    }
  }

  void Update() {
    std::vector<StoredBoost> all = GetAllBoosts(*prefs_);
    const auto is_same = [](const StoredBoost& a, const StoredBoost& b) {
      return a.site == b.site && a.space == b.space;
    };
    // The switches already show what they've changed, and keep the focus.
    if (is_built_ && std::ranges::equal(shown_, all, is_same)) {
      return;
    }
    // One of the buttons may be the one that asks for this.
    while (!rows_->children().empty()) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, rows_->RemoveChildViewT(rows_->children().front().get()));
    }
    for (const StoredBoost& stored : all) {
      AddRow(stored);
    }
    if (all.empty()) {
      auto* const label = rows_->AddChildView(std::make_unique<views::Label>(
          l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_NONE),
          views::style::CONTEXT_LABEL, views::style::STYLE_SECONDARY));
      label->SetMultiLine(true);
      label->SetHorizontalAlignment(gfx::ALIGN_LEFT);
    }
    shown_ = std::move(all);
    is_built_ = true;
    rows_->InvalidateLayout();
    PreferredSizeChanged();
  }

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<PrefService> prefs_;
  PrefChangeRegistrar pref_registrar_;
  std::vector<StoredBoost> shown_;
  bool is_built_ = false;
  raw_ptr<views::BoxLayoutView> rows_ = nullptr;
};

BEGIN_METADATA(BoostList)
END_METADATA

}  // namespace

void ShowBoostsDialog(BrowserWindowInterface* browser) {
  ShowDialog(
      browser,
      ui::DialogModel::Builder()
          .SetInternalName("MunkinBoosts")
          .SetTitle(l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_ALL_TITLE))
          .AddCustomField(
              std::make_unique<views::BubbleDialogModelHost::CustomView>(
                  std::make_unique<BoostList>(browser),
                  views::BubbleDialogModelHost::FieldType::kControl))
          .AddOkButton(base::DoNothing(),
                       ui::DialogModel::Button::Params().SetLabel(
                           l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_DONE)))
          .AddExtraButton(
              base::BindRepeating([](BrowserWindowInterface* browser,
                                     const ui::Event&) { Import(browser); },
                                  browser),
              ui::DialogModel::Button::Params().SetLabel(
                  l10n_util::GetStringUTF16(IDS_MUNKIN_BOOSTS_IMPORT_BUTTON)))
          .Build());
}

void ExportBoost(BrowserWindowInterface* browser,
                 const std::string& site,
                 const Boost& boost) {
  auto on_written = base::BindOnce(
      [](base::WeakPtr<BrowserWindowInterface> browser, bool success) {
        if (!success && browser) {
          ShowErrorDialog(browser.get(), IDS_MUNKIN_BOOSTS_EXPORT_ERROR);
        }
      },
      browser->GetWeakPtr());
  ChooseJsonFile(
      browser, ui::SelectFileDialog::SELECT_SAVEAS_FILE,
      IDS_MUNKIN_BOOSTS_EXPORT, u"Boost - " + GetSiteForDisplay(site),
      base::BindOnce(
          [](const SharedBoost& shared,
             base::OnceCallback<void(bool)> on_written,
             const base::FilePath& path) {
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE,
                {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
                 base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
                base::BindOnce(&WriteBoost, path, shared),
                std::move(on_written));
          },
          SharedBoost{.site = site, .boost = boost}, std::move(on_written)));
}

}  // namespace munkin
