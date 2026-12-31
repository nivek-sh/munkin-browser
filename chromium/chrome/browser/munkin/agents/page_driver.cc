// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/page_driver.h"

#include <algorithm>
#include <array>
#include <utility>

#include "base/functional/bind.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/munkin/agents/sensitive_actions.h"
#include "chrome/browser/munkin/agents/timed_callback.h"
#include "chrome/common/actor.mojom.h"
#include "chrome/common/actor/actor_constants.h"
#include "chrome/common/chrome_render_frame.mojom.h"
#include "components/input/native_web_keyboard_event.h"
#include "components/page_content_annotations/content/browser/page_settled_monitor.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/reload_type.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "mojo/public/cpp/bindings/associated_remote.h"
#include "net/base/net_errors.h"
#include "third_party/abseil-cpp/absl/functional/overload.h"
#include "third_party/blink/public/common/associated_interfaces/associated_interface_provider.h"
#include "third_party/blink/public/mojom/content_extraction/ai_page_content.mojom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "ui/events/base_event_utils.h"
#include "ui/events/event.h"
#include "ui/events/keycodes/dom/dom_code.h"
#include "ui/events/keycodes/dom/dom_key.h"
#include "ui/events/keycodes/keyboard_codes.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/skia_conversions.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace munkin {

