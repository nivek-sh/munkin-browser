// Copyright 2026 The Munkin Authors
// You can use, redistribute, and/or modify this source code under
// the terms of the GPL-3.0 license that can be found in the LICENSE file.

#include "chrome/browser/munkin/agents/agent_page.h"

#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/munkin/agents/page_guard.h"
#include "chrome/browser/munkin/agents/page_tree.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/munkin/spaces/space_container.h"
#include "chrome/browser/ui/munkin/spaces/spaces_service.h"
#include "chrome/browser/ui/prefs/prefs_tab_helper.h"
#include "content/public/browser/file_select_listener.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/page_navigator.h"
#include "content/public/browser/preloading.h"
#include "content/public/browser/site_instance.h"
#include "content/public/browser/storage_partition_config.h"
#include "content/public/browser/web_contents.h"
#include "ui/aura/client/window_parenting_client.h"
#include "ui/aura/window.h"
#include "ui/base/window_open_disposition.h"
#include "ui/compositor/compositor.h"
#include "ui/views/widget/widget.h"
#include "ui/views/widget/widget_delegate.h"

namespace munkin {

namespace {

// A page can do as many things as it wants until the agent asks.
constexpr size_t kMaxEvents = 20;
constexpr size_t kMaxDialogSize = 500;

// The size of a normal window, and where the page would be in it, so that pages
// find nothing strange.
constexpr gfx::Rect kWindowBounds(40, 40, 1536, 864);
constexpr gfx::Rect kPageBounds(248, 56, 1280, 800);

// Everything that contents need before they load anything.
void PrepareContents(AgentPage::Owner* owner,
                     const std::string& space,
                     content::WebContents* contents) {
  PageGuard::CreateForWebContents(
      contents, base::BindRepeating(&AgentPage::Owner::CanVisit,
                                    base::Unretained(owner), space));
  // The fonts and the languages, for example.
  PrefsTabHelper::CreateForWebContents(contents);
  contents->SetAudioMuted(true);
}

// Returns what to call the place where `url` is.
std::string GetPlace(const GURL& url) {
  return url.has_host() ? std::string(url.host())
                        : base::StrCat({url.scheme(), ":"});
}

}  // namespace

// It exists for Windows, but it never shows, so it isn't in the taskbar or in
// Alt+Tab, and it can't have the focus.
class AgentPage::HiddenWindow : public aura::client::WindowParentingClient {
 public:
  explicit HiddenWindow(content::WebContents* contents) {
    views::Widget::InitParams params(
        views::Widget::InitParams::CLIENT_OWNS_WIDGET,
        views::Widget::InitParams::TYPE_WINDOW_FRAMELESS);
    params.delegate = &delegate_;
    params.activatable = views::Widget::InitParams::Activatable::kNo;
    params.bounds = kWindowBounds;
    params.dont_show_in_taskbar = true;
    widget_.Init(std::move(params));

    aura::Window* const window = widget_.GetNativeWindow();
    client_ = aura::client::GetWindowParentingClient(window);
    aura::client::SetWindowParentingClient(window->GetRootWindow(), this);
    aura::Window* const page = contents->GetNativeView();
    window->AddChild(page);
    page->SetBounds(kPageBounds);
    page->Show();
    // Only for us. The one of Windows, which is outside, isn't shown.
    window->Show();
    widget_.GetCompositor()->SetVisible(true);
  }
  ~HiddenWindow() override {
    aura::client::SetWindowParentingClient(
        widget_.GetNativeWindow()->GetRootWindow(), client_);
  }

  // aura::client::WindowParentingClient:
  aura::Window* GetDefaultParent(aura::Window* window,
                                 const gfx::Rect& bounds,
                                 const int64_t display_id) override {
    // The lists of options and the calendars of the page would be windows that
    // people see.
    return widget_.GetNativeWindow();
  }

