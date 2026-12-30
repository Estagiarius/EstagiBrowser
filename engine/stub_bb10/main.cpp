/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"
#include "estagibrowser/core/DownloadUtil.hpp"
#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"
#include "estagibrowser/core/MemoryGovernor.hpp"
#include "estagibrowser/core/UrlResolver.hpp"

#include <screen/screen.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>

using namespace estagibrowser::core;

namespace {

class StubScreenSurface {
public:
    StubScreenSurface()
        : ctx_(NULL), win_(NULL), width_(720), height_(556), attached_(false) {}

    ~StubScreenSurface() {
        destroy();
    }

    bool init(const std::string& group, const std::string& winId, int w, int h) {
        width_ = w > 0 ? w : 720;
        height_ = h > 0 ? h : 556;
        if (screen_create_context(&ctx_, SCREEN_APPLICATION_CONTEXT) != 0) {
            ctx_ = NULL;
            return false;
        }
        int type = group.empty() ? SCREEN_APPLICATION_WINDOW : SCREEN_CHILD_WINDOW;
        if (screen_create_window_type(&win_, ctx_, type) != 0) {
            win_ = NULL;
            destroy();
            return false;
        }
        if (!group.empty()) {
            if (screen_join_window_group(win_, group.c_str()) != 0) {
                destroy();
                return false;
            }
            screen_set_window_property_cv(win_, SCREEN_PROPERTY_ID_STRING,
                                          static_cast<int>(winId.size()), winId.c_str());
            int zorder = -1;
            screen_set_window_property_iv(win_, SCREEN_PROPERTY_ZORDER, &zorder);
            attached_ = true;
        }
        int format = SCREEN_FORMAT_RGBX8888;
        int usage = SCREEN_USAGE_WRITE | SCREEN_USAGE_NATIVE;
        int size[2] = { width_, height_ };
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_FORMAT, &format);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_USAGE, &usage);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_SIZE, size);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_SOURCE_SIZE, size);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_BUFFER_SIZE, size);
        if (screen_create_window_buffers(win_, 1) != 0) {
            destroy();
            return false;
        }
        paintCanvas(0x16222E, false);
        return true;
    }

    void resize(int w, int h) {
        if (!win_ || w <= 0 || h <= 0) return;
        width_ = w;
        height_ = h;
        int size[2] = { width_, height_ };
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_SIZE, size);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_SOURCE_SIZE, size);
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_BUFFER_SIZE, size);
        paintCanvas(0x16222E, false);
    }

    void paintCanvas(uint32_t bgRgb, bool desktopBanner) {
        if (!win_) return;
        screen_buffer_t buf = NULL;
        if (screen_get_window_property_pv(win_, SCREEN_PROPERTY_RENDER_BUFFERS,
                                          reinterpret_cast<void**>(&buf)) != 0 || !buf) {
            return;
        }
        void* ptr = NULL;
        int stride = 0;
        if (screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, &ptr) != 0 || !ptr) {
            return;
        }
        screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride);

        unsigned char r = static_cast<unsigned char>((bgRgb >> 16) & 0xFF);
        unsigned char g = static_cast<unsigned char>((bgRgb >> 8) & 0xFF);
        unsigned char b = static_cast<unsigned char>(bgRgb & 0xFF);
        unsigned char* base = static_cast<unsigned char*>(ptr);

        for (int y = 0; y < height_; ++y) {
            unsigned char* row = base + y * stride;
            bool isBorder = (y < 4) || (y >= height_ - 4);
            bool isHeader = desktopBanner && (y >= 8 && y < 14);
            unsigned char cr = isBorder ? 0x00 : (isHeader ? 0xFF : r);
            unsigned char cg = isBorder ? 0xA8 : (isHeader ? 0xC4 : g);
            unsigned char cb = isBorder ? 0xE8 : (isHeader ? 0x4D : b);
            for (int x = 0; x < width_; ++x) {
                row[x * 4 + 0] = cb;
                row[x * 4 + 1] = cg;
                row[x * 4 + 2] = cr;
                row[x * 4 + 3] = 0xFF;
            }
        }
        int rect[4] = { 0, 0, width_, height_ };
        screen_post_window(win_, buf, 1, rect, 0);
    }

    void setSuspended(bool suspended) {
        if (!win_) return;
        int idle = suspended ? 1 : 0;
        screen_set_window_property_iv(win_, SCREEN_PROPERTY_IDLE_MODE, &idle);
    }

    bool isAttached() const { return attached_; }

    void destroy() {
        if (win_) {
            screen_destroy_window(win_);
            win_ = NULL;
        }
        if (ctx_) {
            screen_destroy_context(ctx_);
            ctx_ = NULL;
        }
        attached_ = false;
    }

private:
    screen_context_t ctx_;
    screen_window_t win_;
    int width_;
    int height_;
    bool attached_;
};

struct StubTab {
    int64_t id;
    std::string url;
    bool desktopUa;
    double zoom;
    int scrollY;
    std::vector<std::string> history;
    size_t histIndex;
    StubTab() : id(0), desktopUa(false), zoom(1.0), scrollY(0), histIndex(0) {}
};

