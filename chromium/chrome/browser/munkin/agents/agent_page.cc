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
#include "chrome/browser/munkin/agents/agent_questions.h"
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
#include "ui/aura/window_occlusion_tracker.h"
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

// How long a tool waits for the person. The programs give up on the ones that
// take longer.
constexpr base::TimeDelta kTimeToHold = AgentQuestions::kTimeToWait;
// How long a download can take to say what it is.
constexpr base::TimeDelta kTimeToDownload = base::Seconds(8);
// How long after the person allows something the page can send a form for it.
constexpr base::TimeDelta kTimeToSend = base::Seconds(10);
// How long a page keeps drawing without anybody using it.
constexpr base::TimeDelta kTimeToSleep = base::Minutes(10);

// Everything that contents need before they load anything. `opener` is the page
// that opens them, or null.
void PrepareContents(AgentPage::Owner* owner,
                     const std::string& space,
                     content::WebContents* opener,
                     content::WebContents* contents) {
  PageGuard::CreateForWebContents(
      contents, owner, space,
      opener ? PageGuard::FromWebContents(opener) : nullptr);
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
    Take(contents);
    // Only for us. The one of Windows, which is outside, isn't shown.
    window->Show();
    widget_.GetCompositor()->SetVisible(true);
  }
  ~HiddenWindow() override {
    aura::client::SetWindowParentingClient(
        widget_.GetNativeWindow()->GetRootWindow(), client_);
  }

  // Puts the view of `contents` in it, from wherever it is.
  void Take(content::WebContents* contents) {
    // Otherwise, the page may be taken for one that can't be seen, and nothing
    // looks at it again.
    aura::WindowOcclusionTracker::ScopedPause pause;
    aura::Window* const page = contents->GetNativeView();
    widget_.GetNativeWindow()->AddChild(page);
    page->SetBounds(kPageBounds);
    page->Show();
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
  window_ = std::make_unique<HiddenWindow>(contents_.get());
  is_asleep_ = true;
  Use();
  driver_ = std::make_unique<PageDriver>(
      contents_.get(),
      base::BindRepeating(
          [](const PageGuard* guard, const GURL& url) {
            return guard->delegate().DecideVisit(*guard, url);
          },
          // It's of the contents, and the driver goes before them.
          base::Unretained(PageGuard::FromWebContents(contents_.get()))));
}

AgentPage::~AgentPage() {
  weak_factory_.InvalidateWeakPtrs();
  if (dialog_callback_) {
    std::move(dialog_callback_).Run(/*success=*/false, std::u16string());
  }
  driver_.reset();
  capturer_.RunAndReset();
  Observe(nullptr);
  if (contents_) {
    contents_->SetDelegate(nullptr);
    contents_.reset();
  }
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
  PrepareContents(owner, space.id, /*opener=*/nullptr, contents.get());
  return contents;
}

