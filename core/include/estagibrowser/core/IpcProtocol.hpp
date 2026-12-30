/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_IPCPROTOCOL_HPP
#define ESTAGIBROWSER_CORE_IPCPROTOCOL_HPP

#include "estagibrowser/core/JsonLite.hpp"

#include <stdint.h>
#include <string>
#include <vector>

namespace estagibrowser {
namespace core {

struct IpcMessage {
    std::string type;
    int64_t seq;
    int64_t tabId;
    JsonValue payload;

    IpcMessage() : seq(0), tabId(0), payload(JsonValue::makeObject()) {}
    IpcMessage(const std::string& t, int64_t s, int64_t tid)
        : type(t), seq(s), tabId(tid), payload(JsonValue::makeObject()) {}
};

class IpcProtocol {
public:
    static const size_t kMaxLineBytes = 1048576U; // 1 MiB

    static std::string serializeLine(const IpcMessage& msg);
    static bool parseLine(const std::string& line, IpcMessage& out, std::string* err = NULL);

    // Cascades -> Engine commands
    static IpcMessage makeHello(int64_t seq, const std::string& windowGroup,
                                const std::string& windowId, int width, int height,
                                double scaleFactor, bool desktopUaDefault,
                                bool adblockEnabled);
    static IpcMessage makePing(int64_t seq, int64_t tsMs);
    static IpcMessage makeTabCreate(int64_t seq, int64_t tabId, const std::string& url,
                                    bool desktopUa, bool isPrivate, double zoomFactor);
    static IpcMessage makeTabSwitch(int64_t seq, int64_t tabId, bool desktopUa, double zoomFactor);
    static IpcMessage makeTabClose(int64_t seq, int64_t tabId);
    static IpcMessage makeTabDiscard(int64_t seq, int64_t tabId);
    static IpcMessage makeNavigate(int64_t seq, int64_t tabId, const std::string& url);
    static IpcMessage makeSimpleTabCmd(const std::string& type, int64_t seq, int64_t tabId);
    static IpcMessage makeReload(int64_t seq, int64_t tabId, bool bypassCache);
    static IpcMessage makeSetZoom(int64_t seq, int64_t tabId, double factor);
    static IpcMessage makeFindInPage(int64_t seq, int64_t tabId, const std::string& query,
                                     bool forward, bool matchCase, bool findNext);
    static IpcMessage makeSetUserAgent(int64_t seq, int64_t tabId, bool desktop);
    static IpcMessage makeResize(int64_t seq, int width, int height);
    static IpcMessage makeKeyEvent(int64_t seq, int64_t tabId, const std::string& action,
                                   int key, const std::string& text, int modifiers,
                                   const std::string& command);
    static IpcMessage makeTextInput(int64_t seq, int64_t tabId, const std::string& text);
    static IpcMessage makeFocusState(int64_t seq, int64_t tabId, bool focused);
    static IpcMessage makeSetPrivateMode(int64_t seq, int64_t tabId, bool enabled);
    static IpcMessage makeSetAdblockRules(int64_t seq, bool enabled,
                                          const std::vector<std::string>& domains,
                                          const std::vector<std::string>& exceptions);
    static IpcMessage makeClearBrowsingData(int64_t seq, bool cache, bool cookies, bool storage);
    static IpcMessage makeDownloadAction(int64_t seq, const std::string& downloadId,
                                         const std::string& action);
    static IpcMessage makeLifecycleState(int64_t seq, const std::string& state);
    static IpcMessage makeTrimMemory(int64_t seq, const std::string& level);
    static IpcMessage makeClipboardPaste(int64_t seq, int64_t tabId, const std::string& text);
    static IpcMessage makeMediaVolume(int64_t seq, int64_t tabId, int delta);

    // Engine -> Cascades events
    static IpcMessage makeReady(int64_t seq, const std::string& engineMode,
                                const std::string& engineVersion, const std::string& gpuBackend,
                                bool windowAttached, int64_t pid);
    static IpcMessage makePong(int64_t seq, int64_t tsMs, int64_t rssKb, int liveTabs);
    static IpcMessage makeUrlChanged(int64_t seq, int64_t tabId, const std::string& url, bool isMainFrame);
    static IpcMessage makeTitleChanged(int64_t seq, int64_t tabId, const std::string& title);
    static IpcMessage makeLoadProgress(int64_t seq, int64_t tabId, int progress, bool isLoading);
    static IpcMessage makeSecurityState(int64_t seq, int64_t tabId, const std::string& state,
                                        const std::string& host, const std::string& detail);
    static IpcMessage makeNavState(int64_t seq, int64_t tabId, bool canGoBack, bool canGoForward);
    static IpcMessage makeScrollChanged(int64_t seq, int64_t tabId, int scrollY, int deltaY, bool atTop);
    static IpcMessage makeInputFocusChanged(int64_t seq, int64_t tabId, bool focused,
                                            const std::string& inputType);
    static IpcMessage makeFindResult(int64_t seq, int64_t tabId, int activeMatch, int totalMatches);
    static IpcMessage makeDownloadRequested(int64_t seq, int64_t tabId, const std::string& downloadId,
                                            const std::string& url, const std::string& filename,
                                            const std::string& mimeType, int64_t totalBytes,
                                            const std::string& targetPath);
    static IpcMessage makeDownloadProgress(int64_t seq, const std::string& downloadId,
                                           int64_t receivedBytes, int64_t totalBytes,
                                           const std::string& state);
    static IpcMessage makeDownloadFinished(int64_t seq, const std::string& downloadId,
                                           bool success, const std::string& targetPath,
                                           const std::string& mimeType, const std::string& error);
    static IpcMessage makeContextMenuRequested(int64_t seq, int64_t tabId, const std::string& linkUrl,
                                               const std::string& imageUrl,
                                               const std::string& selectionText, int x, int y);
    static IpcMessage makeClipboardCopy(int64_t seq, int64_t tabId, const std::string& text);
    static IpcMessage makeFullscreenChanged(int64_t seq, int64_t tabId, bool fullscreen);
    static IpcMessage makeMediaState(int64_t seq, int64_t tabId, bool playing,
                                     const std::string& title, bool hasAudio);
    static IpcMessage makeMemoryStats(int64_t seq, int64_t rssKb, int64_t v8HeapKb,
                                      int64_t blinkCacheKb, int liveTabs);
    static IpcMessage makeAdblockHit(int64_t seq, int64_t tabId, const std::string& host,
                                     const std::string& url);
    static IpcMessage makeTabDiscarded(int64_t seq, int64_t tabId, const std::string& reason);
    static IpcMessage makeError(int64_t seq, int64_t tabId, const std::string& code,
                                const std::string& message, bool fatal);
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_IPCPROTOCOL_HPP
