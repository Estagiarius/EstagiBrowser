// Copyright 2026 EstagiBrowser Contributors.
// Use of this source code is governed by a BSD-style license compatible with Chromium.
//
// Chromium 120 WebContentsObserver + QnxIpcCommandDelegate integration adapter.
// Compiled inside Chromium source tree when ESTAGIBROWSER_CHROMIUM_BUILD is defined.

#include "content/shell/browser/qnx_ipc_bridge.h"

#if defined(ESTAGIBROWSER_CHROMIUM_BUILD)

#include <cmath>
#include <map>
#include <memory>

#include "base/memory/memory_pressure_listener.h"
#include "base/strings/utf_string_conversions.h"
#include "base/timer/timer.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_item.h"
#include "content/public/browser/download_manager.h"
#include "content/public/browser/host_zoom_map.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_entry.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/common/referrer.h"
#include "content/shell/browser/shell.h"
#include "content/shell/browser/shell_browser_context.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "third_party/blink/public/common/user_agent/user_agent_metadata.h"
#include "third_party/blink/public/mojom/frame/find_in_page.mojom.h"
#include "ui/base/page_transition_types.h"
#include "url/gurl.h"

namespace content {

namespace {

const char kMobileQ5UserAgent[] =
    "Mozilla/5.0 (BB10; Q5) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/120.0.0.0 Mobile Safari/537.36";

const char kDesktopUserAgent[] =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
    "Chrome/120.0.0.0 Safari/537.36";

class TabObserver : public WebContentsObserver {
public:
    TabObserver(int64_t tab_id, WebContents* contents)
        : WebContentsObserver(contents), tab_id_(tab_id) {}

    void DidStartNavigation(NavigationHandle* handle) override {
        if (!handle->IsInPrimaryMainFrame()) return;
        QnxIpcBridge::GetInstance()->NotifyLoadProgress(tab_id_, 0.1, true);
    }

    void DidFinishNavigation(NavigationHandle* handle) override {
        if (!handle->IsInPrimaryMainFrame() || !handle->HasCommitted()) return;
        const GURL& url = handle->GetURL();
        auto* bridge = QnxIpcBridge::GetInstance();
        bridge->NotifyUrlChanged(tab_id_, url.spec(), true);
        bridge->NotifyNavState(tab_id_,
                               web_contents()->GetController().CanGoBack(),
                               web_contents()->GetController().CanGoForward());
        std::string sec = url.SchemeIsCryptographic() ? "secure" : "insecure";
        if (handle->GetNetErrorCode() != 0) sec = "cert_error";
        bridge->NotifySecurityState(tab_id_, sec, url.host(), "");
    }

    void TitleWasSet(NavigationEntry* entry) override {
        if (!entry) return;
        QnxIpcBridge::GetInstance()->NotifyTitleChanged(
            tab_id_, base::UTF16ToUTF8(entry->GetTitleForDisplay()));
    }

    void LoadProgressChanged(double progress) override {
        QnxIpcBridge::GetInstance()->NotifyLoadProgress(
            tab_id_, progress, progress < 1.0);
    }

    void OnFocusedElementChangedInFrame(
        RenderFrameHost* /*frame*/,
        const gfx::Rect& /*bounds*/,
        blink::mojom::FocusType focus_type) override {
        bool editable =
            focus_type == blink::mojom::FocusType::kMouse ||
            focus_type == blink::mojom::FocusType::kScript;
        QnxIpcBridge::GetInstance()->NotifyInputFocusChanged(
            tab_id_, editable, editable ? "text" : "none");
    }

    void DidToggleFullscreenModeForTab(bool entered_fullscreen,
                                       bool /*will_cause_resize*/) override {
        QnxIpcBridge::GetInstance()->NotifyFullscreenChanged(tab_id_,
                                                             entered_fullscreen);
    }