namespace {

constexpr base::TimeDelta kTimeToDescribe = base::Seconds(6);
constexpr base::TimeDelta kTimeToLoad = base::Seconds(30);
constexpr base::TimeDelta kTimeToAct = base::Seconds(20);
constexpr base::TimeDelta kTimeToDraw = base::Seconds(3);
constexpr base::TimeDelta kTimeToCopy = base::Seconds(5);
constexpr int kPictureQuality = 85;

struct Key {
  std::string_view name;
  ui::KeyboardCode code;
  ui::DomCode dom_code;
  ui::DomKey dom_key;
  // What it types, if it does.
  char16_t character = 0;
};

constexpr auto kKeys = std::to_array<Key>({
    {"Enter", ui::VKEY_RETURN, ui::DomCode::ENTER, ui::DomKey::ENTER, u'\r'},
    {"Escape", ui::VKEY_ESCAPE, ui::DomCode::ESCAPE, ui::DomKey::ESCAPE},
    {"Tab", ui::VKEY_TAB, ui::DomCode::TAB, ui::DomKey::TAB},
    {"Space", ui::VKEY_SPACE, ui::DomCode::SPACE,
     ui::DomKey::FromCharacter(' '), u' '},
    {"Backspace", ui::VKEY_BACK, ui::DomCode::BACKSPACE, ui::DomKey::BACKSPACE},
    {"Delete", ui::VKEY_DELETE, ui::DomCode::DEL, ui::DomKey::DEL},
    {"ArrowUp", ui::VKEY_UP, ui::DomCode::ARROW_UP, ui::DomKey::ARROW_UP},
    {"ArrowDown", ui::VKEY_DOWN, ui::DomCode::ARROW_DOWN,
     ui::DomKey::ARROW_DOWN},
    {"ArrowLeft", ui::VKEY_LEFT, ui::DomCode::ARROW_LEFT,
     ui::DomKey::ARROW_LEFT},
    {"ArrowRight", ui::VKEY_RIGHT, ui::DomCode::ARROW_RIGHT,
     ui::DomKey::ARROW_RIGHT},
    {"PageUp", ui::VKEY_PRIOR, ui::DomCode::PAGE_UP, ui::DomKey::PAGE_UP},
    {"PageDown", ui::VKEY_NEXT, ui::DomCode::PAGE_DOWN, ui::DomKey::PAGE_DOWN},
    {"Home", ui::VKEY_HOME, ui::DomCode::HOME, ui::DomKey::HOME},
    {"End", ui::VKEY_END, ui::DomCode::END, ui::DomKey::END},
});

constexpr auto kKeyNames = [] {
  std::array<std::string_view, kKeys.size()> names;
  std::ranges::transform(kKeys, names.begin(), &Key::name);
  return names;
}();

PageError MakeStaleError() {
  return {"stale_ref",
          "This element isn't in the page anymore. Use page_snapshot to see "
          "what there is now."};
}

PageError MakeNotAllowedError() {
  return {"site_not_allowed",
          "That part of the page is from a site that you can't use."};
}

GURL GetSiteUrl(content::RenderFrameHost* host) {
  return host->GetLastCommittedOrigin()
      .GetTupleOrPrecursorTupleIfOpaque()
      .GetURL();
}

// The process of a page only takes actions in the top one of the frames that
// it has together.
content::RenderFrameHost* GetLocalRoot(content::RenderFrameHost* host) {
  while (host->GetParent() && host->GetParent()->GetRenderWidgetHost() ==
                                  host->GetRenderWidgetHost()) {
    host = host->GetParent();
  }
  return host;
}

actor::mojom::ToolActionPtr ToMojom(const PageAction& action) {
  namespace mojom = actor::mojom;
  return std::visit(
      absl::Overload{
          [](const ClickAction& click) {
            return mojom::ToolAction::NewClick(mojom::ClickAction::New(
                click.is_right ? mojom::ClickType::kRight
                               : mojom::ClickType::kLeft,
                click.is_double ? mojom::ClickCount::kDouble
                                : mojom::ClickCount::kSingle));
          },
          [](const TypeAction& type) {
            return mojom::ToolAction::NewType(mojom::TypeAction::New(
                type.appends ? mojom::TypeAction::Mode::kAppend
                             : mojom::TypeAction::Mode::kDeleteExisting,
                type.text, type.submits));
          },
          [](const SelectAction& select) {
            return mojom::ToolAction::NewSelect(mojom::SelectAction::New(
                select.option,
                select.is_value ? mojom::SelectAction::OptionMatchMode::kValue
                                : mojom::SelectAction::OptionMatchMode::kText));
          },
          [](const ScrollAction& scroll) {
            using Direction = blink::mojom::ScrollDirectionPhysical;
            Direction direction = Direction::kDown;
            switch (scroll.direction) {
              case ScrollAction::Direction::kUp:
                direction = Direction::kUp;
                break;
              case ScrollAction::Direction::kDown:
                break;
              case ScrollAction::Direction::kLeft:
                direction = Direction::kLeft;
                break;
              case ScrollAction::Direction::kRight:
                direction = Direction::kRight;
                break;
            }
            return mojom::ToolAction::NewScroll(mojom::ScrollAction::New(
                direction,
                scroll.amount == ScrollAction::Amount::kPixels
                    ? mojom::ScrollAmount::NewDistance(scroll.pixels)
                    : mojom::ScrollAmount::NewGranularity(
                          scroll.amount == ScrollAction::Amount::kPage
                              ? ui::ScrollGranularity::kScrollByPage
                              : ui::ScrollGranularity::kScrollByDocument)));
          },
          [](const HoverAction&) {
            return mojom::ToolAction::NewMouseMove(
                mojom::MouseMoveAction::New());
          },
          [](const KeyAction&) -> mojom::ToolActionPtr { NOTREACHED(); }},
      action);
}

std::optional<PageError> ToError(actor::mojom::ActionResultCode code) {
  using Code = actor::mojom::ActionResultCode;
  const auto not_actionable = [](std::string message) {
    return PageError{"not_actionable", std::move(message)};
  };
  switch (code) {
    case Code::kOk:
      return std::nullopt;
    case Code::kInvalidDomNodeId:
    case Code::kFrameLocationChangedSinceObservation:
    case Code::kObservedTargetElementDestroyed:
    case Code::kObservedTargetElementChanged:
      return MakeStaleError();
    case Code::kFrameWentAway:
    case Code::kExecutorDestroyed:
    case Code::kRendererCrashed:
      return PageError{"page_gone", "The page has closed or has failed."};
    case Code::kToolTimeout:
    case Code::kExecutorBusy:
      return PageError{"timeout", "The page isn't answering. Try again later."};
    case Code::kElementDisabled:
      return not_actionable("The element is disabled.");
    case Code::kElementOffscreen:
    case Code::kCoordinatesOutOfBounds:
      return not_actionable("The element can't be seen in the page.");
    case Code::kTargetNodeInteractionPointObscured:
      return not_actionable(
          "Something else covers the element, like a dialog or a banner. Deal "
          "with it first.");
    case Code::kScrollOffsetDidNotChange:
      return not_actionable("There's nothing else in that direction.");
    case Code::kScrollNoScrollingElement:
    case Code::kScrollTargetNotUserScrollable:
      return not_actionable(
          "This can't scroll in that direction. Without ref, it's the whole "
          "page.");
    case Code::kSelectInvalidElement:
      return not_actionable(
          "This isn't a list of options. If it's a list that the page has made "
          "on its own, click it and then its option.");
    case Code::kSelectNoSuchOption:
      return not_actionable("The list doesn't have this option.");
    case Code::kSelectOptionDisabled:
      return not_actionable("This option is disabled.");
    case Code::kTypeTargetNotElement:
    case Code::kTypeTargetNotFocusable:
    case Code::kTypeUnsupportedCharacters:
      return not_actionable("It isn't possible to type here.");
    default:
      return not_actionable("The page hasn't let it happen.");
  }
}

std::optional<std::vector<uint8_t>> EncodePicture(
    const SkBitmap& picture,
    const gfx::Size& size,
    const std::optional<gfx::Rect>& bounds,
    const std::vector<gfx::Rect>& hidden) {
  SkBitmap copy;
  if (!copy.tryAllocPixels(picture.info()) ||
      !picture.readPixels(copy.pixmap())) {
    return std::nullopt;
  }
  SkCanvas canvas(copy);
  for (const gfx::Rect& rect : hidden) {
    canvas.drawRect(gfx::RectToSkRect(rect), SkPaint());
  }
  if (bounds) {
    SkBitmap part;
    const gfx::Rect visible = gfx::IntersectRects(*bounds, gfx::Rect(size));
    if (visible.IsEmpty() ||
        !copy.extractSubset(&part, gfx::RectToSkIRect(visible))) {
      return std::nullopt;
    }
    return gfx::JPEGCodec::Encode(part, kPictureQuality);
  }
  return gfx::JPEGCodec::Encode(copy, kPictureQuality);
}

}  // namespace

