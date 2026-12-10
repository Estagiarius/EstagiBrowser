// Copyright 2026 EstagiBrowser Contributors.
// Use of this source code is governed by a BSD-style license compatible with Chromium.
//
// Chromium 120 content_shell <-> BlackBerry Cascades NDJSON UDS IPC bridge (RTA05/RTA06).

#ifndef CONTENT_SHELL_BROWSER_QNX_IPC_BRIDGE_H_
#define CONTENT_SHELL_BROWSER_QNX_IPC_BRIDGE_H_

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace content {

class WebContents;

class QnxIpcCommandDelegate {
public:
    virtual ~QnxIpcCommandDelegate() {}

    virtual void OnHello(const std::string& window_group,
                         const std::string& window_id,
                         int width,
                         int height,
                         double scale_factor,
                         bool desktop_ua_default,
                         bool adblock_enabled) {
        (void)window_group; (void)window_id; (void)width; (void)height;
        (void)scale_factor; (void)desktop_ua_default; (void)adblock_enabled;
    }
    virtual void OnTabCreate(int64_t tab_id, const std::string& url,
                             bool desktop_ua, bool is_private, double zoom_factor) {
        (void)tab_id; (void)url; (void)desktop_ua; (void)is_private; (void)zoom_factor;
    }
    virtual void OnTabSwitch(int64_t tab_id, bool desktop_ua, double zoom_factor) {
        (void)tab_id; (void)desktop_ua; (void)zoom_factor;
    }
    virtual void OnTabClose(int64_t tab_id) { (void)tab_id; }
    virtual void OnTabDiscard(int64_t tab_id) { (void)tab_id; }
    virtual void OnNavigate(int64_t tab_id, const std::string& url) {
        (void)tab_id; (void)url;
    }
    virtual void OnBack(int64_t tab_id) { (void)tab_id; }
    virtual void OnForward(int64_t tab_id) { (void)tab_id; }
    virtual void OnReload(int64_t tab_id, bool bypass_cache) {
        (void)tab_id; (void)bypass_cache;
    }
    virtual void OnStop(int64_t tab_id) { (void)tab_id; }
    virtual void OnSetZoom(int64_t tab_id, double factor) {
        (void)tab_id; (void)factor;
    }
    virtual void OnFindInPage(int64_t tab_id, const std::string& query,
                              bool forward, bool match_case, bool find_next) {
        (void)tab_id; (void)query; (void)forward; (void)match_case; (void)find_next;
    }
    virtual void OnFindStop(int64_t tab_id) { (void)tab_id; }
    virtual void OnSetUserAgent(int64_t tab_id, bool desktop) {
        (void)tab_id; (void)desktop;
    }
    virtual void OnResize(int width, int height) { (void)width; (void)height; }
    virtual void OnKeyEvent(int64_t tab_id, const std::string& action, int key,
                            const std::string& text, int modifiers, const std::string& command) {
        (void)tab_id; (void)action; (void)key; (void)text; (void)modifiers; (void)command;
    }
    virtual void OnTextInput(int64_t tab_id, const std::string& text) {
        (void)tab_id; (void)text;
    }
    virtual void OnFocusState(int64_t tab_id, bool focused) {
        (void)tab_id; (void)focused;
    }
    virtual void OnSetPrivateMode(int64_t tab_id, bool enabled) {
        (void)tab_id; (void)enabled;
    }
    virtual void OnClearBrowsingData(bool cache, bool cookies, bool storage) {
        (void)cache; (void)cookies; (void)storage;
    }
    virtual void OnDownloadAction(const std::string& download_id, const std::string& action) {
        (void)download_id; (void)action;
    }
    virtual void OnLifecycleState(const std::string& state) { (void)state; }
    virtual void OnTrimMemory(const std::string& level) { (void)level; }
    virtual void OnClipboardPaste(int64_t tab_id, const std::string& text) {
        (void)tab_id; (void)text;
    }
    virtual void OnMediaVolume(int64_t tab_id, int delta) {
        (void)tab_id; (void)delta;
    }
    virtual void OnExitFullscreen(int64_t tab_id) { (void)tab_id; }
};

class QnxIpcBridge {
public:
    static QnxIpcBridge* GetInstance();

    bool StartFromEnv();
    bool StartOnPath(const std::string& sock_path);
    void Shutdown();
    bool IsConnected() const { return sock_fd_ >= 0; }

    void SetDelegate(QnxIpcCommandDelegate* delegate) { delegate_ = delegate; }

    // Polled from BrowserMainLoop UI thread timer / IO watcher.
    void PollIncoming();

    // Tab and observer callbacks from content::Shell / WebContentsObserver.
    void RegisterTabContents(int64_t tab_id, WebContents* contents);
    void UnregisterTabContents(int64_t tab_id);
    WebContents* GetTabContents(int64_t tab_id) const;
    size_t GetLiveTabCount() const { return tabs_.size(); }

    void NotifyReady(const std::string& gpu_backend, bool window_attached);
    void NotifyUrlChanged(int64_t tab_id, const std::string& url, bool is_main_frame);
    void NotifyTitleChanged(int64_t tab_id, const std::string& title);
    void NotifyLoadProgress(int64_t tab_id, double progress, bool is_loading);
    void NotifySecurityState(int64_t tab_id, const std::string& state,
                             const std::string& host, const std::string& detail);
    void NotifyNavState(int64_t tab_id, bool can_go_back, bool can_go_forward);
    void NotifyScrollChanged(int64_t tab_id, int scroll_y, int delta_y, bool at_top);
    void NotifyInputFocusChanged(int64_t tab_id, bool focused, const std::string& input_type);
    void NotifyFindResult(int64_t tab_id, int active_match, int total_matches);
    void NotifyDownloadRequested(int64_t tab_id, const std::string& download_id,
                                 const std::string& url, const std::string& filename,
                                 const std::string& mime_type, int64_t total_bytes,
                                 const std::string& target_path);
    void NotifyDownloadProgress(const std::string& download_id, int64_t received_bytes,
                                int64_t total_bytes, const std::string& state);
    void NotifyDownloadFinished(const std::string& download_id, bool success,
                                const std::string& target_path, const std::string& mime_type,
                                const std::string& error);
    void NotifyClipboardCopy(int64_t tab_id, const std::string& text);
    void NotifyFullscreenChanged(int64_t tab_id, bool fullscreen);
    void NotifyMediaState(int64_t tab_id, bool playing, const std::string& title, bool has_audio);
    void NotifyAdblockHit(int64_t tab_id, const std::string& host, const std::string& url);

    bool ShouldBlockRequestUrl(const std::string& url, std::string* matched_host);
    bool IsAdblockEnabled() const { return adblock_enabled_; }
    size_t BlockedDomainsCount() const { return blocked_domains_.size(); }
    size_t ExceptionDomainsCount() const { return exception_domains_.size(); }

private:
    QnxIpcBridge();
    ~QnxIpcBridge();

    void HandleLine(const std::string& line);
    bool SendRawJson(const std::string& json_line);
    void DispatchCommand(const std::string& type, int64_t seq, int64_t tab_id,
                         const std::string& payload_raw);

    int sock_fd_;
    std::string read_buf_;
    int64_t seq_out_;
    int64_t active_tab_id_;
    bool adblock_enabled_;
    QnxIpcCommandDelegate* delegate_;
    std::set<std::string> blocked_domains_;
    std::set<std::string> exception_domains_;
    std::map<int64_t, WebContents*> tabs_;
};

}  // namespace content

#endif  // CONTENT_SHELL_BROWSER_QNX_IPC_BRIDGE_H_