    void MediaStartedPlaying(const MediaPlayerInfo& /*video_type*/,
                             const MediaPlayerId& /*id*/) override {
        QnxIpcBridge::GetInstance()->NotifyMediaState(
            tab_id_, true,
            base::UTF16ToUTF8(web_contents()->GetTitle()), true);
    }

    void MediaStoppedPlaying(const MediaPlayerInfo& /*video_type*/,
                             const MediaPlayerId& /*id*/,
                             MediaStoppedReason /*reason*/) override {
        QnxIpcBridge::GetInstance()->NotifyMediaState(tab_id_, false, "", false);
    }

private:
    int64_t tab_id_;
};

class ChromiumCommandAdapter : public QnxIpcCommandDelegate {
public:
    explicit ChromiumCommandAdapter(BrowserContext* default_context)
        : default_context_(default_context),
          view_w_(720),
          view_h_(556),
          active_tab_id_(0) {
        poll_timer_.Start(FROM_HERE, base::Milliseconds(16),
                          base::BindRepeating(&QnxIpcBridge::PollIncoming,
                                              base::Unretained(QnxIpcBridge::GetInstance())));
    }

    void OnHello(const std::string& /*window_group*/,
                 const std::string& /*window_id*/,
                 int width,
                 int height,
                 double /*scale_factor*/,
                 bool /*desktop_ua_default*/,
                 bool /*adblock_enabled*/) override {
        view_w_ = width > 0 ? width : 720;
        view_h_ = height > 0 ? height : 556;
    }

    void OnTabCreate(int64_t tab_id,
                     const std::string& url,
                     bool desktop_ua,
                     bool /*is_private*/,
                     double zoom_factor) override {
        if (shells_.count(tab_id)) {
            OnTabSwitch(tab_id, desktop_ua, zoom_factor);
            if (!url.empty()) OnNavigate(tab_id, url);
            return;
        }
        GURL gurl(url.empty() ? "about:blank" : url);
        Shell* shell = Shell::CreateNewWindow(default_context_, gurl, nullptr,
                                              gfx::Size(view_w_, view_h_));
        if (!shell || !shell->web_contents()) return;
        shells_[tab_id] = shell;
        observers_[tab_id] = std::make_unique<TabObserver>(tab_id, shell->web_contents());
        QnxIpcBridge::GetInstance()->RegisterTabContents(tab_id, shell->web_contents());
        active_tab_id_ = tab_id;
        OnSetUserAgent(tab_id, desktop_ua);
        OnSetZoom(tab_id, zoom_factor);
    }

    void OnTabSwitch(int64_t tab_id, bool desktop_ua, double zoom_factor) override {
        active_tab_id_ = tab_id;
        for (auto& kv : shells_) {
            if (!kv.second || !kv.second->web_contents()) continue;
            if (kv.first == tab_id) kv.second->web_contents()->WasShown();
            else kv.second->web_contents()->WasHidden();
        }
        OnSetUserAgent(tab_id, desktop_ua);
        OnSetZoom(tab_id, zoom_factor);
    }

    void OnTabClose(int64_t tab_id) override {
        observers_.erase(tab_id);
        QnxIpcBridge::GetInstance()->UnregisterTabContents(tab_id);
        auto it = shells_.find(tab_id);
        if (it != shells_.end()) {
            Shell* s = it->second;
            shells_.erase(it);
            if (s) s->Close();
        }
    }

    void OnTabDiscard(int64_t tab_id) override {
        OnTabClose(tab_id);
    }

    void OnNavigate(int64_t tab_id, const std::string& url) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (!wc) return;
        NavigationController::LoadURLParams params{GURL(url)};
        params.transition_type = ui::PAGE_TRANSITION_TYPED;
        wc->GetController().LoadURLWithParams(params);
    }

