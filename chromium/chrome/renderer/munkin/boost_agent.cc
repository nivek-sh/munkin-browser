// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/renderer/munkin/boost_agent.h"

#include <optional>
#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "content/public/renderer/render_frame.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_registry.h"
#include "third_party/blink/public/platform/web_isolated_world_info.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_css_origin.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_element.h"
#include "third_party/blink/public/web/web_frame_widget.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "third_party/blink/public/web/web_script_source.h"

namespace munkin {

namespace {

constexpr char kStyleKey[] = "munkin-boost";
constexpr char kBackgroundKey[] = "munkin-boost-background";

// Any background that the page gives to its root wins over this one.
constexpr char kBackgroundCss[] =
    "@media screen{:root{background-color:Canvas}}";

// The filters of the style are loaded when an element needs them, and by then
// the policy of the page may not let them. This makes it happen now, in a world
// with a policy of its own. The filter of the photos needs one, and there may
// not be any yet. It's gone before anyone can see it.
constexpr char kLoadFilters[] = R"js({
    const root = document.documentElement;
    const photo = root.appendChild(new Image());
    getComputedStyle(root).filter;
    getComputedStyle(photo).filter;
    photo.remove();
})js";

void SetUpWorld() {
  static bool is_set_up = false;
  if (!is_set_up) {
    is_set_up = true;
    blink::WebIsolatedWorldInfo info;
    info.security_origin = blink::WebSecurityOrigin(url::Origin());
    info.human_readable_name = blink::WebString::FromUtf8("Munkin");
    // It allows everything, instead of what the page allows.
    info.content_security_policy = blink::WebString::FromUtf8("");
    blink::SetIsolatedWorldInfo(ISOLATED_WORLD_ID_MUNKIN, info);
  }
}

}  // namespace

BoostAgent::BoostAgent(content::RenderFrame* render_frame)
    : content::RenderFrameObserver(render_frame),
      content::RenderFrameObserverTracker<BoostAgent>(render_frame) {
  SetUpWorld();
  render_frame->GetAssociatedInterfaceRegistry()
      ->AddInterface<mojom::BoostAgent>(
          base::BindRepeating(&BoostAgent::Bind, base::Unretained(this)));
}

BoostAgent::~BoostAgent() = default;

void BoostAgent::LoadFilters() {
  if (has_style_) {
    render_frame()->GetWebFrame()->ExecuteScriptInIsolatedWorld(
        ISOLATED_WORLD_ID_MUNKIN,
        blink::WebScriptSource(blink::WebString::FromUtf8(kLoadFilters)),
        blink::BackForwardCacheAware::kAllow);
  }
}

void BoostAgent::DidCreateDocumentElement() {
  has_style_ = false;
  has_background_ = false;
  Apply();
}

void BoostAgent::DidDispatchDOMContentLoadedEvent() {
  UpdateBackground();
}

void BoostAgent::DidFinishLoad() {
  UpdateBackground();
}

void BoostAgent::DidFinishSameDocumentNavigation() {
  UpdateBackground();
}

void BoostAgent::OnDestruct() {
  delete this;
}

void BoostAgent::SetStyle(const std::string& css,
                          float text_zoom,
                          bool needs_background,
                          bool is_for_next_document) {
  css_ = css;
  text_zoom_ = text_zoom;
  needs_background_ = needs_background;
  if (!is_for_next_document) {
    Apply();
    LoadFilters();
  }
}

void BoostAgent::RunScript(const std::u16string& script,
                           RunScriptCallback callback) {
  const blink::WebScriptSource source{blink::WebString::FromUtf16(script)};
  render_frame()->GetWebFrame()->RequestExecuteScript(
      ISOLATED_WORLD_ID_MUNKIN, base::span_from_ref(source),
      blink::mojom::UserActivationOption::kDoNotActivate,
      blink::mojom::EvaluationTiming::kSynchronous,
      blink::mojom::LoadEventBlockingOption::kDoNotBlock,
      base::BindOnce(
          [](RunScriptCallback callback, std::optional<base::Value> result,
             base::TimeTicks start_time) {
            std::move(callback).Run(result ? std::move(*result)
                                           : base::Value());
          },
          mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(callback),
                                                      base::Value())),
      blink::BackForwardCacheAware::kAllow,
      blink::mojom::WantResultOption::kWantResult,
      blink::mojom::PromiseResultOption::kAwait, blink::WebString());
}

void BoostAgent::Bind(
    mojo::PendingAssociatedReceiver<mojom::BoostAgent> receiver) {
  receivers_.Add(this, std::move(receiver));
}

void BoostAgent::Apply() {
  blink::WebLocalFrame* const frame = render_frame()->GetWebFrame();
  // It keeps the one of the last page if nobody changes it.
  if (blink::WebFrameWidget* const widget = frame->FrameWidget();
      widget && widget->TextZoomFactor() != text_zoom_) {
    widget->SetTextZoomFactor(text_zoom_);
  }
  UpdateBackground();
  if (css_.empty() && !has_style_) {
    return;
  }
  const blink::WebStyleSheetKey key = blink::WebString::FromUtf8(kStyleKey);
  blink::WebDocument document = frame->GetDocument();
  if (has_style_) {
    document.RemoveInsertedStyleSheet(key, blink::WebCssOrigin::kUser);
  }
  has_style_ = !css_.empty();
  if (has_style_) {
    document.InsertStyleSheet(blink::WebString::FromUtf8(css_), &key,
                              blink::WebCssOrigin::kUser);
  }
}

void BoostAgent::UpdateBackground() {
  if (!needs_background_ && !has_background_) {
    return;
  }
  blink::WebDocument document = render_frame()->GetWebFrame()->GetDocument();
  // The one of the body is for the whole page only if the root has none.
  blink::WebElement body = document.Body();
  const auto body_has = [&](const char* property, const char* none) {
    return !body.IsNull() &&
           body.GetComputedValue(blink::WebString::FromUtf8(property)).Utf8() !=
               none;
  };
  const bool needs_background =
      needs_background_ && !body_has("background-color", "rgba(0, 0, 0, 0)") &&
      !body_has("background-image", "none");
  if (needs_background == has_background_) {
    return;
  }
  has_background_ = needs_background;
  const blink::WebStyleSheetKey key =
      blink::WebString::FromUtf8(kBackgroundKey);
  if (has_background_) {
    document.InsertStyleSheet(blink::WebString::FromUtf8(kBackgroundCss), &key,
                              blink::WebCssOrigin::kUser);
  } else {
    document.RemoveInsertedStyleSheet(key, blink::WebCssOrigin::kUser);
  }
}

}  // namespace munkin
