// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/themes/theme_editor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/auto_reset.h"
#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "chrome/app/vector_icons/vector_icons.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/punku/dialogs/error_dialog.h"
#include "chrome/browser/ui/punku/dialogs/file_chooser.h"
#include "chrome/browser/ui/punku/spaces/space_editor.h"
#include "chrome/browser/ui/punku/spaces/spaces_service.h"
#include "chrome/browser/ui/punku/spaces/window_spaces.h"
#include "chrome/browser/ui/punku/themes/color_field.h"
#include "chrome/browser/ui/punku/themes/theme.h"
#include "chrome/browser/ui/punku/themes/theme_file.h"
#include "chrome/browser/ui/punku/themes/theme_swatches.h"
#include "chrome/browser/ui/punku/themes/window_theme.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/interaction/browser_elements_views.h"
#include "chrome/grit/generated_resources.h"
#include "components/prefs/pref_service.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/metadata/metadata_header_macros.h"
#include "ui/base/metadata/metadata_impl_macros.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/models/simple_combobox_model.h"
#include "ui/color/color_id.h"
#include "ui/color/color_provider.h"
#include "ui/gfx/geometry/size.h"
#include "ui/shell_dialogs/select_file_dialog.h"
#include "ui/views/accessibility/view_accessibility.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/controls/button/image_button.h"
#include "ui/views/controls/button/image_button_factory.h"
#include "ui/views/controls/button/radio_button.h"
#include "ui/views/controls/combobox/combobox.h"
#include "ui/views/controls/label.h"
#include "ui/views/controls/slider.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/controls/textfield/textfield_controller.h"
#include "ui/views/layout/box_layout.h"
#include "ui/views/layout/box_layout_view.h"
#include "ui/views/layout/table_layout.h"
#include "ui/views/layout/table_layout_view.h"
#include "ui/views/widget/widget.h"

namespace punku {

namespace {

constexpr int kWidth = 296;
constexpr int kSpacing = 12;
constexpr int kRowHeight = 28;
constexpr int kLabelSpacing = 16;
constexpr int kIconSize = 20;
constexpr int kTargetGroup = 1;
constexpr int kMaxAngle = 359;

// In the order of the list.
constexpr auto kModes = std::to_array(
    {Theme::Mode::kAuto, Theme::Mode::kLight, Theme::Mode::kDark});

// Chromium's is hard to see on a bubble, and looks the same when disabled.
class ThemeSlider : public views::Slider {
  METADATA_HEADER(ThemeSlider, views::Slider)

 public:
  explicit ThemeSlider(views::SliderListener* listener)
      : views::Slider(listener) {
    // Slider doesn't paint again by itself.
    enabled_subscription_ = AddEnabledChangedCallback(base::BindRepeating(
        &ThemeSlider::SchedulePaint, base::Unretained(this)));
  }

 private:
  // views::Slider:
  SkColor GetThumbColor() const override {
    return GetEnabled() ? GetColorProvider()->GetColor(ui::kColorSliderThumb)
                        : GetTroughColor();
  }
  SkColor GetTroughColor() const override {
    return SkColorSetA(GetColorProvider()->GetColor(ui::kColorLabelForeground),
                       GetEnabled() ? 0x50 : 0x28);
  }

  base::CallbackListSubscription enabled_subscription_;
};

BEGIN_METADATA(ThemeSlider)
END_METADATA

class ThemeEditorView : public views::BoxLayoutView,
                        public ColorField::Delegate,
                        public views::SliderListener,
                        public views::TextfieldController {
  METADATA_HEADER(ThemeEditorView, views::BoxLayoutView)

 public:
  ThemeEditorView(BrowserWindowInterface* browser,
                  WindowTheme* window,
                  std::unique_ptr<ExpandOnHoverLock> tab_strip_lock)
      : browser_(*browser),
        prefs_(*browser->GetProfile()->GetPrefs()),
        window_(window->GetWeakPtr()),
        tab_strip_lock_(std::move(tab_strip_lock)),
        general_theme_(Theme::FromValue(prefs_->GetDict(kThemePref))) {
    if (auto* const service =
            SpacesServiceFactory::GetForProfile(browser->GetProfile())) {
      if (WindowSpaces* const spaces = service->GetOrCreate(browser)) {
        spaces_ = spaces->GetWeakPtr();
        space_ = spaces->active_space();
        space_theme_ = GetSpace()->theme;
        spaces_subscription_ = spaces->RegisterChanged(base::BindRepeating(
            &ThemeEditorView::OnSpacesChanged, base::Unretained(this)));
      }
    }
    is_general_ = !spaces_;

    SetOrientation(views::BoxLayout::Orientation::kVertical);
    SetBetweenChildSpacing(kSpacing);
    SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kStretch);
    AddTopRow();
    swatches_ =
        AddChildView(std::make_unique<ThemeSwatches>(base::BindRepeating(
            &ThemeEditorView::OnThemeChosen, base::Unretained(this))));
    field_ = AddChildView(std::make_unique<ColorField>(this));
    AddControls();
    Update();
  }

