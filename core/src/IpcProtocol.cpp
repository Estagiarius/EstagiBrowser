/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/IpcProtocol.hpp"

namespace estagibrowser {
namespace core {

std::string IpcProtocol::serializeLine(const IpcMessage& msg) {
    JsonValue root = JsonValue::makeObject();
    root.set("type", JsonValue(msg.type));
    root.set("seq", JsonValue(msg.seq));
    root.set("tab_id", JsonValue(msg.tabId));
    if (msg.payload.isObject()) {
        root.set("payload", msg.payload);
    } else {
        root.set("payload", JsonValue::makeObject());
    }
    return root.dump() + "\n";
}

bool IpcProtocol::parseLine(const std::string& line, IpcMessage& out, std::string* err) {
    if (line.empty()) {
        if (err) *err = "empty NDJSON line";
        return false;
    }
    if (line.size() > kMaxLineBytes) {
        if (err) *err = "NDJSON line exceeds 1 MiB limit";
        return false;
    }
    std::string trimmed = line;
    while (!trimmed.empty() && (trimmed[trimmed.size() - 1] == '\n' || trimmed[trimmed.size() - 1] == '\r')) {
        trimmed.erase(trimmed.size() - 1);
    }
    if (trimmed.empty()) {
        if (err) *err = "blank NDJSON line";
        return false;
    }

    JsonValue root;
    if (!JsonValue::parse(trimmed, root, err)) {
        return false;
    }
    if (!root.isObject() || !root.get("type").isString()) {
        if (err) *err = "missing string 'type' field";
        return false;
    }
    out.type = root.get("type").asString();
    if (out.type.empty()) {
        if (err) *err = "empty 'type' field";
        return false;
    }
    out.seq = root.get("seq").asInt(0);
    out.tabId = root.get("tab_id").asInt(0);
    if (root.get("payload").isObject()) {
        out.payload = root.get("payload");
    } else {
        out.payload = JsonValue::makeObject();
    }
    return true;
}

IpcMessage IpcProtocol::makeHello(int64_t seq, const std::string& windowGroup,
                                  const std::string& windowId, int width, int height,
                                  double scaleFactor, bool desktopUaDefault,
                                  bool adblockEnabled) {
    IpcMessage m("hello", seq, 0);
    m.payload.set("window_group", JsonValue(windowGroup));
    m.payload.set("window_id", JsonValue(windowId));
    m.payload.set("width", JsonValue(width));
    m.payload.set("height", JsonValue(height));
    m.payload.set("scale_factor", JsonValue(scaleFactor));
    m.payload.set("desktop_ua_default", JsonValue(desktopUaDefault));
    m.payload.set("adblock_enabled", JsonValue(adblockEnabled));
    return m;
}

IpcMessage IpcProtocol::makePing(int64_t seq, int64_t tsMs) {
    IpcMessage m("ping", seq, 0);
    m.payload.set("ts_ms", JsonValue(tsMs));
    return m;
}

IpcMessage IpcProtocol::makeTabCreate(int64_t seq, int64_t tabId, const std::string& url,
                                      bool desktopUa, bool isPrivate, double zoomFactor) {
    IpcMessage m("tab_create", seq, tabId);
    m.payload.set("url", JsonValue(url));
    m.payload.set("desktop_ua", JsonValue(desktopUa));
    m.payload.set("private", JsonValue(isPrivate));
    m.payload.set("zoom", JsonValue(zoomFactor));
    return m;
}

IpcMessage IpcProtocol::makeTabSwitch(int64_t seq, int64_t tabId, bool desktopUa, double zoomFactor) {
    IpcMessage m("tab_switch", seq, tabId);
    m.payload.set("desktop_ua", JsonValue(desktopUa));
    m.payload.set("zoom", JsonValue(zoomFactor));
    return m;
}

IpcMessage IpcProtocol::makeTabClose(int64_t seq, int64_t tabId) {
    return IpcMessage("tab_close", seq, tabId);
}

IpcMessage IpcProtocol::makeTabDiscard(int64_t seq, int64_t tabId) {
    return IpcMessage("tab_discard", seq, tabId);
}

IpcMessage IpcProtocol::makeNavigate(int64_t seq, int64_t tabId, const std::string& url) {
    IpcMessage m("navigate", seq, tabId);
    m.payload.set("url", JsonValue(url));
    return m;
}

IpcMessage IpcProtocol::makeSimpleTabCmd(const std::string& type, int64_t seq, int64_t tabId) {
    return IpcMessage(type, seq, tabId);
}

IpcMessage IpcProtocol::makeReload(int64_t seq, int64_t tabId, bool bypassCache) {
    IpcMessage m("reload", seq, tabId);
    m.payload.set("bypass_cache", JsonValue(bypassCache));
    return m;
}

IpcMessage IpcProtocol::makeSetZoom(int64_t seq, int64_t tabId, double factor) {
    IpcMessage m("set_zoom", seq, tabId);
    m.payload.set("factor", JsonValue(factor));
    return m;
}

IpcMessage IpcProtocol::makeFindInPage(int64_t seq, int64_t tabId, const std::string& query,
                                       bool forward, bool matchCase, bool findNext) {
    IpcMessage m("find_in_page", seq, tabId);
    m.payload.set("query", JsonValue(query));
    m.payload.set("forward", JsonValue(forward));
    m.payload.set("match_case", JsonValue(matchCase));
    m.payload.set("find_next", JsonValue(findNext));
    return m;
}

IpcMessage IpcProtocol::makeSetUserAgent(int64_t seq, int64_t tabId, bool desktop) {
    IpcMessage m("set_user_agent", seq, tabId);
    m.payload.set("desktop", JsonValue(desktop));
    return m;
}

IpcMessage IpcProtocol::makeResize(int64_t seq, int width, int height) {
    IpcMessage m("resize", seq, 0);
    m.payload.set("width", JsonValue(width));
    m.payload.set("height", JsonValue(height));
    return m;
}

IpcMessage IpcProtocol::makeKeyEvent(int64_t seq, int64_t tabId, const std::string& action,
                                     int key, const std::string& text, int modifiers,
                                     const std::string& command) {
    IpcMessage m("key_event", seq, tabId);
    m.payload.set("action", JsonValue(action));
    m.payload.set("key", JsonValue(key));
    m.payload.set("text", JsonValue(text));
    m.payload.set("modifiers", JsonValue(modifiers));
    m.payload.set("command", JsonValue(command));
    return m;
}

IpcMessage IpcProtocol::makeTextInput(int64_t seq, int64_t tabId, const std::string& text) {
    IpcMessage m("text_input", seq, tabId);
    m.payload.set("text", JsonValue(text));
    return m;
}

IpcMessage IpcProtocol::makeFocusState(int64_t seq, int64_t tabId, bool focused) {
    IpcMessage m("focus_state", seq, tabId);
    m.payload.set("focused", JsonValue(focused));
    return m;
}

IpcMessage IpcProtocol::makeSetPrivateMode(int64_t seq, int64_t tabId, bool enabled) {
    IpcMessage m("set_private_mode", seq, tabId);
    m.payload.set("enabled", JsonValue(enabled));
    return m;
}

IpcMessage IpcProtocol::makeSetAdblockRules(int64_t seq, bool enabled,
                                            const std::vector<std::string>& domains,
                                            const std::vector<std::string>& exceptions) {
    IpcMessage m("set_adblock_rules", seq, 0);
    m.payload.set("enabled", JsonValue(enabled));
    JsonValue domArr = JsonValue::makeArray();
    for (size_t i = 0; i < domains.size(); ++i) {
        domArr.pushBack(JsonValue(domains[i]));
    }
    JsonValue excArr = JsonValue::makeArray();
    for (size_t i = 0; i < exceptions.size(); ++i) {
        excArr.pushBack(JsonValue(exceptions[i]));
    }
    m.payload.set("domains", domArr);
    m.payload.set("exceptions", excArr);
    return m;
}

IpcMessage IpcProtocol::makeClearBrowsingData(int64_t seq, bool cache, bool cookies, bool storage) {
    IpcMessage m("clear_browsing_data", seq, 0);
    m.payload.set("cache", JsonValue(cache));
    m.payload.set("cookies", JsonValue(cookies));
    m.payload.set("storage", JsonValue(storage));
    return m;
}

IpcMessage IpcProtocol::makeDownloadAction(int64_t seq, const std::string& downloadId,
                                           const std::string& action) {
    IpcMessage m("download_action", seq, 0);
    m.payload.set("download_id", JsonValue(downloadId));
    m.payload.set("action", JsonValue(action));
    return m;
}

IpcMessage IpcProtocol::makeLifecycleState(int64_t seq, const std::string& state) {
    IpcMessage m("lifecycle_state", seq, 0);
    m.payload.set("state", JsonValue(state));
    return m;
}

IpcMessage IpcProtocol::makeTrimMemory(int64_t seq, const std::string& level) {
    IpcMessage m("trim_memory", seq, 0);
    m.payload.set("level", JsonValue(level));
    return m;
}

IpcMessage IpcProtocol::makeClipboardPaste(int64_t seq, int64_t tabId, const std::string& text) {
    IpcMessage m("clipboard_paste", seq, tabId);
    m.payload.set("text", JsonValue(text));
    return m;
}

IpcMessage IpcProtocol::makeMediaVolume(int64_t seq, int64_t tabId, int delta) {
    IpcMessage m("media_volume", seq, tabId);
    m.payload.set("delta", JsonValue(delta));
    return m;
}

IpcMessage IpcProtocol::makeReady(int64_t seq, const std::string& engineMode,
                                  const std::string& engineVersion, const std::string& gpuBackend,
                                  bool windowAttached, int64_t pid) {
    IpcMessage m("ready", seq, 0);
    m.payload.set("engine_mode", JsonValue(engineMode));
    m.payload.set("engine_version", JsonValue(engineVersion));
    m.payload.set("gpu_backend", JsonValue(gpuBackend));
    m.payload.set("window_attached", JsonValue(windowAttached));
    m.payload.set("pid", JsonValue(pid));
    return m;
}

IpcMessage IpcProtocol::makePong(int64_t seq, int64_t tsMs, int64_t rssKb, int liveTabs) {
    IpcMessage m("pong", seq, 0);
    m.payload.set("ts_ms", JsonValue(tsMs));
    m.payload.set("rss_kb", JsonValue(rssKb));
    m.payload.set("live_tabs", JsonValue(liveTabs));
    return m;
}

IpcMessage IpcProtocol::makeUrlChanged(int64_t seq, int64_t tabId, const std::string& url, bool isMainFrame) {
    IpcMessage m("url_changed", seq, tabId);
    m.payload.set("url", JsonValue(url));
    m.payload.set("is_main_frame", JsonValue(isMainFrame));
    return m;
}

IpcMessage IpcProtocol::makeTitleChanged(int64_t seq, int64_t tabId, const std::string& title) {
    IpcMessage m("title_changed", seq, tabId);
    m.payload.set("title", JsonValue(title));
    return m;
}

IpcMessage IpcProtocol::makeLoadProgress(int64_t seq, int64_t tabId, int progress, bool isLoading) {
    IpcMessage m("load_progress", seq, tabId);
    m.payload.set("progress", JsonValue(progress));
    m.payload.set("is_loading", JsonValue(isLoading));
    return m;
}

IpcMessage IpcProtocol::makeSecurityState(int64_t seq, int64_t tabId, const std::string& state,
                                          const std::string& host, const std::string& detail) {
    IpcMessage m("security_state", seq, tabId);
    m.payload.set("state", JsonValue(state));
    m.payload.set("host", JsonValue(host));
    m.payload.set("detail", JsonValue(detail));
    return m;
}

IpcMessage IpcProtocol::makeNavState(int64_t seq, int64_t tabId, bool canGoBack, bool canGoForward) {
    IpcMessage m("nav_state", seq, tabId);
    m.payload.set("can_go_back", JsonValue(canGoBack));
    m.payload.set("can_go_forward", JsonValue(canGoForward));
    return m;
}

IpcMessage IpcProtocol::makeScrollChanged(int64_t seq, int64_t tabId, int scrollY, int deltaY, bool atTop) {
    IpcMessage m("scroll_changed", seq, tabId);
    m.payload.set("scroll_y", JsonValue(scrollY));
    m.payload.set("delta_y", JsonValue(deltaY));
    m.payload.set("at_top", JsonValue(atTop));
    return m;
}

IpcMessage IpcProtocol::makeInputFocusChanged(int64_t seq, int64_t tabId, bool focused,
                                              const std::string& inputType) {
    IpcMessage m("input_focus_changed", seq, tabId);
    m.payload.set("focused", JsonValue(focused));
    m.payload.set("input_type", JsonValue(inputType));
    return m;
}

IpcMessage IpcProtocol::makeFindResult(int64_t seq, int64_t tabId, int activeMatch, int totalMatches) {
    IpcMessage m("find_result", seq, tabId);
    m.payload.set("active_match", JsonValue(activeMatch));
    m.payload.set("total_matches", JsonValue(totalMatches));
    return m;
}

IpcMessage IpcProtocol::makeDownloadRequested(int64_t seq, int64_t tabId, const std::string& downloadId,
                                              const std::string& url, const std::string& filename,
                                              const std::string& mimeType, int64_t totalBytes,
                                              const std::string& targetPath) {
    IpcMessage m("download_requested", seq, tabId);
    m.payload.set("download_id", JsonValue(downloadId));
    m.payload.set("url", JsonValue(url));
    m.payload.set("filename", JsonValue(filename));
    m.payload.set("mime_type", JsonValue(mimeType));
    m.payload.set("total_bytes", JsonValue(totalBytes));
    m.payload.set("target_path", JsonValue(targetPath));
    return m;
}

IpcMessage IpcProtocol::makeDownloadProgress(int64_t seq, const std::string& downloadId,
                                             int64_t receivedBytes, int64_t totalBytes,
                                             const std::string& state) {
    IpcMessage m("download_progress", seq, 0);
    m.payload.set("download_id", JsonValue(downloadId));
    m.payload.set("received_bytes", JsonValue(receivedBytes));
    m.payload.set("total_bytes", JsonValue(totalBytes));
    m.payload.set("state", JsonValue(state));
    return m;
}

IpcMessage IpcProtocol::makeDownloadFinished(int64_t seq, const std::string& downloadId,
                                             bool success, const std::string& targetPath,
                                             const std::string& mimeType, const std::string& error) {
    IpcMessage m("download_finished", seq, 0);
    m.payload.set("download_id", JsonValue(downloadId));
    m.payload.set("success", JsonValue(success));
    m.payload.set("target_path", JsonValue(targetPath));
    m.payload.set("mime_type", JsonValue(mimeType));
    m.payload.set("error", JsonValue(error));
    return m;
}

IpcMessage IpcProtocol::makeContextMenuRequested(int64_t seq, int64_t tabId, const std::string& linkUrl,
                                                 const std::string& imageUrl,
                                                 const std::string& selectionText, int x, int y) {
    IpcMessage m("context_menu_requested", seq, tabId);
    m.payload.set("link_url", JsonValue(linkUrl));
    m.payload.set("image_url", JsonValue(imageUrl));
    m.payload.set("selection_text", JsonValue(selectionText));
    m.payload.set("x", JsonValue(x));
    m.payload.set("y", JsonValue(y));
    return m;
}

IpcMessage IpcProtocol::makeClipboardCopy(int64_t seq, int64_t tabId, const std::string& text) {
    IpcMessage m("clipboard_copy", seq, tabId);
    m.payload.set("text", JsonValue(text));
    return m;
}

IpcMessage IpcProtocol::makeFullscreenChanged(int64_t seq, int64_t tabId, bool fullscreen) {
    IpcMessage m("fullscreen_changed", seq, tabId);
    m.payload.set("fullscreen", JsonValue(fullscreen));
    return m;
}

IpcMessage IpcProtocol::makeMediaState(int64_t seq, int64_t tabId, bool playing,
                                       const std::string& title, bool hasAudio) {
    IpcMessage m("media_state", seq, tabId);
    m.payload.set("playing", JsonValue(playing));
    m.payload.set("title", JsonValue(title));
    m.payload.set("has_audio", JsonValue(hasAudio));
    return m;
}

IpcMessage IpcProtocol::makeMemoryStats(int64_t seq, int64_t rssKb, int64_t v8HeapKb,
                                        int64_t blinkCacheKb, int liveTabs) {
    IpcMessage m("memory_stats", seq, 0);
    m.payload.set("rss_kb", JsonValue(rssKb));
    m.payload.set("v8_heap_kb", JsonValue(v8HeapKb));
    m.payload.set("blink_cache_kb", JsonValue(blinkCacheKb));
    m.payload.set("live_tabs", JsonValue(liveTabs));
    return m;
}

IpcMessage IpcProtocol::makeAdblockHit(int64_t seq, int64_t tabId, const std::string& host,
                                       const std::string& url) {
    IpcMessage m("adblock_hit", seq, tabId);
    m.payload.set("host", JsonValue(host));
    m.payload.set("url", JsonValue(url));
    return m;
}

IpcMessage IpcProtocol::makeTabDiscarded(int64_t seq, int64_t tabId, const std::string& reason) {
    IpcMessage m("tab_discarded", seq, tabId);
    m.payload.set("reason", JsonValue(reason));
    return m;
}

IpcMessage IpcProtocol::makeError(int64_t seq, int64_t tabId, const std::string& code,
                                  const std::string& message, bool fatal) {
    IpcMessage m("error", seq, tabId);
    m.payload.set("code", JsonValue(code));
    m.payload.set("message", JsonValue(message));
    m.payload.set("fatal", JsonValue(fatal));
    return m;
}

} // namespace core
} // namespace estagibrowser