void emitPageState(IpcClient& client, int64_t& seq, StubScreenSurface& surface,
                   ContentBlocker& blocker, StubTab& tab, const std::string& url) {
    std::string matched;
    if (blocker.shouldBlockUrl(url, &matched)) {
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeAdblockHit(seq++, tab.id, matched, url)));
        surface.paintCanvas(0x3A1D24, tab.desktopUa);
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeTitleChanged(seq++, tab.id, "Bloqueado (" + matched + ")")));
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeLoadProgress(seq++, tab.id, 100, false)));
        return;
    }

    if (url.find("#download") != std::string::npos) {
        std::string fname = DownloadUtil::sanitizeFilename("demo_estagibrowser.txt", url);
        std::string dlDir = DownloadUtil::defaultDownloadDir();
        std::string target = DownloadUtil::resolveUniquePath(dlDir, fname);
        std::string mime = DownloadUtil::inferMimeType(fname);
        std::string dlId = "stub-dl-1";
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeDownloadRequested(seq++, tab.id, dlId, url, fname, mime, 64, target)));
        FILE* fp = ::fopen(target.c_str(), "wb");
        if (fp) {
            const char* body = "EstagiBrowser BB10 libscreen stub download test.\n";
            ::fwrite(body, 1, ::strlen(body), fp);
            ::fclose(fp);
            client.sendLine(IpcProtocol::serializeLine(
                IpcProtocol::makeDownloadFinished(seq++, dlId, true, target, mime, "")));
        } else {
            client.sendLine(IpcProtocol::serializeLine(
                IpcProtocol::makeDownloadFinished(seq++, dlId, false, target, mime, "write failed")));
        }
        return;
    }

    if (url.find("#context") != std::string::npos) {
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeContextMenuRequested(seq++, tab.id, "https://duckduckgo.com/",
                                                   "", "Link de exemplo", 360, 280)));
    }

    std::string host = UrlResolver::extractHost(url);
    bool isHttps = (url.compare(0, 8, "https://") == 0);
    surface.paintCanvas(isHttps ? 0x102536 : 0x262018, tab.desktopUa);
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeLoadProgress(seq++, tab.id, 40, true)));
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeUrlChanged(seq++, tab.id, url, true)));
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeSecurityState(seq++, tab.id,
                                       isHttps ? "secure" : "insecure",
                                       host, "Stub libscreen ativo (compile Chromium 120 via build-chromium-qnx.sh)")));
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeTitleChanged(seq++, tab.id,
                                      host.empty() ? url : host + " [Motor Stub]")));
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeNavState(seq++, tab.id,
                                  tab.histIndex > 0,
                                  tab.histIndex + 1 < tab.history.size())));
    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeLoadProgress(seq++, tab.id, 100, false)));

    if (url.find("#focus-input") != std::string::npos) {
        client.sendLine(IpcProtocol::serializeLine(
            IpcProtocol::makeInputFocusChanged(seq++, tab.id, true, "text")));
    }
}

} // namespace