// static
void AgentPage::PrepareTaken(Owner* owner,
                             const std::string& space,
                             content::WebContents* contents) {
  PrepareContents(owner, space, /*opener=*/nullptr, contents);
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

void AgentPage::Use() {
  sleep_timer_.Start(FROM_HERE, kTimeToSleep,
                     base::BindOnce(&AgentPage::Sleep, base::Unretained(this)));
  if (!is_asleep_) {
    return;
  }
  is_asleep_ = false;
  Wake();
}

void AgentPage::Wake() {
  capturer_ = contents_->IncrementCapturerCount(
      gfx::Size(), /*stay_hidden=*/false, /*stay_awake=*/false,
      /*is_activity=*/true);
  // The browser freezes the ones that it takes for hidden.
  contents_->UpdateWebContentsVisibility(content::Visibility::VISIBLE);
}

void AgentPage::Sleep() {
  if (helper_ || holds_ || owner_->IsWatched()) {
    Use();
    return;
  }
  is_asleep_ = true;
  capturer_.RunAndReset();
  contents_->UpdateWebContentsVisibility(content::Visibility::HIDDEN);
  owner_->OnPageAsleep(this);
}

void AgentPage::GiveToPerson(Helper* helper) {
  Use();
  helper_ = helper;
  PageGuard::FromWebContents(contents_.get())->set_is_of_person(true);
  contents_->SetAudioMuted(false);
  driver_->Interrupt(MakeInControlError());
  // From here it's seen or not as any other tab. Awake by force, it couldn't be
  // frozen when its window is covered, and the browser would try.
  capturer_.RunAndReset();
}

void AgentPage::TakeBack() {
  helper_ = nullptr;
  PageGuard::FromWebContents(contents_.get())->set_is_of_person(false);
  contents_->SetAudioMuted(true);
  window_->Take(contents_.get());
  Wake();
  // It could do something in the page that isn't what it saw.
  driver_->refs().KeepOnly(PageDocuments());
  AddEvent("used_by_person",
           base::DictValue().Set(
               "hint",
               "The person has used this page, so it may be different, and the "
               "refs from before are gone. Use page_snapshot."));
  Use();
  StopWaitingIfFree();
}

std::unique_ptr<content::WebContents> AgentPage::ReleaseContents() {
  if (helper_) {
    helper_->LetGo(contents_.get());
  }
  sleep_timer_.Stop();
  driver_.reset();
  capturer_.RunAndReset();
  content::WebContentsObserver::Observe(nullptr);
  contents_->SetDelegate(nullptr);
  contents_->SetAudioMuted(false);
  contents_->RemoveUserData(PageGuard::UserDataKey());
  return std::move(contents_);
}

base::ScopedClosureRunner AgentPage::Hold() {
  if (++holds_ == 1) {
    driver_->SetHeld(true);
    hold_timer_.Start(
        FROM_HERE, kTimeToHold,
        base::BindOnce(&AgentPage::OnHeldForLong, base::Unretained(this)));
  }
  return base::ScopedClosureRunner(
      base::BindOnce(&AgentPage::Release, weak_factory_.GetWeakPtr()));
}

void AgentPage::OnHeldForLong() {
  if (owner_->IsAskingInProgram()) {
    hold_timer_.Start(
        FROM_HERE, kTimeToHold,
        base::BindOnce(&AgentPage::OnHeldForLong, base::Unretained(this)));
    return;
  }
  driver_->Interrupt(MakeHeldError());
}

void AgentPage::Release() {
  if (--holds_) {
    return;
  }
  hold_timer_.Stop();
  driver_->SetHeld(false);
  StopWaitingIfFree();
}

std::optional<PageError> AgentPage::GetReasonToWait() const {
  return helper_  ? std::make_optional(MakeInControlError())
         : holds_ ? std::make_optional(MakeHeldError())
                  : std::nullopt;
}

void AgentPage::StopWaitingIfFree() {
  if (GetReasonToWait()) {
    return;
  }
  for (auto& [id, waiter] : std::exchange(waiters_, {})) {
    // Later, because what was waiting for the person goes on now.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                             std::move(waiter));
  }
}

void AgentPage::WaitUntilFree(base::OnceClosure callback) {
  if (!GetReasonToWait()) {
    std::move(callback).Run();
    return;
  }
  const int waiter = ++last_waiter_;
  waiters_.emplace(waiter, std::move(callback));
  base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AgentPage::StopWaiting, weak_factory_.GetWeakPtr(),
                     waiter),
      kTimeToHold);
}

void AgentPage::StopWaiting(int waiter) {
  if (waiters_.contains(waiter) && owner_->IsAskingInProgram()) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
        FROM_HERE,
        base::BindOnce(&AgentPage::StopWaiting, weak_factory_.GetWeakPtr(),
                       waiter),
        kTimeToHold);
    return;
  }
  if (auto node = waiters_.extract(waiter)) {
    std::move(node.mapped()).Run();
  }
}

void AgentPage::StartWatching() {
  blocked_url_ = GURL();
  has_downloaded_ = false;
}

void AgentPage::OnBlocked(const GURL& url, bool is_form) {
  base::DictValue details = base::DictValue().Set("site", GetPlace(url));
  if (is_form) {
    details.Set("reason", "form");
  } else {
    blocked_url_ = url;
  }
  AddEvent("blocked", std::move(details));
}

void AgentPage::OnDownload(const GURL& url,
                           const base::FilePath& name,
                           std::string_view result) {
  has_downloaded_ = true;
  download_hold_.RunAndReset();
  base::DictValue details =
      base::DictValue().Set("site", GetPlace(url)).Set("result", result);
  if (!name.empty()) {
    details.Set("file", name.BaseName().AsUTF8Unsafe());
  }
  AddEvent("download", std::move(details));
}

bool AgentPage::IsApproved() const {
  return !approval_time_.is_null() &&
         base::TimeTicks::Now() - approval_time_ < kTimeToSend;
}

void AgentPage::ExpectFileChooser(const base::FilePath& file) {
  expected_file_ = file;
  has_given_file_ = false;
}

bool AgentPage::StopExpectingFileChooser() {
  expected_file_.clear();
  return std::exchange(has_given_file_, false);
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
  if (helper_) {
    return false;
  }
  // If it's overridden, there's no page. Without an address, the opener writes
  // it, or goes somewhere else later.
  // The person can allow it once it's there.
  if (!target_url.is_empty() && !target_url.IsAboutBlank() &&
      owner_->DecideVisit(*PageGuard::FromWebContents(contents_.get()),
                          target_url) == SiteDecision::kBlocked) {
    OnBlocked(target_url, /*is_form=*/false);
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
  PrepareContents(&*owner_, space_, source_contents, new_contents);
}

content::WebContents* AgentPage::AddNewContents(
    content::WebContents* source,
    std::unique_ptr<content::WebContents> new_contents,
    const GURL& target_url,
    WindowOpenDisposition disposition,
    const blink::mojom::WindowFeatures& window_features,
    bool user_gesture,
    bool* was_blocked) {
  if (!helper_ && !owner_->CanAddPage()) {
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
                         page->owner_->OnPageDone(page.get());
                       }
                     },
                     weak_factory_.GetWeakPtr()));
}