struct PageDriver::Invocation {
  DoneCallback callback;
  // The frame that has it.
  content::GlobalRenderFrameHostId host;
  mojo::AssociatedRemote<chrome::mojom::ChromeRenderFrame> frame;
  std::unique_ptr<Settling> settling;
  base::OneShotTimer timer;
};

PageDriver::PageDriver(content::WebContents* contents, DecideCallback decide)
    : content::WebContentsObserver(contents), decide_(std::move(decide)) {}

PageDriver::~PageDriver() {
  // The page won't answer anymore. Later, because it's still being closed.
  for (const auto& [id, answer] : describing_) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(answer, std::nullopt));
  }
}

void PageDriver::Enqueue(Task task) {
  tasks_.push_back(std::move(task));
  RunNextTask();
}

void PageDriver::RunNextTask() {
  if (is_busy_ || tasks_.empty()) {
    return;
  }
  is_busy_ = true;
  Task task = std::move(tasks_.front());
  tasks_.pop_front();
  std::move(task).Run(base::ScopedClosureRunner(
      base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](base::WeakPtr<PageDriver> driver) {
            if (driver) {
              driver->is_busy_ = false;
              driver->RunNextTask();
            }
          },
          weak_factory_.GetWeakPtr()))));
}

bool PageDriver::IsAllowed(content::RenderFrameHost* host) const {
  // What's inside of something that isn't allowed isn't either.
  for (; host; host = host->GetParentOrOuterDocument()) {
    if (decide_.Run(GetSiteUrl(host)) != SiteDecision::kAllowed ||
        (host->GetParentOrOuterDocument() &&
         IsCaptcha(host->GetLastCommittedURL()))) {
      return false;
    }
  }
  return true;
}

GURL PageDriver::GetSite(const std::string& document) const {
  const auto it = documents_.find(document);
  content::RenderFrameHost* const host =
      it == documents_.end() ? nullptr : it->second.AsRenderFrameHostIfValid();
  return host ? GetSiteUrl(host) : GURL();
}

