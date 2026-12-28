// Copyright 2026 The Punku Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/punku/spaces/space_editor.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/memory/raw_ptr.h"
#include "base/strings/string_util.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/punku/spaces/icon_picker.h"
#include "chrome/browser/ui/punku/spaces/site_list.h"
#include "chrome/browser/ui/punku/spaces/space_container.h"
#include "chrome/browser/ui/punku/spaces/spaces_service.h"
#include "chrome/browser/ui/views/frame/browser_view.h"
#include "chrome/browser/ui/views/frame/tab_strip_region_view.h"
#include "chrome/browser/ui/views/frame/top_container_view.h"
#include "chrome/browser/ui/views/interaction/browser_elements_views.h"
#include "chrome/grit/generated_resources.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/base/models/dialog_model.h"
#include "ui/base/ui_base_types.h"
#include "ui/compositor/compositor.h"
#include "ui/views/bubble/bubble_dialog_delegate_view.h"
#include "ui/views/bubble/bubble_dialog_model_host.h"
#include "ui/views/controls/textfield/textfield.h"
#include "ui/views/widget/widget.h"

namespace punku {

DEFINE_ELEMENT_IDENTIFIER_VALUE(kSpacesElementId);

namespace {

DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kNameField);
DEFINE_LOCAL_ELEMENT_IDENTIFIER_VALUE(kContainerField);

class SpaceEditor : public ui::DialogModelDelegate {
 public:
  SpaceEditor(const Space& space,
              base::OnceCallback<void(const Space&)> accepted,
              std::unique_ptr<ExpandOnHoverLock> tab_strip_lock)
      : space_(space),
        accepted_(std::move(accepted)),
        tab_strip_lock_(std::move(tab_strip_lock)) {}

  void OnIconSelected(std::string_view icon) { space_.icon = icon; }

  void set_sites(SiteList* sites) { sites_ = sites; }

  void OnAccepted() {
    space_.name = base::TrimWhitespace(
        dialog_model()->GetTextfieldByUniqueId(kNameField)->text(),
        base::TRIM_ALL);
    if (dialog_model()->HasField(kContainerField)) {
      ui::DialogModelCombobox* const field =
          dialog_model()->GetComboboxByUniqueId(kContainerField);
      space_.container =
          static_cast<SpaceContainerModel*>(field->combobox_model())
              ->GetValueAt(field->selected_index());
    }
    space_.sites = sites_->Finish();
    std::move(accepted_).Run(space_);
  }

 private:
  Space space_;
  base::OnceCallback<void(const Space&)> accepted_;
  // Keeps a collapsed tab strip that the pointer has expanded as it is.
  const std::unique_ptr<ExpandOnHoverLock> tab_strip_lock_;
  // The bubble has both.
  raw_ptr<SiteList, DisableDanglingPtrDetection> sites_ = nullptr;
};

}  // namespace

void ShowSpaceEditor(BrowserWindowInterface* browser,
                     const Space& space,
                     base::OnceCallback<void(const Space&)> accepted) {
  const bool is_new = space.id.empty();
  BrowserView* const browser_view =
      BrowserView::GetBrowserViewForBrowser(browser);
  TabStripRegionView* const tab_strip = browser_view->tab_strip_view();

  auto editor_ptr = std::make_unique<SpaceEditor>(
      space, std::move(accepted),
      tab_strip ? tab_strip->GetExpandOnHoverLock(
                      ExpandOnHoverLockType::kKeepCurrentState)
                : nullptr);
  SpaceEditor* const editor = editor_ptr.get();

  auto picker = std::make_unique<IconPicker>(
      GetSpaceIcon(space.icon).id,
      base::BindRepeating(&SpaceEditor::OnIconSelected,
                          base::Unretained(editor)));
  views::View* const picker_view = picker.get();

  ui::DialogModel::Builder builder(std::move(editor_ptr));
  builder.SetInternalName("PunkuSpaceEditor")
      .SetTitle(l10n_util::GetStringUTF16(is_new ? IDS_PUNKU_SPACES_NEW_TITLE
                                                 : IDS_PUNKU_SPACES_EDIT_TITLE))
      .AddTextfield(kNameField,
                    l10n_util::GetStringUTF16(IDS_PUNKU_SPACES_NAME_LABEL),
                    space.name)
      .AddCustomField(
          std::make_unique<views::BubbleDialogModelHost::CustomView>(
              std::move(picker),
              views::BubbleDialogModelHost::FieldType::kControl, picker_view))
      .AddOkButton(
          base::BindOnce(&SpaceEditor::OnAccepted, base::Unretained(editor)),
          ui::DialogModel::Button::Params().SetLabel(l10n_util::GetStringUTF16(
              is_new ? IDS_PUNKU_SPACES_CREATE : IDS_PUNKU_SPACES_SAVE)))
      .AddCancelButton(base::DoNothing())
      .SetInitiallyFocusedField(kNameField);
  if (auto containers = SpaceContainerModel::MaybeCreate(
          browser->GetProfile(), space,
          browser_view->GetWidget()->GetCompositor()->device_scale_factor())) {
    builder.AddCombobox(
        kContainerField,
        l10n_util::GetStringUTF16(IDS_PUNKU_SPACES_CONTAINER_LABEL),
        std::move(containers));
  }
  auto sites = std::make_unique<SiteList>(space.sites);
  editor->set_sites(sites.get());
  views::View* const sites_field = sites->field();
  builder.AddCustomField(
      std::make_unique<views::BubbleDialogModelHost::CustomView>(
          std::move(sites), views::BubbleDialogModelHost::FieldType::kControl,
          sites_field));

  // The spaces may not be shown, like in full screen.
  views::View* const spaces =
      BrowserElementsViews::From(browser)->GetView(kSpacesElementId,
                                                   /*require_visible=*/true);
  auto bubble = std::make_unique<views::BubbleDialogModelHost>(
      builder.Build(), spaces ? spaces : browser_view->top_container(),
      views::BubbleBorder::TOP_LEFT);
  views::BubbleDialogDelegate::CreateBubbleDeprecated(
      std::move(bubble), views::Widget::InitParams::NATIVE_WIDGET_OWNS_WIDGET)
      ->Show();
}

}  // namespace punku
