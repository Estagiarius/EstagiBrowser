// Copyright 2026 EstagiBrowser Contributors.
// Use of this source code is governed by a BSD-style license compatible with Chromium.

#include "content/shell/browser/qnx_ipc_bridge.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace content {

namespace {

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u00%02x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

std::string LowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string ExtractHost(const std::string& url) {
    size_t pos = url.find("://");
    size_t start = (pos == std::string::npos) ? 0 : pos + 3;
    size_t end = url.find_first_of("/?#:", start);
    return LowerAscii((end == std::string::npos) ? url.substr(start) : url.substr(start, end - start));
}

size_t SkipWs(const std::string& json, size_t pos) {
    while (pos < json.size() &&
           (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
        ++pos;
    }
    return pos;
}

bool FindJsonKeyValuePos(const std::string& json, const std::string& key, size_t& out_pos) {
    std::string pat = "\"" + key + "\"";
    size_t pos = 0;
    while ((pos = json.find(pat, pos)) != std::string::npos) {
        size_t after = SkipWs(json, pos + pat.size());
        if (after < json.size() && json[after] == ':') {
            out_pos = SkipWs(json, after + 1);
            return true;
        }
        pos += pat.size();
    }
    return false;
}

bool ParseJsonStringAt(const std::string& json, size_t& pos, std::string& out) {
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    out.clear();
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            char n = json[pos++];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else if (n == 't') out.push_back('\t');
            else if (n == 'b') out.push_back('\b');
            else if (n == 'f') out.push_back('\f');
            else out.push_back(n);
        } else if (c == '"') {
            return true;
        } else {
            out.push_back(c);
        }
    }
    return false;
}

std::string ExtractJsonFieldString(const std::string& json, const std::string& key,
                                   const std::string& def = "") {
    size_t pos = 0;
    if (!FindJsonKeyValuePos(json, key, pos)) return def;
    std::string val;
    if (!ParseJsonStringAt(json, pos, val)) return def;
    return val;
}

int64_t ExtractJsonFieldInt(const std::string& json, const std::string& key, int64_t def = 0) {
    size_t pos = 0;
    if (!FindJsonKeyValuePos(json, key, pos)) return def;
    if (pos >= json.size() || (!std::isdigit(static_cast<unsigned char>(json[pos])) && json[pos] != '-')) {
        return def;
    }
    return std::strtoll(json.c_str() + pos, nullptr, 10);
}

double ExtractJsonFieldDouble(const std::string& json, const std::string& key, double def = 0.0) {
    size_t pos = 0;
    if (!FindJsonKeyValuePos(json, key, pos)) return def;
    if (pos >= json.size() || (!std::isdigit(static_cast<unsigned char>(json[pos])) && json[pos] != '-')) {
        return def;
    }
    return std::strtod(json.c_str() + pos, nullptr);
}

bool ExtractJsonFieldBool(const std::string& json, const std::string& key, bool def = false) {
    size_t pos = 0;
    if (!FindJsonKeyValuePos(json, key, pos)) return def;
    if (json.compare(pos, 4, "true") == 0) return true;
    if (json.compare(pos, 5, "false") == 0) return false;
    return def;
}

std::vector<std::string> ExtractJsonStringArray(const std::string& json, const std::string& key) {
    std::vector<std::string> items;
    size_t pos = 0;
    if (!FindJsonKeyValuePos(json, key, pos)) return items;
    if (pos >= json.size() || json[pos] != '[') return items;
    ++pos;
    while (pos < json.size()) {
        pos = SkipWs(json, pos);
        if (pos >= json.size() || json[pos] == ']') break;
        if (json[pos] == ',') {
            ++pos;
            continue;
        }
        std::string item;
        if (!ParseJsonStringAt(json, pos, item)) break;
        items.push_back(LowerAscii(item));
    }
    return items;
}

}  // namespace

QnxIpcBridge* QnxIpcBridge::GetInstance() {
    static QnxIpcBridge instance;
    return &instance;
}