 private:
  views::WidgetDelegate delegate_;
  views::Widget widget_;
  raw_ptr<aura::client::WindowParentingClient> client_ = nullptr;
};

AgentPage::AgentPage(Owner* owner,
                     std::string id,
                     std::string space,
                     std::unique_ptr<content::WebContents> contents)
    : content::WebContentsObserver(contents.get()),
      owner_(*owner),
      id_(std::move(id)),
      space_(std::move(space)),
      contents_(std::move(contents)) {
  contents_->SetDelegate(this);
  PageGuard::FromWebContents(contents_.get())
      ->set_blocked_callback(
          base::BindRepeating(&AgentPage::OnBlocked, base::Unretained(this)));
  capturer_ = contents_->IncrementCapturerCount(
      gfx::Size(), /*stay_hidden=*/false, /*stay_awake=*/false,
      /*is_activity=*/true);
  window_ = std::make_unique<HiddenWindow>(contents_.get());
  // The browser freezes the ones that it takes for hidden.
  contents_->UpdateWebContentsVisibility(content::Visibility::VISIBLE);
  driver_ = std::make_unique<PageDriver>(
      contents_.get(),
      base::BindRepeating(&Owner::CanVisit, base::Unretained(owner), space_));
}

AgentPage::~AgentPage() {
  driver_.reset();
  capturer_.RunAndReset();
  Observe(nullptr);
  contents_->SetDelegate(nullptr);
  contents_.reset();
}

// static
std::unique_ptr<content::WebContents>
AgentPage::CreateContents(Owner* owner, Profile* profile, const Space& space) {
  const std::optional<content::StoragePartitionConfig> partition =
      GetNewTabPartition(profile, space);
  content::WebContents::CreateParams params(
      profile, partition && !partition->is_default()
                   ? content::SiteInstance::CreateForFixedStoragePartition(
                         profile, GURL(), *partition)
                   : content::SiteInstance::Create(profile));
  params.enable_wake_locks = false;
  std::unique_ptr<content::WebContents> contents =
      content::WebContents::Create(params);
  PrepareContents(owner, space.id, contents.get());
  return contents;
}

base::ListValue AgentPage::TakeEvents() {
  return std::exchange(events_, base::ListValue());
}

void AgentPage::AddEvent(std::string_view type, base::DictValue details) {
  if (events_.size() < kMaxEvents) {
    details.Set("type", type);
    events_.Append(std::move(details));
  }
}

void AgentPage::OnBlocked(const GURL& url) {
  blocked_url_ = url;
  AddEvent("blocked", base::DictValue().Set("site", GetPlace(url)));
}

content::WebContents* AgentPage::OpenURLFromTab(
    content::WebContents* source,
    const content::OpenURLParams& params,
    base::OnceCallback<void(content::NavigationHandle&)> on_navigation) {
  if (params.disposition != WindowOpenDisposition::kCurrentTab) {
    return nullptr;
  }
  const base::WeakPtr<content::NavigationHandle> navigation =
      source->GetController().LoadURLWithParams(
          content::NavigationController::LoadURLParams(params));
  if (navigation && on_navigation) {
    std::move(on_navigation).Run(*navigation);
  }
  return source;
}

bool AgentPage::IsWebContentsCreationOverridden(
    content::RenderFrameHost* opener,
    content::SiteInstance* source_site_instance,
    content::mojom::WindowContainerType window_container_type,
    const GURL& opener_url,
    const std::string& frame_name,
    const GURL& target_url) {
  // If it's overridden, there's no page. Without an address, the opener writes
  // it, or goes somewhere else later.
  if (!target_url.is_empty() && !target_url.IsAboutBlank() &&
      !owner_->CanVisit(space_, target_url)) {
    OnBlocked(target_url);
    return true;
  }
  if (!owner_->CanAddPage()) {
    AddEvent("too_many_pages",
             base::DictValue().Set("site", GetPlace(target_url)));
    return true;
  }
  return false;
}

void AgentPage::WebContentsCreated(
    content::WebContents* source_contents,
    const content::GlobalRenderFrameHostId& opener_id,
    const std::string& frame_name,
    const GURL& target_url,
    content::WebContents* new_contents) {
  PrepareContents(&*owner_, space_, new_contents);
}

content::WebContents* AgentPage::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  if (!owner_->CanAddPage()) {
    if (was_blocked) {
      *was_blocked = true;
    }
    return nullptr;
  }
  content::WebContents* const added = new_contents.get();
  AddEvent("opened",
           base::DictValue().Set(
               "page", owner_->AddOpenedPage(*this, std::move(new_contents))));
  return added;
}