bool AgentPage::TakeFocus(content::WebContents* source, bool reverse) {
  // There's nothing else to go to with Tab, except in the window of the person.
  return !helper_;
}

void AgentPage::CanDownload(const GURL& url,
                            const std::string& request_method,
                            base::OnceCallback<void(bool)> callback) {
  if (helper_) {
    std::move(callback).Run(true);
    return;
  }
  if (!owner_->CanAskToDownload()) {
    OnDownload(url, base::FilePath(), "not_allowed");
    std::move(callback).Run(false);
    return;
  }
  // PageGuard asks once it's known what it is.
  has_downloaded_ = true;
  download_hold_ = Hold();
  download_timer_.Start(FROM_HERE, kTimeToDownload,
                        base::BindOnce(&base::ScopedClosureRunner::RunAndReset,
                                       base::Unretained(&download_hold_)));
  std::move(callback).Run(true);
}

void AgentPage::NavigationStateChanged(content::WebContents* source,
                                       content::InvalidateTypes changed_flags) {
  owner_->OnPageChanged();
}

bool AgentPage::HandleContextMenu(content::RenderFrameHost& render_frame_host,
                                  const content::ContextMenuParams& params) {
  return true;
}

content::JavaScriptDialogManager* AgentPage::GetJavaScriptDialogManager(
    content::WebContents* source) {
  return helper_ ? helper_->GetDialogManager() : this;
}

void AgentPage::RunFileChooser(
    content::RenderFrameHost* render_frame_host,
    scoped_refptr<content::FileSelectListener> listener,
    const blink::mojom::FileChooserParams& params) {
  if (helper_) {
    helper_->RunFileChooser(render_frame_host, std::move(listener), params);
    return;
  }
  using Mode = blink::mojom::FileChooserParams::Mode;
  if (expected_file_.empty() ||
      (params.mode != Mode::kOpen && params.mode != Mode::kOpenMultiple)) {
    AddEvent("file_chooser",
             base::DictValue()
                 .Set("result", "cancelled")
                 .Set("hint", "Use upload_file with the same element."));
    listener->FileSelectionCanceled();
    return;
  }
  has_given_file_ = true;
  const base::FilePath file = std::exchange(expected_file_, base::FilePath());
  std::vector<blink::mojom::FileChooserFileInfoPtr> files;
  files.push_back(blink::mojom::FileChooserFileInfo::NewNativeFile(
      blink::mojom::NativeFileInfo::New(file, file.BaseName().AsUTF16Unsafe(),
                                        std::vector<std::u16string>())));
  AddEvent("file_chooser", base::DictValue()
                               .Set("result", "given")
                               .Set("file", file.BaseName().AsUTF8Unsafe()));
  listener->FileSelected(std::move(files), base::FilePath(), params.mode);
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
  const std::string text(base::TruncateUTF8ToByteSize(
      CleanPageText(base::UTF16ToUTF8(message_text)), kMaxDialogSize));
  dialog_callback_ = std::move(callback);
  if (dialog_type != content::JAVASCRIPT_DIALOG_TYPE_CONFIRM) {
    // There's nothing to decide in an alert, and what a prompt asks for can be
    // anything.
    OnDialogAnswered(text,
                     dialog_type == content::JAVASCRIPT_DIALOG_TYPE_ALERT);
    return;
  }
  owner_->AskAboutDialog(*this, text,
                         base::BindOnce(&AgentPage::OnDialogAnswered,
                                        weak_factory_.GetWeakPtr(), text));
}

void AgentPage::OnDialogAnswered(const std::string& text, bool is_accepted) {
  if (dialog_callback_) {
    AddEvent("dialog",
             base::DictValue()
                 .Set("text", text)
                 .Set("answer", is_accepted ? "accepted" : "cancelled"));
    std::move(dialog_callback_).Run(is_accepted, std::u16string());
  }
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
                              bool reset_state) {
  if (dialog_callback_) {
    owner_->ForgetQuestions(*this);
  }
  if (dialog_callback_) {
    std::move(dialog_callback_).Run(/*success=*/false, std::u16string());
  }
}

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

PageError MakeHeldError() {
  return {"pending_approval",
          "The page is waiting for the person to answer about what it's doing. "
          "It goes on by itself if they allow it, so don't do the same again. "
          "Use page_snapshot to wait for it, or go on with something else."};
}

PageError MakeInControlError() {
  return {"user_in_control",
          "The person has taken control of this page, and you can't use it "
          "until they give it back. Use page_snapshot to wait for it, or go on "
          "with something else."};
}

}  // namespace munkin