QnxIpcBridge::QnxIpcBridge()
    : sock_fd_(-1),
      seq_out_(1),
      active_tab_id_(0),
      adblock_enabled_(true),
      delegate_(nullptr) {}

QnxIpcBridge::~QnxIpcBridge() {
    Shutdown();
}

bool QnxIpcBridge::StartFromEnv() {
    const char* sock_path = std::getenv("BB10_IPC_SOCKET");
    if (!sock_path || !sock_path[0]) return false;
    return StartOnPath(sock_path);
}

bool QnxIpcBridge::StartOnPath(const std::string& sock_path) {
    if (sock_path.empty()) return false;
    ::signal(SIGPIPE, SIG_IGN);

    Shutdown();
    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return false;

    struct sockaddr_un addr;
    std::memset(&addr, 0, sizeof(addr));
    if (sock_path.size() >= sizeof(addr.sun_path)) {
        ::close(fd);
        return false;
    }
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sock_path.c_str(), sizeof(addr.sun_path) - 1);

    if (::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return false;
    }

    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    sock_fd_ = fd;
    return true;
}

void QnxIpcBridge::Shutdown() {
    if (sock_fd_ >= 0) {
        ::close(sock_fd_);
        sock_fd_ = -1;
    }
    read_buf_.clear();
}

void QnxIpcBridge::PollIncoming() {
    if (sock_fd_ < 0) return;
    char tmp[4096];
    while (true) {
        ssize_t n = ::recv(sock_fd_, tmp, sizeof(tmp), 0);
        if (n > 0) {
            read_buf_.append(tmp, static_cast<size_t>(n));
            size_t pos = 0;
            while (true) {
                size_t nl = read_buf_.find('\n', pos);
                if (nl == std::string::npos) break;
                std::string line = read_buf_.substr(pos, nl - pos);
                if (!line.empty() && line[line.size() - 1] == '\r') {
                    line.erase(line.size() - 1);
                }
                if (!line.empty()) HandleLine(line);
                pos = nl + 1;
            }
            if (pos > 0) read_buf_.erase(0, pos);
        } else if (n == 0) {
            Shutdown();
            break;
        } else {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            Shutdown();
            break;
        }
    }
}

bool QnxIpcBridge::SendRawJson(const std::string& json_line) {
    if (sock_fd_ < 0) return false;
    std::string framed = json_line + "\n";
    size_t sent = 0;
    int retries = 0;
    while (sent < framed.size()) {
        ssize_t n = ::send(sock_fd_, framed.data() + sent, framed.size() - sent, 0);
        if (n > 0) {
            sent += static_cast<size_t>(n);
            retries = 0;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (++retries > 100) return false;
            struct pollfd pfd;
            pfd.fd = sock_fd_;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            ::poll(&pfd, 1, 10);
        } else {
            return false;
        }
    }
    return true;
}

void QnxIpcBridge::HandleLine(const std::string& line) {
    std::string type = ExtractJsonFieldString(line, "type");
    int64_t seq = ExtractJsonFieldInt(line, "seq", 0);
    int64_t tab_id = ExtractJsonFieldInt(line, "tab_id", 0);
    if (!type.empty()) {
        DispatchCommand(type, seq, tab_id, line);
    }
}