void PageDriver::Describe(DescribeCallback callback) {
  if (!web_contents() ||
      !web_contents()->GetPrimaryMainFrame()->IsRenderFrameLive()) {
    std::move(callback).Run(std::nullopt);
    return;
  }
  auto options = optimization_guide::ActionableAIPageContentOptions(
      /*on_critical_path=*/true);
  options->include_passwords_for_redaction = true;
  options->include_sensitive_payments_for_redaction = true;
  options->include_otps_for_redaction = true;
  const auto answer = AnswerBefore(kTimeToDescribe, std::move(callback));
  const int description = ++last_description_;
  describing_.emplace(description, answer);
  optimization_guide::GetAIPageContent(
      web_contents(), std::move(options),
      base::BindOnce(&PageDriver::OnDescribed, weak_factory_.GetWeakPtr(),
                     description));
}

void PageDriver::OnDescribed(
    int description,
    optimization_guide::AIPageContentResultOrError result) {
  const auto callback = std::move(describing_.extract(description).mapped());
  if (!result.has_value()) {
    callback.Run(std::nullopt);
    return;
  }
  documents_.clear();
  PageDocuments documents;
  for (const auto& [id, document] : result->document_identifiers) {
    if (content::RenderFrameHost* const host =
            document.AsRenderFrameHostIfValid()) {
      documents_.insert_or_assign(id, document);
      content::RenderFrameHost* const parent = host->GetParentOrOuterDocument();
      const GURL site = GetSiteUrl(host);
      documents[id] = {
          .site = std::string(site.host()),
          .is_allowed = IsAllowed(host),
          .can_ask = parent && IsAllowed(parent) &&
                     decide_.Run(site) == SiteDecision::kAsk,
          .is_captcha = parent && IsCaptcha(host->GetLastCommittedURL())};
    }
  }
  PageTree tree(result->proto, documents, refs_);
  tree.Hide(result->visible_bounding_boxes_for_redaction);
  callback.Run(std::move(tree));
}

void PageDriver::Find(
    int ref,
    base::OnceCallback<void(std::optional<gfx::Rect>)> callback) {
  Describe(base::BindOnce(
      [](base::WeakPtr<PageDriver> driver, int ref,
         base::OnceCallback<void(std::optional<gfx::Rect>)> callback,
         std::optional<PageTree> tree) {
        const PageElement* const element =
            driver && tree ? tree->Find(ref) : nullptr;
        std::move(callback).Run(
            element && !element->bounds.IsEmpty()
                ? std::make_optional(driver->ToView(element->bounds))
                : std::nullopt);
      },
      weak_factory_.GetWeakPtr(), ref, std::move(callback)));
}

gfx::Rect PageDriver::ToView(const gfx::Rect& bounds) const {
  const content::RenderWidgetHostView* const view =
      web_contents() ? web_contents()->GetRenderWidgetHostView() : nullptr;
  return view ? gfx::ScaleToEnclosingRect(bounds,
                                          1.f / view->GetDeviceScaleFactor())
              : gfx::Rect();
}

void PageDriver::WaitIfLoading(base::OnceClosure callback) {
  if (!web_contents()->IsLoading()) {
    std::move(callback).Run();
    return;
  }
  Settle(PrepareToSettle(web_contents()->GetPrimaryMainFrame()),
         std::move(callback));
}

void PageDriver::Navigate(const GURL& url, DoneCallback callback) {
  content::NavigationController::LoadURLParams params(url);
  params.transition_type = ui::PAGE_TRANSITION_TYPED;
  StartToNavigate(std::move(callback));
  web_contents()->GetController().LoadURLWithParams(params);
  CheckNavigation();
}

void PageDriver::Navigate(int offset, DoneCallback callback) {
  content::NavigationController& controller = web_contents()->GetController();
  if (offset && !controller.CanGoToOffset(offset)) {
    std::move(callback).Run(PageError{
        "not_actionable", "There's no other page in that direction."});
    return;
  }
  content::NavigationEntry* const entry = controller.GetLastCommittedEntry();
  if (!offset && entry && entry->GetHasPostData()) {
    std::move(callback).Run(
        PageError{"not_actionable",
                  "This page is the answer to a form, and loading it again "
                  "would send it twice. Use its URL instead."});
    return;
  }
  StartToNavigate(std::move(callback));
  if (offset) {
    controller.GoToOffset(offset);
  } else {
    controller.Reload(content::ReloadType::NORMAL, /*check_for_repost=*/true);
  }
  CheckNavigation();
}