  ~ThemeEditorView() override {
    code_->set_controller(nullptr);
    // The bubble is still closing.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&WindowTheme::EndPreview, window_));
  }

  // Tells the window that it's being edited.
  void StartPreview() { Preview(/*is_dragging=*/false); }

  void Save() {
    if (is_general_theme_changed_) {
      if (general_theme_) {
        prefs_->SetDict(kThemePref, general_theme_->ToValue());
      } else {
        prefs_->ClearPref(kThemePref);
      }
    }
    const Space* const old_space = GetSpace();
    if (old_space && old_space->theme != space_theme_) {
      Space space = *old_space;
      space.theme = space_theme_;
      spaces_->service().Edit(space);
    }
  }

  // views::BoxLayoutView:
  gfx::Size CalculatePreferredSize(
      const views::SizeBounds& available_size) const override {
    return gfx::Size(
        kWidth, GetLayoutManager()->GetPreferredHeightForWidth(this, kWidth));
  }

 private:
  // ColorField::Delegate:
  void OnColorChanged(size_t index, SkColor color, bool is_dragging) override {
    theme()->colors[index] = color;
    OnChanged(is_dragging);
  }
  void OnColorSelected(size_t index) override {
    selected_color_ = index;
    Update();
  }
  void OnColorAdded(SkColor color) override {
    theme().emplace().colors = {color};
    OnChanged();
  }
  void OnColorRemoved(size_t index) override {
    // It's one of the dots that asks for it, and this deletes it.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&ThemeEditorView::RemoveSelectedColor,
                                  weak_factory_.GetWeakPtr()));
  }

  // views::SliderListener:
  void SliderValueChanged(views::Slider* sender,
                          float value,
                          float old_value,
                          views::SliderChangeReason reason) override {
    if (reason != views::SliderChangeReason::kByUser) {
      return;
    }
    if (sender == brightness_) {
      field_->SetBrightness(value, is_dragging_);
      return;
    }
    if (sender == direction_) {
      theme()->angle = std::lround(value * kMaxAngle);
    } else {
      theme()->grain = value;
    }
    OnChanged(is_dragging_);
  }
  void SliderDragStarted(views::Slider* sender) override {
    is_dragging_ = true;
  }
  void SliderDragEnded(views::Slider* sender) override {
    is_dragging_ = false;
    OnChanged();
  }

  // views::TextfieldController:
  void ContentsChanged(views::Textfield* sender,
                       const std::u16string& new_contents) override {
    std::string text =
        base::UTF16ToUTF8(base::TrimWhitespace(new_contents, base::TRIM_ALL));
    if (!text.starts_with('#')) {
      text.insert(0, "#");
    }
    const std::optional<SkColor> color = ParseColor(text);
    sender->SetInvalid(!color);
    if (color) {
      const base::AutoReset<bool> writing(&is_writing_, true);
      theme()->colors[selected_color_] = *color;
      OnChanged();
    }
  }

  std::optional<Theme>& theme() {
    return is_general_ ? general_theme_ : space_theme_;
  }

  const Space* GetSpace() const {
    if (!spaces_) {
      return nullptr;
    }
    const SpacesService& service = spaces_->service();
    const std::optional<size_t> index = service.GetIndex(space_);
    return index ? &service.spaces()[*index] : nullptr;
  }

  void AddTopRow() {
    auto* const row = AddChildView(std::make_unique<views::BoxLayoutView>());
    row->SetBetweenChildSpacing(4);
    row->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    auto* const targets =
        row->AddChildView(std::make_unique<views::BoxLayoutView>());
    targets->SetBetweenChildSpacing(kLabelSpacing);
    row->SetFlexForView(targets, 1);
    if (spaces_) {
      AddTargets(targets);
    }
    AddButton(row, IDS_PUNKU_THEMES_IMPORT, vector_icons::kFolderOpenIcon,
              &ThemeEditorView::Import);
    export_ = AddButton(row, IDS_PUNKU_THEMES_EXPORT, kFileSaveIcon,
                        &ThemeEditorView::Export);
  }

  // What to change: the theme of the space or the general one.
  void AddTargets(views::View* row) {
    const auto add = [&](int name, bool is_general) {
      auto* const button =
          row->AddChildView(std::make_unique<views::RadioButton>(
              l10n_util::GetStringUTF16(name), kTargetGroup));
      button->SetCallback(base::BindRepeating(
          &ThemeEditorView::SetIsGeneral, base::Unretained(this), is_general));
      return button;
    };
    add(IDS_PUNKU_THEMES_THIS_SPACE, false)->SetChecked(true);
    add(IDS_PUNKU_THEMES_GENERAL, true)
        ->SetTooltipText(
            l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_GENERAL_TOOLTIP));
  }

  views::ImageButton* AddButton(views::View* row,
                                int name,
                                const gfx::VectorIcon& icon,
                                void (ThemeEditorView::*pressed)()) {
    auto* const button =
        row->AddChildView(views::CreateVectorImageButtonWithNativeTheme(
            base::BindRepeating(pressed, base::Unretained(this)), icon,
            kIconSize));
    button->SetTooltipText(l10n_util::GetStringUTF16(name));
    button->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(name));
    return button;
  }

  void AddControls() {
    auto* const table =
        AddChildView(std::make_unique<views::TableLayoutView>());
    table
        ->AddColumn(views::LayoutAlignment::kStart,
                    views::LayoutAlignment::kCenter,
                    views::TableLayout::kFixedSize,
                    views::TableLayout::ColumnSize::kUsePreferred, 0, 0)
        .AddPaddingColumn(views::TableLayout::kFixedSize, kLabelSpacing)
        .AddColumn(views::LayoutAlignment::kStretch,
                   views::LayoutAlignment::kCenter, 1.0f,
                   views::TableLayout::ColumnSize::kFixed, 0, 0);
    const auto add_row = [&](int name, std::unique_ptr<views::View> control) {
      if (!table->children().empty()) {
        table->AddPaddingRow(views::TableLayout::kFixedSize, 4);
      }
      table->AddRows(1, views::TableLayout::kFixedSize, kRowHeight);
      table->AddChildView(
          std::make_unique<views::Label>(l10n_util::GetStringUTF16(name)));
      table->AddChildView(std::move(control));
    };
    const auto add_slider = [&](int name) {
      auto slider = std::make_unique<ThemeSlider>(this);
      slider->GetViewAccessibility().SetName(l10n_util::GetStringUTF16(name));
      views::Slider* const slider_ptr = slider.get();
      add_row(name, std::move(slider));
      return slider_ptr;
    };

    auto color = std::make_unique<views::BoxLayoutView>();
    color->SetBetweenChildSpacing(4);
    color->SetCrossAxisAlignment(views::BoxLayout::CrossAxisAlignment::kCenter);
    code_ = color->AddChildView(std::make_unique<views::Textfield>());
    code_->set_controller(this);
    code_->SetDefaultWidthInChars(9);
    code_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_COLOR));
    add_ = AddButton(color.get(), IDS_PUNKU_THEMES_ADD_COLOR, kAddIcon,
                     &ThemeEditorView::AddColor);
    remove_ = AddButton(color.get(), IDS_PUNKU_THEMES_REMOVE_COLOR, kRemoveIcon,
                        &ThemeEditorView::RemoveSelectedColor);
    add_row(IDS_PUNKU_THEMES_COLOR, std::move(color));

    brightness_ = add_slider(IDS_PUNKU_THEMES_BRIGHTNESS);
    direction_ = add_slider(IDS_PUNKU_THEMES_DIRECTION);
    grain_ = add_slider(IDS_PUNKU_THEMES_GRAIN);

    auto mode = std::make_unique<views::Combobox>(
        std::make_unique<ui::SimpleComboboxModel>(
            std::vector<ui::SimpleComboboxModel::Item>{
                ui::SimpleComboboxModel::Item(
                    l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_MODE_AUTO)),
                ui::SimpleComboboxModel::Item(
                    l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_MODE_LIGHT)),
                ui::SimpleComboboxModel::Item(
                    l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_MODE_DARK))}));
    mode_ = mode.get();
    mode_->GetViewAccessibility().SetName(
        l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_MODE));
    mode_->SetCallback(base::BindRepeating(&ThemeEditorView::OnModeChosen,
                                           base::Unretained(this)));
    add_row(IDS_PUNKU_THEMES_MODE, std::move(mode));
  }

  void SetIsGeneral(bool is_general) {
    is_general_ = is_general;
    selected_color_ = 0;
    Update();
    Preview(/*is_dragging=*/false);
  }

  void OnThemeChosen(const std::optional<Theme>& chosen) {
    theme() = chosen;
    selected_color_ = 0;
    OnChanged();
  }

  void Import() {
    auto on_read = base::BindOnce(&ThemeEditorView::OnImported,
                                  weak_factory_.GetWeakPtr());
    ChooseJsonFile(
        &browser_.get(), ui::SelectFileDialog::SELECT_OPEN_FILE,
        IDS_PUNKU_THEMES_IMPORT, std::u16string(),
        base::BindOnce(
            [](base::OnceCallback<void(std::optional<Theme>)> on_read,
               const base::FilePath& path) {
              base::ThreadPool::PostTaskAndReplyWithResult(
                  FROM_HERE,
                  {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
                  base::BindOnce(&ReadTheme, path), std::move(on_read));
            },
            std::move(on_read)));
  }

  void OnImported(std::optional<Theme> imported) {
    if (imported) {
      OnThemeChosen(imported);
    } else {
      ShowErrorDialog(&browser_.get(), IDS_PUNKU_THEMES_IMPORT_ERROR);
    }
  }

  // Saves the theme as it's shown, even if it isn't the one of the space yet.
  void Export() {
    std::u16string name = l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_TITLE);
    if (const Space* const space = is_general_ ? nullptr : GetSpace()) {
      const SpacesService& service = spaces_->service();
      name += u" - " + service.GetDisplayName(*service.GetIndex(space->id));
    }
    auto on_written = base::BindOnce(
        [](base::WeakPtr<BrowserWindowInterface> browser, bool success) {
          if (!success && browser) {
            ShowErrorDialog(browser.get(), IDS_PUNKU_THEMES_EXPORT_ERROR);
          }
        },
        browser_->GetWeakPtr());
    ChooseJsonFile(
        &browser_.get(), ui::SelectFileDialog::SELECT_SAVEAS_FILE,
        IDS_PUNKU_THEMES_EXPORT, name,
        base::BindOnce(
            [](const Theme& theme, base::OnceCallback<void(bool)> on_written,
               const base::FilePath& path) {
              base::ThreadPool::PostTaskAndReplyWithResult(
                  FROM_HERE,
                  {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
                   base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
                  base::BindOnce(&WriteTheme, path, theme),
                  std::move(on_written));
            },
            *theme(), std::move(on_written)));
  }

  void AddColor() {
    if (!theme()) {
      theme().emplace().colors = {SkColorSetRGB(0x5B, 0x2A, 0x9D)};
      OnChanged();
      return;
    }
    // Another one like the last, but far enough to see both dots.
    SkScalar hsv[3];
    SkColorToHSV(theme()->colors.back(), hsv);
    hsv[0] = std::fmod(hsv[0] + 40, 360);
    if (hsv[1] < 0.1f) {
      hsv[1] = 0.4f;
    }
    theme()->colors.push_back(SkHSVToColor(hsv));
    selected_color_ = theme()->colors.size() - 1;
    OnChanged();
  }

  void RemoveSelectedColor() {
    if (!theme() || theme()->colors.size() < 2) {
      return;
    }
    theme()->colors.erase(theme()->colors.begin() + selected_color_);
    selected_color_ = std::min(selected_color_, theme()->colors.size() - 1);
    OnChanged();
  }

  void OnModeChosen() {
    theme()->mode = kModes[mode_->GetSelectedIndex().value()];
    OnChanged();
  }

  void OnSpacesChanged() {
    // The preview is only for the space that it was opened for.
    if ((!spaces_ || spaces_->active_space() != space_) && GetWidget()) {
      GetWidget()->Close();
    }
  }

  void OnChanged(bool is_dragging = false) {
    if (is_general_) {
      is_general_theme_changed_ = true;
    }
    Update();
    Preview(is_dragging);
  }

  void Preview(bool is_dragging) {
    if (window_) {
      // Having no theme of its own is having the general one.
      window_->SetPreview(theme() ? theme() : general_theme_, is_dragging);
    }
  }

  // Puts the theme in the controls.
  void Update() {
    const std::optional<Theme>& shown = theme();
    swatches_->SetSelected(shown);
    swatches_->SetNoneName(l10n_util::GetStringUTF16(
        is_general_ ? IDS_PUNKU_THEMES_NONE : IDS_PUNKU_THEMES_NONE_OF_SPACE));
    export_->SetEnabled(shown.has_value());
    field_->SetColors(shown ? shown->colors : std::vector<SkColor>(),
                      selected_color_);

    const std::optional<SkColor> color =
        shown ? std::make_optional(shown->colors[selected_color_])
              : std::nullopt;
    // Not over what someone is writing, which may not have the number sign.
    const std::u16string text =
        color ? base::ASCIIToUTF16(FormatColor(*color)) : std::u16string();
    if (!is_writing_) {
      code_->SetText(text);
    }
    code_->SetInvalid(false);
    code_->SetEnabled(shown.has_value());
    add_->SetEnabled(!shown || shown->colors.size() < Theme::kMaxColors);
    remove_->SetEnabled(shown && shown->colors.size() > 1);
    brightness_->SetEnabled(shown.has_value());
    brightness_->SetValue(field_->GetBrightness());
    direction_->SetEnabled(shown && shown->colors.size() > 1);
    direction_->SetValue(shown ? shown->angle / static_cast<float>(kMaxAngle)
                               : 0);
    grain_->SetEnabled(shown.has_value());
    grain_->SetValue(shown ? shown->grain : 0);
    mode_->SetEnabled(shown.has_value());
    mode_->SetSelectedIndex(
        std::ranges::find(kModes, shown ? shown->mode : kModes.front()) -
        kModes.begin());
  }

  const raw_ref<BrowserWindowInterface> browser_;
  const raw_ref<PrefService> prefs_;
  const base::WeakPtr<WindowTheme> window_;
  // Keeps a collapsed tab strip that the pointer has expanded as it is.
  const std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;
  // Null if there are no spaces.
  base::WeakPtr<WindowSpaces> spaces_;
  std::string space_;
  base::CallbackListSubscription spaces_subscription_;

  // Both are kept until the end, in case someone goes from one to the other.
  std::optional<Theme> space_theme_;
  std::optional<Theme> general_theme_;
  bool is_general_ = false;
  bool is_general_theme_changed_ = false;
  size_t selected_color_ = 0;
  // Whether a slider is.
  bool is_dragging_ = false;
  bool is_writing_ = false;

  raw_ptr<views::ImageButton> export_ = nullptr;
  raw_ptr<ThemeSwatches> swatches_ = nullptr;
  raw_ptr<ColorField> field_ = nullptr;
  raw_ptr<views::Textfield> code_ = nullptr;
  raw_ptr<views::ImageButton> add_ = nullptr;
  raw_ptr<views::ImageButton> remove_ = nullptr;
  raw_ptr<views::Slider> brightness_ = nullptr;
  raw_ptr<views::Slider> direction_ = nullptr;
  raw_ptr<views::Slider> grain_ = nullptr;
  raw_ptr<views::Combobox> mode_ = nullptr;
  base::WeakPtrFactory<ThemeEditorView> weak_factory_{this};
};

