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

class QnxIpcBridge {
public:
    static QnxIpcBridge* GetInstance();

    bool StartFromEnv();
    void Shutdown();

    // Polled from BrowserMainLoop UI thread timer / IO watcher.
    void PollIncoming();

    // Tab and observer callbacks from content::Shell / WebContentsObserver.
    void RegisterTabContents(int64_t tab_id, WebContents* contents);
    void UnregisterTabContents(int64_t tab_id);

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

    bool ShouldBlockRequestUrl(const std::string& url, std::string* matched_host);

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
    std::set<std::string> blocked_domains_;
    std::set<std::string> exception_domains_;
    std::map<int64_t, WebContents*> tabs_;
};

}  // namespace content

#endif  // CONTENT_SHELL_BROWSER_QNX_IPC_BRIDGE_H_
