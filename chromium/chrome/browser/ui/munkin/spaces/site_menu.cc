// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/spaces/site_menu.h"

#include <algorithm>
#include <optional>

#include "chrome/browser/ui/munkin/spaces/space_icons.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "ui/base/models/image_model.h"
#include "ui/color/color_id.h"

namespace munkin {

namespace {

// After the ones of MoveToSpaceMenu, because views look an item up by its
// command in the whole menu.
constexpr int kFirstSpace = 34700;

}  // namespace

SiteMenu::SiteMenu(SpacesService* service, const std::string& site)
    : ui::SimpleMenuModel(this), service_(*service), site_(site) {
  for (size_t i = 0; i < service->spaces().size(); ++i) {
    const Space& space = service->spaces()[i];
    space_ids_.push_back(space.id);
    AddCheckItem(kFirstSpace + i, service->GetDisplayName(i));
    SetIcon(GetItemCount() - 1,
            ui::ImageModel::FromVectorIcon(
                *GetSpaceIcon(space.icon).icon, ui::kColorMenuIcon,
                ui::SimpleMenuModel::kDefaultIconSize));
    SetMayHaveMnemonicsAt(GetItemCount() - 1, false);
  }
}

SiteMenu::~SiteMenu() = default;

void SiteMenu::ExecuteCommand(int command_id, int event_flags) {
  const std::string& space = space_ids_[command_id - kFirstSpace];
  service_->SetSpaceForSite(site_, HasSite(space) ? std::string() : space);
}

bool SiteMenu::IsCommandIdChecked(int command_id) const {
  const size_t index = command_id - kFirstSpace;
  return index < space_ids_.size() && HasSite(space_ids_[index]);
}

bool SiteMenu::HasSite(const std::string& space) const {
  const std::optional<size_t> index = service_->GetIndex(space);
  return index &&
         std::ranges::contains(service_->spaces()[*index].sites, site_);
}

}  // namespace munkin