BEGIN_METADATA(ThemeEditorView)
END_METADATA

}  // namespace

void ShowThemeEditor(BrowserWindowInterface* browser) {
  WindowTheme* const window = WindowTheme::From(browser);
  auto* const browser_view = BrowserView::GetBrowserViewForBrowser(browser);
  // There's only one at a time in each window.
  if (!window || window->is_previewing() || !browser_view) {
    return;
  }
  TabStripRegionView* const tab_strip = browser_view->tab_strip_view();
  auto view = std::make_unique<ThemeEditorView>(
      browser, window,
      tab_strip ? tab_strip->GetExpandOnHoverLock(
                      ExpandOnHoverLockType::kKeepCurrentState)
                : nullptr);
  ThemeEditorView* const view_ptr = view.get();
  view_ptr->StartPreview();

  auto model =
      ui::DialogModel::Builder()
          .SetInternalName("PunkuThemeEditor")
          .SetTitle(l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_TITLE))
          // The rest of the window is what it's about.
          .DisableCloseOnDeactivate()
          .AddCustomField(
              std::make_unique<views::BubbleDialogModelHost::CustomView>(
                  std::move(view),
                  views::BubbleDialogModelHost::FieldType::kControl))
          .AddOkButton(base::BindOnce(&ThemeEditorView::Save,
                                      base::Unretained(view_ptr)),
                       ui::DialogModel::Button::Params().SetLabel(
                           l10n_util::GetStringUTF16(IDS_PUNKU_THEMES_SAVE)))
          .AddCancelButton(base::DoNothing())
          .Build();

  // The spaces may not be shown, like in full screen.
  views::View* const spaces =
      BrowserElementsViews::From(browser)->GetView(kSpacesElementId,
                                                   /*require_visible=*/true);
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::make_unique<views::BubbleDialogModelHost>(
          std::move(model), spaces ? spaces : browser_view->top_container(),
          views::BubbleBorder::TOP_LEFT),
      views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

}  // namespace punku