void AgentPage::CloseContents(content::WebContents* source) {
  // Later, because the page is still in it.
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(
                     [](base::WeakPtr<AgentPage> page) {
                       if (page) {
                         page->owner_->ClosePage(page.get());
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

bool AgentPage::TakeFocus(content::WebContents* source, bool reverse) {
  // There's nothing else to go to with Tab.
  return true;
}

void AgentPage::CanDownload(const GURL& url,
                            const std::string& request_method,
                            base::OnceCallback<void(bool)> callback) {
  AddEvent("download", base::DictValue()
                           .Set("site", GetPlace(url))
                           .Set("result", "not_allowed"));
  std::move(callback).Run(false);
}

bool AgentPage::HandleContextMenu(content::RenderFrameHost& render_frame_host,
                                  const content::ContextMenuParams& params) {
  return true;
}

content::JavaScriptDialogManager* AgentPage::GetJavaScriptDialogManager(
    content::WebContents* source) {
  return this;
}

void AgentPage::RunFileChooser(
    content::RenderFrameHost* render_frame_host,
    scoped_refptr<content::FileSelectListener> listener,
    const blink::mojom::FileChooserParams& params) {
  AddEvent("file_chooser", base::DictValue().Set("result", "cancelled"));
  listener->FileSelectionCanceled();
}

void AgentPage::EnumerateDirectory(
    content::WebContents* web_contents,
    scoped_refptr<content::FileSelectListener> listener,
    const base::FilePath& path) {
  listener->FileSelectionCanceled();
}

bool AgentPage::CanEnterFullscreenModeForTab(
    content::RenderFrameHost* requesting_frame) {
  return false;
}

content::PreloadingEligibility AgentPage::IsPrerender2Supported(
    content::WebContents& web_contents,
    content::PreloadingTriggerType trigger_type) {
  return content::PreloadingEligibility::kPreloadingDisabled;
}

void AgentPage::RunJavaScriptDialog(content::WebContents* web_contents,
                                    content::RenderFrameHost* render_frame_host,
                                    content::JavaScriptDialogType dialog_type,
                                    const std::u16string& message_text,
                                    const std::u16string& default_prompt_text,
                                    DialogClosedCallback callback,
                                    bool* did_suppress_message) {
  const bool is_alert = dialog_type == content::JAVASCRIPT_DIALOG_TYPE_ALERT;
  AddEvent("dialog",
           base::DictValue()
               .Set("text", base::TruncateUTF8ToByteSize(
                                CleanPageText(base::UTF16ToUTF8(message_text)),
                                kMaxDialogSize))
               .Set("answer", is_alert ? "accepted" : "cancelled"));
  std::move(callback).Run(/*success=*/is_alert, std::u16string());
}

void AgentPage::RunBeforeUnloadDialog(
    content::WebContents* web_contents,
    content::RenderFrameHost* render_frame_host,
    bool is_reload,
    DialogClosedCallback callback) {
  AddEvent("dialog", base::DictValue()
                         .Set("text",
                              "Leave the page? There may be changes "
                              "that aren't saved.")
                         .Set("answer", "cancelled"));
  std::move(callback).Run(/*success=*/false, std::u16string());
  driver_->OnNavigationRefused();
}

void AgentPage::CancelDialogs(content::WebContents* web_contents,
                              bool reset_state) {}

void AgentPage::DidFinishNavigation(content::NavigationHandle* navigation) {
  if (navigation->IsInPrimaryMainFrame() && navigation->HasCommitted()) {
    AddEvent("navigated",
             base::DictValue().Set("url", navigation->GetURL().spec()));
  }
}

void AgentPage::PrimaryMainFrameRenderProcessGone(
    base::TerminationStatus status) {
  AddEvent("crashed");
}

}  // namespace munkin