void PageDriver::OnNavigationRefused() {
  if (navigation_callback_) {
    FinishNavigation(PageError{
        "not_loaded",
        "The page asks before leaving it, because there may be changes that "
        "aren't saved. To lose them, close it with page_close and open another "
        "one."});
  }
}

void PageDriver::StartToNavigate(DoneCallback callback) {
  // Later, because the page is still telling that it has finished, and it can't
  // close then.
  navigation_callback_ =
      base::BindPostTaskToCurrentDefault(std::move(callback));
  StartNavigationTimer();
}

void PageDriver::StartNavigationTimer() {
  if (is_held_) {
    return;
  }
  navigation_timer_.Start(
      FROM_HERE, kTimeToLoad,
      base::BindOnce(
          &PageDriver::FinishNavigation, base::Unretained(this),
          PageError{"timeout",
                    "The page is taking too long to load. Use page_snapshot "
                    "later to see if it has."}));
}

void PageDriver::SetHeld(bool is_held) {
  is_held_ = is_held;
  if (is_held) {
    navigation_timer_.Stop();
    if (invocation_) {
      invocation_->timer.Stop();
    }
    return;
  }
  if (navigation_callback_) {
    StartNavigationTimer();
  }
  if (invocation_) {
    StartActionTimer();
  }
}

void PageDriver::Interrupt(const PageError& error) {
  if (navigation_callback_) {
    FinishNavigation(error);
  }
  if (invocation_) {
    const std::unique_ptr<Invocation> interrupted = std::move(invocation_);
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(interrupted->callback), error));
  }
}

void PageDriver::CheckNavigation() {
  // Something can stop it before it starts, and then nothing else tells it.
  if (navigation_callback_ && !web_contents()->IsLoading() &&
      !web_contents()->GetController().GetPendingEntry()) {
    FinishNavigation(
        PageError{"not_loaded", "It hasn't been possible to load the page."});
  }
}

void PageDriver::FinishNavigation(std::optional<PageError> error) {
  navigation_timer_.Stop();
  if (error) {
    std::move(navigation_callback_).Run(std::move(error));
    return;
  }
  Settle(PrepareToSettle(web_contents()->GetPrimaryMainFrame()),
         base::BindOnce(std::move(navigation_callback_), std::nullopt));
}

void PageDriver::Act(const PageNode* node,
                     const PageAction& action,
                     DoneCallback callback) {
  if (const auto* const key = std::get_if<KeyAction>(&action)) {
    PressKey(key->key, std::move(callback));
    return;
  }
  content::RenderFrameHost* host = web_contents()->GetPrimaryMainFrame();
  if (node) {
    const auto document = documents_.find(node->document);
    host = document == documents_.end()
               ? nullptr
               : document->second.AsRenderFrameHostIfValid();
  }
  if (!host || !host->IsRenderFrameLive()) {
    std::move(callback).Run(MakeStaleError());
    return;
  }
  if (!IsAllowed(host)) {
    std::move(callback).Run(MakeNotAllowedError());
    return;
  }
  host = GetLocalRoot(host);

  const int id = node ? node->id : actor::kRootElementDomNodeId;
  auto invocation = actor::mojom::ToolInvocation::New();
  // There's no task, but it can't be null.
  invocation->task_id = actor::TaskId(1);
  invocation->action = ToMojom(action);
  invocation->target = actor::mojom::ToolTarget::NewDomNodeId(id);
  if (node) {
    invocation->observed_target = actor::mojom::ObservedToolTarget::New(
        blink::mojom::AIPageContentAttributes::New());
    invocation->observed_target->node_attribute->dom_node_id = id;
  }

  invocation_ = std::make_unique<Invocation>();
  invocation_->callback = std::move(callback);
  invocation_->host = host->GetGlobalId();
  invocation_->settling = PrepareToSettle(host);
  StartActionTimer();
  host->GetRemoteAssociatedInterfaces()->GetInterface(&invocation_->frame);
  invocation_->frame.set_disconnect_handler(base::BindOnce(
      &PageDriver::OnFrameGone, base::Unretained(this), invocation_->host));

  Focus();
  invocation_->frame->InvokeTool(
      std::move(invocation),
      base::BindOnce(
          [](PageDriver* driver, actor::mojom::ActionResultPtr result) {
            driver->OnActed(
                result->code,
                result->code == actor::mojom::ActionResultCode::kOk ||
                    result->requires_page_stabilization);
          },
          // It owns the pipe.
          base::Unretained(this)));
}