void QnxIpcBridge::DispatchCommand(const std::string& type,
                                   int64_t /*seq*/,
                                   int64_t tab_id,
                                   const std::string& payload_raw) {
    if (type == "hello") {
        std::string wg = ExtractJsonFieldString(payload_raw, "window_group");
        std::string wid = ExtractJsonFieldString(payload_raw, "window_id", "estagibrowser_viewport");
        int w = static_cast<int>(ExtractJsonFieldInt(payload_raw, "width", 720));
        int h = static_cast<int>(ExtractJsonFieldInt(payload_raw, "height", 556));
        double sf = ExtractJsonFieldDouble(payload_raw, "scale_factor", 1.0);
        bool ua = ExtractJsonFieldBool(payload_raw, "desktop_ua_default", false);
        adblock_enabled_ = ExtractJsonFieldBool(payload_raw, "adblock_enabled", true);
        if (delegate_) delegate_->OnHello(wg, wid, w, h, sf, ua, adblock_enabled_);
        return;
    }
    if (type == "ping") {
        int64_t ts = ExtractJsonFieldInt(payload_raw, "ts_ms", 0);
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "{\"type\":\"pong\",\"seq\":%lld,\"tab_id\":0,"
                      "\"payload\":{\"ts_ms\":%lld,\"rss_kb\":0,\"live_tabs\":%zu}}",
                      static_cast<long long>(seq_out_++),
                      static_cast<long long>(ts),
                      tabs_.size());
        SendRawJson(buf);
        return;
    }
    if (type == "tab_create") {
        active_tab_id_ = tab_id;
        std::string url = ExtractJsonFieldString(payload_raw, "url");
        bool ua = ExtractJsonFieldBool(payload_raw, "desktop_ua", false);
        bool priv = ExtractJsonFieldBool(payload_raw, "private", false);
        double zoom = ExtractJsonFieldDouble(payload_raw, "zoom", 1.0);
        if (delegate_) delegate_->OnTabCreate(tab_id, url, ua, priv, zoom);
        return;
    }
    if (type == "tab_switch" && tab_id > 0) {
        active_tab_id_ = tab_id;
        bool ua = ExtractJsonFieldBool(payload_raw, "desktop_ua", false);
        double zoom = ExtractJsonFieldDouble(payload_raw, "zoom", 1.0);
        if (delegate_) delegate_->OnTabSwitch(tab_id, ua, zoom);
        return;
    }
    if (type == "tab_close" && tab_id > 0) {
        tabs_.erase(tab_id);
        if (delegate_) delegate_->OnTabClose(tab_id);
        return;
    }
    if (type == "tab_discard" && tab_id > 0) {
        tabs_.erase(tab_id);
        if (delegate_) delegate_->OnTabDiscard(tab_id);
        char buf[192];
        std::snprintf(buf, sizeof(buf),
                      "{\"type\":\"tab_discarded\",\"seq\":%lld,\"tab_id\":%lld,"
                      "\"payload\":{\"reason\":\"memory_governor\"}}",
                      static_cast<long long>(seq_out_++),
                      static_cast<long long>(tab_id));
        SendRawJson(buf);
        return;
    }
    if (type == "navigate") {
        std::string url = ExtractJsonFieldString(payload_raw, "url");
        if (delegate_) delegate_->OnNavigate(tab_id, url);
        return;
    }
    if (type == "back") {
        if (delegate_) delegate_->OnBack(tab_id);
        return;
    }
    if (type == "forward") {
        if (delegate_) delegate_->OnForward(tab_id);
        return;
    }
    if (type == "reload") {
        bool bypass = ExtractJsonFieldBool(payload_raw, "bypass_cache", false);
        if (delegate_) delegate_->OnReload(tab_id, bypass);
        return;
    }
    if (type == "stop") {
        if (delegate_) delegate_->OnStop(tab_id);
        return;
    }
    if (type == "set_zoom") {
        double factor = ExtractJsonFieldDouble(payload_raw, "factor", 1.0);
        if (delegate_) delegate_->OnSetZoom(tab_id, factor);
        return;
    }
    if (type == "find_in_page") {
        std::string query = ExtractJsonFieldString(payload_raw, "query");
        bool fwd = ExtractJsonFieldBool(payload_raw, "forward", true);
        bool matchCase = ExtractJsonFieldBool(payload_raw, "match_case", false);
        bool findNext = ExtractJsonFieldBool(payload_raw, "find_next", true);
        if (delegate_) delegate_->OnFindInPage(tab_id, query, fwd, matchCase, findNext);
        return;
    }
    if (type == "find_stop") {
        if (delegate_) delegate_->OnFindStop(tab_id);
        return;
    }
    if (type == "set_user_agent") {
        bool desktop = ExtractJsonFieldBool(payload_raw, "desktop", false);
        if (delegate_) delegate_->OnSetUserAgent(tab_id, desktop);
        return;
    }
    if (type == "resize") {
        int w = static_cast<int>(ExtractJsonFieldInt(payload_raw, "width", 720));
        int h = static_cast<int>(ExtractJsonFieldInt(payload_raw, "height", 556));
        if (delegate_) delegate_->OnResize(w, h);
        return;
    }
    if (type == "key_event") {
        std::string action = ExtractJsonFieldString(payload_raw, "action", "press");
        int key = static_cast<int>(ExtractJsonFieldInt(payload_raw, "key", 0));
        std::string text = ExtractJsonFieldString(payload_raw, "text");
        int mods = static_cast<int>(ExtractJsonFieldInt(payload_raw, "modifiers", 0));
        std::string cmd = ExtractJsonFieldString(payload_raw, "command");
        if (delegate_) delegate_->OnKeyEvent(tab_id, action, key, text, mods, cmd);
        return;
    }
    if (type == "text_input") {
        std::string text = ExtractJsonFieldString(payload_raw, "text");
        if (delegate_) delegate_->OnTextInput(tab_id, text);
        return;
    }
    if (type == "focus_state") {
        bool focused = ExtractJsonFieldBool(payload_raw, "focused", false);
        if (delegate_) delegate_->OnFocusState(tab_id, focused);
        return;
    }
    if (type == "set_private_mode") {
        bool enabled = ExtractJsonFieldBool(payload_raw, "enabled", false);
        if (delegate_) delegate_->OnSetPrivateMode(tab_id, enabled);
        return;
    }
    if (type == "set_adblock_rules") {
        adblock_enabled_ = ExtractJsonFieldBool(payload_raw, "enabled", true);
        blocked_domains_.clear();
        exception_domains_.clear();
        std::vector<std::string> doms = ExtractJsonStringArray(payload_raw, "domains");
        for (const std::string& d : doms) {
            if (!d.empty()) blocked_domains_.insert(d);
        }
        std::vector<std::string> excs = ExtractJsonStringArray(payload_raw, "exceptions");
        for (const std::string& e : excs) {
            if (!e.empty()) exception_domains_.insert(e);
        }
        return;
    }
    if (type == "clear_browsing_data") {
        bool cache = ExtractJsonFieldBool(payload_raw, "cache", false);
        bool cookies = ExtractJsonFieldBool(payload_raw, "cookies", false);
        bool storage = ExtractJsonFieldBool(payload_raw, "storage", false);
        if (delegate_) delegate_->OnClearBrowsingData(cache, cookies, storage);
        return;
    }
    if (type == "download_action") {
        std::string did = ExtractJsonFieldString(payload_raw, "download_id");
        std::string act = ExtractJsonFieldString(payload_raw, "action");
        if (delegate_) delegate_->OnDownloadAction(did, act);
        return;
    }
    if (type == "lifecycle_state") {
        std::string st = ExtractJsonFieldString(payload_raw, "state", "foreground");
        if (delegate_) delegate_->OnLifecycleState(st);
        return;
    }
    if (type == "trim_memory") {
        std::string lvl = ExtractJsonFieldString(payload_raw, "level", "moderate");
        if (delegate_) delegate_->OnTrimMemory(lvl);
        return;
    }
    if (type == "clipboard_paste") {
        std::string text = ExtractJsonFieldString(payload_raw, "text");
        if (delegate_) delegate_->OnClipboardPaste(tab_id, text);
        return;
    }
    if (type == "media_volume") {
        int delta = static_cast<int>(ExtractJsonFieldInt(payload_raw, "delta", 0));
        if (delegate_) delegate_->OnMediaVolume(tab_id, delta);
        return;
    }
    if (type == "exit_fullscreen") {
        if (delegate_) delegate_->OnExitFullscreen(tab_id);
        return;
    }
}