    void OnBack(int64_t tab_id) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc && wc->GetController().CanGoBack()) wc->GetController().GoBack();
    }

    void OnForward(int64_t tab_id) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc && wc->GetController().CanGoForward()) wc->GetController().GoForward();
    }

    void OnReload(int64_t tab_id, bool bypass_cache) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc) wc->GetController().Reload(bypass_cache ? ReloadType::BYPASSING_CACHE : ReloadType::NORMAL, true);
    }

    void OnStop(int64_t tab_id) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc) wc->Stop();
    }

    void OnSetZoom(int64_t tab_id, double factor) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (!wc) return;
        double level = std::log(factor > 0.2 ? factor : 1.0) / std::log(1.2);
        HostZoomMap::SetZoomLevel(wc, level);
    }

    void OnFindInPage(int64_t tab_id, const std::string& query,
                      bool forward, bool match_case, bool find_next) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (!wc) return;
        auto opts = blink::mojom::FindOptions::New();
        opts->forward = forward;
        opts->match_case = match_case;
        opts->find_next = find_next;
        wc->Find(1, base::UTF8ToUTF16(query), std::move(opts));
    }

    void OnFindStop(int64_t tab_id) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc) wc->StopFinding(STOP_FIND_ACTION_CLEAR_SELECTION);
    }

    void OnSetUserAgent(int64_t tab_id, bool desktop) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (!wc) return;
        blink::UserAgentOverride ua;
        ua.ua_string_override = desktop ? kDesktopUserAgent : kMobileQ5UserAgent;
        wc->SetUserAgentOverride(ua, true);
    }

    void OnResize(int width, int height) override {
        view_w_ = width > 0 ? width : 720;
        view_h_ = height > 0 ? height : 556;
        for (auto& kv : shells_) {
            if (kv.second && kv.second->web_contents() &&
                kv.second->web_contents()->GetRenderWidgetHostView()) {
                kv.second->web_contents()->GetRenderWidgetHostView()->SetSize(
                    gfx::Size(view_w_, view_h_));
            }
        }
    }

    void OnLifecycleState(const std::string& state) override {
        bool hidden = (state != "foreground");
        for (auto& kv : shells_) {
            if (!kv.second || !kv.second->web_contents()) continue;
            if (hidden) kv.second->web_contents()->WasHidden();
            else if (kv.first == active_tab_id_) kv.second->web_contents()->WasShown();
        }
        if (hidden) {
            base::MemoryPressureListener::NotifyMemoryPressure(
                base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_MODERATE);
        }
    }

    void OnTrimMemory(const std::string& level) override {
        base::MemoryPressureListener::NotifyMemoryPressure(
            level == "critical"
                ? base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_CRITICAL
                : base::MemoryPressureListener::MEMORY_PRESSURE_LEVEL_MODERATE);
    }

    void OnClipboardPaste(int64_t tab_id, const std::string& /*text*/) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc) wc->Paste();
    }

    void OnDownloadAction(const std::string& download_id,
                          const std::string& action) override {
        if (!default_context_) return;
        DownloadManager* dm = default_context_->GetDownloadManager();
        if (!dm) return;
        download::DownloadItem* item = dm->GetDownloadByGuid(download_id);
        if (!item) return;
        if (action == "pause") item->Pause();
        else if (action == "resume") item->Resume(true);
        else if (action == "cancel") item->Cancel(true);
    }

    void OnExitFullscreen(int64_t tab_id) override {
        WebContents* wc = QnxIpcBridge::GetInstance()->GetTabContents(tab_id);
        if (wc) wc->ExitFullscreen(false);
    }

private:
    BrowserContext* default_context_;
    int view_w_;
    int view_h_;
    int64_t active_tab_id_;
    base::RepeatingTimer poll_timer_;
    std::map<int64_t, Shell*> shells_;
    std::map<int64_t, std::unique_ptr<TabObserver>> observers_;
};

}  // namespace

void InstallEstagiBrowserCommandAdapter(BrowserContext* default_context) {
    static ChromiumCommandAdapter* adapter = nullptr;
    if (!adapter) {
        adapter = new ChromiumCommandAdapter(default_context);
        QnxIpcBridge::GetInstance()->SetDelegate(adapter);
    }
}

}  // namespace content

#endif  // ESTAGIBROWSER_CHROMIUM_BUILD