void PageDriver::StartActionTimer() {
  if (is_held_) {
    return;
  }
  invocation_->timer.Start(
      FROM_HERE, kTimeToAct,
      base::BindOnce(&PageDriver::OnActed, base::Unretained(this),
                     actor::mojom::ActionResultCode::kToolTimeout,
                     /*has_done_something=*/false));
}

void PageDriver::OnActed(actor::mojom::ActionResultCode code,
                         bool has_done_something) {
  const std::unique_ptr<Invocation> done = std::move(invocation_);
  if (code == actor::mojom::ActionResultCode::kToolTimeout) {
    done->frame->CancelTool(actor::TaskId(1));
  }
  base::OnceClosure answer = base::BindPostTaskToCurrentDefault(
      base::BindOnce(std::move(done->callback), ToError(code)));
  if (has_done_something) {
    Settle(std::move(done->settling), std::move(answer));
  } else {
    std::move(answer).Run();
  }
}

void PageDriver::OnFrameGone(content::GlobalRenderFrameHostId host) {
  if (invocation_ && invocation_->host == host) {
    // It has gone to another page, which is what most links do.
    OnActed(actor::mojom::ActionResultCode::kOk, /*has_done_something=*/true);
  }
}

void PageDriver::PressKey(std::string_view name, DoneCallback callback) {
  const auto key = std::ranges::find(kKeys, name, &Key::name);
  if (key == kKeys.end()) {
    std::move(callback).Run(
        PageError{"invalid_arguments", "There's no key with this name."});
    return;
  }
  Focus();
  content::RenderFrameHost* host = web_contents()->GetFocusedFrame();
  if (!host) {
    host = web_contents()->GetPrimaryMainFrame();
  }
  if (!IsAllowed(host)) {
    std::move(callback).Run(MakeNotAllowedError());
    return;
  }

  std::unique_ptr<Settling> settling = PrepareToSettle(host);
  content::RenderWidgetHost* const widget = host->GetRenderWidgetHost();
  const ui::KeyEvent press(ui::EventType::kKeyPressed, key->code, key->dom_code,
                           ui::EF_NONE, key->dom_key, ui::EventTimeForNow());
  const ui::KeyEvent release(ui::EventType::kKeyReleased, key->code,
                             key->dom_code, ui::EF_NONE, key->dom_key,
                             ui::EventTimeForNow());
  widget->ForwardKeyboardEvent(input::NativeWebKeyboardEvent(press));
  if (key->character) {
    widget->ForwardKeyboardEvent(
        input::NativeWebKeyboardEvent(press, key->character));
  }
  widget->ForwardKeyboardEvent(input::NativeWebKeyboardEvent(release));
  Settle(std::move(settling),
         base::BindOnce(std::move(callback), std::nullopt));
}

void PageDriver::Focus() {
  // Only for the page: no window gets it.
  web_contents()->GetPrimaryMainFrame()->GetRenderWidgetHost()->Focus();
}

// static
std::unique_ptr<PageDriver::Settling> PageDriver::PrepareToSettle(
    content::RenderFrameHost* frame) {
  return std::make_unique<Settling>(
      frame, std::make_unique<Settling::Delegate>(Settling::PageStabilityConfig{
                 .supports_paint_stability = true}));
}

