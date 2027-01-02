// Copyright 2027 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/ui/munkin/search/picture_engines.h"

#include <algorithm>
#include <utility>

#include "base/strings/string_number_conversions.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/resources_util.h"
#include "chrome/browser/search_engines/template_url_prepopulate_data_resolver_factory.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "chrome/browser/ui/color/chrome_color_id.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_prepopulate_data_resolver.h"
#include "components/search_engines/template_url_service.h"
#include "components/vector_icons/vector_icons.h"
#include "ui/base/resource/resource_bundle.h"
#include "ui/gfx/image/image_skia.h"

namespace munkin {

namespace {

// Their ids in the list of engines that comes with the browser.
constexpr int kGoogle = 1;
constexpr int kBing = 3;
constexpr int kYandex = 15;
// It only works with an account.
constexpr int kKagi = 115;

constexpr char kDefaultId[] = "default";

}  // namespace

PictureEngine::PictureEngine() = default;
PictureEngine::PictureEngine(PictureEngine&&) = default;
PictureEngine& PictureEngine::operator=(PictureEngine&&) = default;
PictureEngine::~PictureEngine() = default;

std::vector<PictureEngine> GetPictureEngines(Profile* profile) {
  std::vector<PictureEngine> engines;
  TemplateURLService* const service =
      TemplateURLServiceFactory::GetForProfile(profile);
  const auto add = [&](const TemplateURLData& data) {
    PictureEngine engine;
    engine.id = data.prepopulate_id ? base::NumberToString(data.prepopulate_id)
                                    : kDefaultId;
    engine.engine = std::make_unique<TemplateURL>(data);
    if (std::ranges::contains(engines, engine.id, &PictureEngine::id) ||
        engine.engine->image_url().empty() ||
        !engine.engine->image_url_ref().IsValid(service->search_terms_data())) {
      return;
    }
    engine.icon = GetEngineIcon(*engine.engine);
    engine.is_google = data.prepopulate_id == kGoogle;
    engines.push_back(std::move(engine));
  };
  const TemplateURL* const chosen = service->GetDefaultSearchProvider();
  if (chosen) {
    add(chosen->data());
  }
  for (const int id : {kGoogle, kBing, kYandex}) {
    const std::unique_ptr<TemplateURLData> data =
        TemplateURLPrepopulateData::ResolverFactory::GetForProfile(profile)
            ->GetEngineFromFullList(id);
    if (data) {
      add(*data);
    }
  }
  for (const TemplateURL* const engine : service->GetTemplateURLs()) {
    if (engine->prepopulate_id() == kKagi) {
      add(engine->data());
    }
  }
  return engines;
}

ui::ImageModel GetEngineIcon(const TemplateURL& engine) {
  const int id =
      ResourcesUtil::GetThemeResourceId(engine.GetBuiltinImageResourceId());
  const gfx::ImageSkia* const icon =
      id > 0 && engine.prepopulate_id()
          ? ui::ResourceBundle::GetSharedInstance().GetImageSkiaNamed(id)
          : nullptr;
  return icon && !icon->isNull()
             ? ui::ImageModel::FromImageSkia(*icon)
             : ui::ImageModel::FromVectorIcon(vector_icons::kSearchIcon,
                                              kColorOmniboxResultsIcon);
}

}  // namespace munkin