int main() {
    const char* envSock = ::getenv("BB10_IPC_SOCKET");
    const char* envGroup = ::getenv("BB10_WINDOW_GROUP");
    const char* envWinId = ::getenv("BB10_WINDOW_ID");

    std::string sockPath = (envSock && envSock[0]) ? envSock : "";
    std::string winGroup = (envGroup && envGroup[0]) ? envGroup : "";
    std::string winId = (envWinId && envWinId[0]) ? envWinId : "estagibrowser_viewport";

    StubScreenSurface surface;
    surface.init(winGroup, winId, 720, 556);

    if (sockPath.empty()) {
        ::sleep(2);
        return 0;
    }

    IpcClient client;
    if (!client.connectTo(sockPath, 4000, NULL)) {
        return 1;
    }

    int64_t seq = 1;
    ContentBlocker blocker;
    std::map<int64_t, StubTab> tabs;
    int64_t myPid = static_cast<int64_t>(::getpid());

    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeReady(seq++, "stub", "bb10-libscreen-stub-1.0",
                               "skia_cpu", surface.isAttached(), myPid)));

    while (true) {
        std::vector<std::string> lines;
        bool disconnected = false;
        if (!client.pollRead(lines, disconnected, 50) || disconnected) {
            break;
        }

        for (size_t i = 0; i < lines.size(); ++i) {
            IpcMessage msg;
            if (!IpcProtocol::parseLine(lines[i], msg)) continue;

            if (msg.type == "ping") {
                int64_t ts = msg.payload.get("ts_ms").asInt(0);
                int64_t rss = MemoryGovernor::readProcessRssKb(myPid);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makePong(seq++, ts, rss, static_cast<int>(tabs.size()))));
            } else if (msg.type == "resize") {
                int w = static_cast<int>(msg.payload.get("width").asInt(720));
                int h = static_cast<int>(msg.payload.get("height").asInt(556));
                surface.resize(w, h);
            } else if (msg.type == "lifecycle_state") {
                std::string st = msg.payload.get("state").asString("foreground");
                surface.setSuspended(st != "foreground");
            } else if (msg.type == "set_adblock_rules") {
                blocker.clear();
                blocker.setEnabled(msg.payload.get("enabled").asBool(true));
                const JsonValue::Array& doms = msg.payload.get("domains").asArray();
                for (size_t k = 0; k < doms.size(); ++k) blocker.addRule(doms[k].asString(), false);
                const JsonValue::Array& excs = msg.payload.get("exceptions").asArray();
                for (size_t k = 0; k < excs.size(); ++k) blocker.addRule(excs[k].asString(), true);
            } else if (msg.type == "tab_create") {
                StubTab& t = tabs[msg.tabId];
                t.id = msg.tabId;
                t.desktopUa = msg.payload.get("desktop_ua").asBool(false);
                t.zoom = msg.payload.get("zoom").asDouble(1.0);
                std::string url = msg.payload.get("url").asString("");
                if (!url.empty() && url != "about:speeddial") {
                    t.history.clear();
                    t.history.push_back(url);
                    t.histIndex = 0;
                    t.url = url;
                    emitPageState(client, seq, surface, blocker, t, url);
                }
            } else if (msg.type == "tab_switch") {
                std::map<int64_t, StubTab>::iterator it = tabs.find(msg.tabId);
                if (it != tabs.end()) {
                    surface.paintCanvas(it->second.url.compare(0, 8, "https://") == 0 ? 0x102536 : 0x262018,
                                        it->second.desktopUa);
                }
            } else if (msg.type == "tab_close") {
                tabs.erase(msg.tabId);
            } else if (msg.type == "tab_discard") {
                tabs.erase(msg.tabId);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeTabDiscarded(seq++, msg.tabId, "memory_governor")));
            } else if (msg.type == "navigate") {
                std::string url = msg.payload.get("url").asString("");
                StubTab& tab = tabs[msg.tabId];
                tab.id = msg.tabId;
                if (!tab.history.empty() && tab.histIndex + 1 < tab.history.size()) {
                    tab.history.resize(tab.histIndex + 1);
                }
                tab.history.push_back(url);
                tab.histIndex = tab.history.size() - 1;
                tab.url = url;
                emitPageState(client, seq, surface, blocker, tab, url);
            } else if (msg.type == "back" || msg.type == "forward") {
                std::map<int64_t, StubTab>::iterator it = tabs.find(msg.tabId);
                if (it != tabs.end() && !it->second.history.empty()) {
                    StubTab& tab = it->second;
                    if (msg.type == "back" && tab.histIndex > 0) --tab.histIndex;
                    else if (msg.type == "forward" && tab.histIndex + 1 < tab.history.size()) ++tab.histIndex;
                    tab.url = tab.history[tab.histIndex];
                    emitPageState(client, seq, surface, blocker, tab, tab.url);
                }
            } else if (msg.type == "reload") {
                std::map<int64_t, StubTab>::iterator it = tabs.find(msg.tabId);
                if (it != tabs.end() && !it->second.url.empty()) {
                    emitPageState(client, seq, surface, blocker, it->second, it->second.url);
                }
            } else if (msg.type == "stop") {
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
            } else if (msg.type == "set_zoom") {
                tabs[msg.tabId].zoom = msg.payload.get("factor").asDouble(1.0);
            } else if (msg.type == "set_user_agent") {
                StubTab& tab = tabs[msg.tabId];
                tab.desktopUa = msg.payload.get("desktop").asBool(false);
                if (!tab.url.empty()) {
                    surface.paintCanvas(tab.url.compare(0, 8, "https://") == 0 ? 0x102536 : 0x262018,
                                        tab.desktopUa);
                }
            } else if (msg.type == "find_in_page") {
                std::string q = msg.payload.get("query").asString("");
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeFindResult(seq++, msg.tabId, q.empty() ? 0 : 1, q.empty() ? 0 : 2)));
            } else if (msg.type == "focus_state") {
                bool f = msg.payload.get("focused").asBool(false);
                if (!f) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeInputFocusChanged(seq++, msg.tabId, false, "none")));
                }
            } else if (msg.type == "key_event") {
                std::string cmd = msg.payload.get("command").asString("");
                StubTab& tab = tabs[msg.tabId];
                int prevY = tab.scrollY;
                if (cmd == "scroll_top") tab.scrollY = 0;
                else if (cmd == "scroll_bottom") tab.scrollY = 1000;
                else if (cmd == "page_down") tab.scrollY += 200;
                else if (cmd == "page_up") tab.scrollY = tab.scrollY > 200 ? (tab.scrollY - 200) : 0;
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeScrollChanged(seq++, msg.tabId, tab.scrollY,
                                                   tab.scrollY - prevY, tab.scrollY == 0)));
            } else if (msg.type == "text_input" || msg.type == "clipboard_paste") {
                std::string txt = msg.payload.get("text").asString("");
                if (!txt.empty()) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeTitleChanged(seq++, msg.tabId, "Texto: " + txt)));
                }
            }
        }
    }

    client.close();
    return 0;
}