void QnxIpcBridge::RegisterTabContents(int64_t tab_id, WebContents* contents) {
    tabs_[tab_id] = contents;
    active_tab_id_ = tab_id;
}

void QnxIpcBridge::UnregisterTabContents(int64_t tab_id) {
    tabs_.erase(tab_id);
}

WebContents* QnxIpcBridge::GetTabContents(int64_t tab_id) const {
    auto it = tabs_.find(tab_id);
    return it == tabs_.end() ? nullptr : it->second;
}

void QnxIpcBridge::NotifyReady(const std::string& gpu_backend, bool window_attached) {
    char buf[320];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"ready\",\"seq\":%lld,\"tab_id\":0,"
                  "\"payload\":{\"engine_mode\":\"chromium\",\"engine_version\":\"120.0.6099\","
                  "\"gpu_backend\":%s,\"window_attached\":%s,\"pid\":%lld}}",
                  static_cast<long long>(seq_out_++),
                  EscapeJson(gpu_backend).c_str(),
                  window_attached ? "true" : "false",
                  static_cast<long long>(::getpid()));
    SendRawJson(buf);
}

void QnxIpcBridge::NotifyUrlChanged(int64_t tab_id, const std::string& url, bool is_main_frame) {
    std::string msg = "{\"type\":\"url_changed\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"url\":" + EscapeJson(url) +
                      ",\"is_main_frame\":" + (is_main_frame ? "true" : "false") + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyTitleChanged(int64_t tab_id, const std::string& title) {
    std::string msg = "{\"type\":\"title_changed\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"title\":" + EscapeJson(title) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyLoadProgress(int64_t tab_id, double progress, bool is_loading) {
    int pct = static_cast<int>(progress * 100.0);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"load_progress\",\"seq\":%lld,\"tab_id\":%lld,"
                  "\"payload\":{\"progress\":%d,\"is_loading\":%s}}",
                  static_cast<long long>(seq_out_++),
                  static_cast<long long>(tab_id),
                  pct,
                  is_loading ? "true" : "false");
    SendRawJson(buf);
}

void QnxIpcBridge::NotifySecurityState(int64_t tab_id, const std::string& state,
                                       const std::string& host, const std::string& detail) {
    std::string msg = "{\"type\":\"security_state\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"state\":" + EscapeJson(state) +
                      ",\"host\":" + EscapeJson(host) +
                      ",\"detail\":" + EscapeJson(detail) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyNavState(int64_t tab_id, bool can_go_back, bool can_go_forward) {
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"nav_state\",\"seq\":%lld,\"tab_id\":%lld,"
                  "\"payload\":{\"can_go_back\":%s,\"can_go_forward\":%s}}",
                  static_cast<long long>(seq_out_++),
                  static_cast<long long>(tab_id),
                  can_go_back ? "true" : "false",
                  can_go_forward ? "true" : "false");
    SendRawJson(buf);
}

void QnxIpcBridge::NotifyScrollChanged(int64_t tab_id, int scroll_y, int delta_y, bool at_top) {
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"scroll_changed\",\"seq\":%lld,\"tab_id\":%lld,"
                  "\"payload\":{\"scroll_y\":%d,\"delta_y\":%d,\"at_top\":%s}}",
                  static_cast<long long>(seq_out_++),
                  static_cast<long long>(tab_id),
                  scroll_y, delta_y, at_top ? "true" : "false");
    SendRawJson(buf);
}