void PageDriver::Settle(std::unique_ptr<Settling> settling,
                        base::OnceClosure callback) {
  settling_ = std::move(settling);
  // Later, because it's still using itself when it finishes.
  settling_->Wait(
      web_contents(),
      base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](base::WeakPtr<PageDriver> driver, base::OnceClosure callback) {
            if (driver) {
              driver->settling_.reset();
              std::move(callback).Run();
            }
          },
          weak_factory_.GetWeakPtr(), std::move(callback))));
}

void PageDriver::TakePicture(std::optional<gfx::Rect> bounds,
                             std::vector<gfx::Rect> hidden,
                             PictureCallback callback) {
  // A tab that nobody sees doesn't draw anything otherwise.
  base::ScopedClosureRunner capturer = web_contents()->IncrementCapturerCount(
      gfx::Size(), /*stay_hidden=*/true, /*stay_awake=*/false,
      /*is_activity=*/false);
  const auto on_drawn = AnswerBefore<bool>(
      kTimeToDraw,
      base::BindOnce(&PageDriver::CopyPicture, weak_factory_.GetWeakPtr(),
                     bounds, std::move(hidden),
                     std::move(callback).Then(capturer.Release())));
  web_contents()->GetPrimaryMainFrame()->InsertVisualStateCallback(
      base::BindOnce([](bool is_drawn) {
        return std::optional(is_drawn);
      }).Then(on_drawn));
}

void PageDriver::CopyPicture(std::optional<gfx::Rect> bounds,
                             std::vector<gfx::Rect> hidden,
                             PictureCallback callback,
                             std::optional<bool> is_drawn) {
  content::RenderWidgetHostView* const view =
      web_contents() ? web_contents()->GetRenderWidgetHostView() : nullptr;
  if (!view) {
    std::move(callback).Run(std::nullopt);
    return;
  }
  // The page measures in pixels of the screen, and the picture is as big as the
  // page without its scale.
  const float scale = 1.f / view->GetDeviceScaleFactor();
  const auto to_picture = [scale](const gfx::Rect& rect) {
    return gfx::ScaleToEnclosingRect(rect, scale);
  };
  bounds = bounds.transform(to_picture);
  std::ranges::transform(hidden, hidden.begin(), to_picture);
  const gfx::Size size = view->GetViewBounds().size();
  view->CopyFromSurface(
      gfx::Rect(), size, kTimeToCopy,
      base::BindPostTaskToCurrentDefault(base::BindOnce(
          [](const gfx::Size& size, std::optional<gfx::Rect> bounds,
             std::vector<gfx::Rect> hidden, PictureCallback callback,
             const content::CopyFromSurfaceResult& result) {
            if (!result.has_value() || result->bitmap.drawsNothing()) {
              std::move(callback).Run(std::nullopt);
              return;
            }
            base::ThreadPool::PostTaskAndReplyWithResult(
                FROM_HERE, {base::TaskPriority::USER_VISIBLE},
                base::BindOnce(&EncodePicture, result->bitmap, size, bounds,
                               std::move(hidden)),
                std::move(callback));
          },
          size, bounds, std::move(hidden), std::move(callback))));
}

void PageDriver::DidFinishNavigation(content::NavigationHandle* navigation) {
  if (!navigation_callback_ || !navigation->IsInPrimaryMainFrame()) {
    return;
  }
  if (navigation->IsDownload()) {
    FinishNavigation(
        PageError{"not_loaded", "It's a file to download, and not a page."});
  } else if (!navigation->HasCommitted() || navigation->IsErrorPage()) {
    FinishNavigation(PageError{
        "not_loaded",
        base::StrCat({"It hasn't been possible to load the page: ",
                      net::ErrorToShortString(navigation->GetNetErrorCode()),
                      "."})});
  } else {
    FinishNavigation(std::nullopt);
  }
}

void PageDriver::RenderFrameHostChanged(content::RenderFrameHost* old_host,
                                        content::RenderFrameHost* new_host) {
  if (old_host) {
    OnFrameGone(old_host->GetGlobalId());
  }
}

void PageDriver::RenderFrameDeleted(content::RenderFrameHost* host) {
  OnFrameGone(host->GetGlobalId());
}

base::span<const std::string_view> GetPageKeys() {
  return kKeyNames;
}

}  // namespace munkin