void QnxIpcBridge::NotifyInputFocusChanged(int64_t tab_id, bool focused, const std::string& input_type) {
    std::string msg = "{\"type\":\"input_focus_changed\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"focused\":" + (focused ? "true" : "false") +
                      ",\"input_type\":" + EscapeJson(input_type) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyFindResult(int64_t tab_id, int active_match, int total_matches) {
    char buf[224];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"find_result\",\"seq\":%lld,\"tab_id\":%lld,"
                  "\"payload\":{\"active_match\":%d,\"total_matches\":%d}}",
                  static_cast<long long>(seq_out_++),
                  static_cast<long long>(tab_id),
                  active_match, total_matches);
    SendRawJson(buf);
}

void QnxIpcBridge::NotifyDownloadRequested(int64_t tab_id, const std::string& download_id,
                                           const std::string& url, const std::string& filename,
                                           const std::string& mime_type, int64_t total_bytes,
                                           const std::string& target_path) {
    std::string msg = "{\"type\":\"download_requested\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"download_id\":" + EscapeJson(download_id) +
                      ",\"url\":" + EscapeJson(url) +
                      ",\"filename\":" + EscapeJson(filename) +
                      ",\"mime_type\":" + EscapeJson(mime_type) +
                      ",\"total_bytes\":" + std::to_string(total_bytes) +
                      ",\"target_path\":" + EscapeJson(target_path) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyDownloadProgress(const std::string& download_id, int64_t received_bytes,
                                          int64_t total_bytes, const std::string& state) {
    std::string msg = "{\"type\":\"download_progress\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":0,\"payload\":{\"download_id\":" + EscapeJson(download_id) +
                      ",\"received_bytes\":" + std::to_string(received_bytes) +
                      ",\"total_bytes\":" + std::to_string(total_bytes) +
                      ",\"state\":" + EscapeJson(state) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyDownloadFinished(const std::string& download_id, bool success,
                                          const std::string& target_path, const std::string& mime_type,
                                          const std::string& error) {
    std::string msg = "{\"type\":\"download_finished\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":0,\"payload\":{\"download_id\":" + EscapeJson(download_id) +
                      ",\"success\":" + (success ? "true" : "false") +
                      ",\"target_path\":" + EscapeJson(target_path) +
                      ",\"mime_type\":" + EscapeJson(mime_type) +
                      ",\"error\":" + EscapeJson(error) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyClipboardCopy(int64_t tab_id, const std::string& text) {
    std::string msg = "{\"type\":\"clipboard_copy\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"text\":" + EscapeJson(text) + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyFullscreenChanged(int64_t tab_id, bool fullscreen) {
    char buf[192];
    std::snprintf(buf, sizeof(buf),
                  "{\"type\":\"fullscreen_changed\",\"seq\":%lld,\"tab_id\":%lld,"
                  "\"payload\":{\"fullscreen\":%s}}",
                  static_cast<long long>(seq_out_++),
                  static_cast<long long>(tab_id),
                  fullscreen ? "true" : "false");
    SendRawJson(buf);
}

void QnxIpcBridge::NotifyMediaState(int64_t tab_id, bool playing,
                                    const std::string& title, bool has_audio) {
    std::string msg = "{\"type\":\"media_state\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"playing\":" + (playing ? "true" : "false") +
                      ",\"title\":" + EscapeJson(title) +
                      ",\"has_audio\":" + (has_audio ? "true" : "false") + "}}";
    SendRawJson(msg);
}

void QnxIpcBridge::NotifyAdblockHit(int64_t tab_id, const std::string& host, const std::string& url) {
    std::string msg = "{\"type\":\"adblock_hit\",\"seq\":" + std::to_string(seq_out_++) +
                      ",\"tab_id\":" + std::to_string(tab_id) +
                      ",\"payload\":{\"host\":" + EscapeJson(host) +
                      ",\"url\":" + EscapeJson(url) + "}}";
    SendRawJson(msg);
}

bool QnxIpcBridge::ShouldBlockRequestUrl(const std::string& url, std::string* matched_host) {
    if (!adblock_enabled_ || blocked_domains_.empty()) return false;
    std::string host = ExtractHost(url);
    std::string cur = host;
    while (!cur.empty()) {
        if (exception_domains_.count(cur)) return false;
        if (blocked_domains_.count(cur)) {
            if (matched_host) *matched_host = cur;
            return true;
        }
        size_t dot = cur.find('.');
        if (dot == std::string::npos) break;
        cur = cur.substr(dot + 1);
    }
    return false;
}

}  // namespace content
