/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"
#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"
#include "estagibrowser/core/MemoryGovernor.hpp"
#include "estagibrowser/core/UrlResolver.hpp"

#include <screen/screen.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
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
        paintCanvas(0x16222E);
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
        paintCanvas(0x16222E);
    }

    void paintCanvas(uint32_t bgRgb) {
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
            bool isAccent = (y < 4) || (y >= height_ - 4);
            unsigned char cr = isAccent ? 0x00 : r;
            unsigned char cg = isAccent ? 0xA8 : g;
            unsigned char cb = isAccent ? 0xE8 : b;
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
    std::vector<std::string> history;
    size_t histIndex;
    StubTab() : id(0), desktopUa(false), zoom(1.0), histIndex(0) {}
};

} // namespace

int main() {
    const char* envSock = std::getenv("BB10_IPC_SOCKET");
    const char* envGroup = std::getenv("BB10_WINDOW_GROUP");
    const char* envWinId = std::getenv("BB10_WINDOW_ID");

    std::string sockPath = (envSock && envSock[0]) ? envSock : "";
    std::string winGroup = (envGroup && envGroup[0]) ? envGroup : "";
    std::string winId = (envWinId && envWinId[0]) ? envWinId : "estagibrowser_viewport";

    StubScreenSurface surface;
    surface.init(winGroup, winId, 720, 556);

    if (sockPath.empty()) {
        // Standalone diagnostic sleep if invoked without IPC socket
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
            } else if (msg.type == "tab_create") {
                StubTab t;
                t.id = msg.tabId;
                t.url = msg.payload.get("url").asString("");
                t.desktopUa = msg.payload.get("desktop_ua").asBool(false);
                t.zoom = msg.payload.get("zoom").asDouble(1.0);
                tabs[t.id] = t;
            } else if (msg.type == "tab_close") {
                tabs.erase(msg.tabId);
            } else if (msg.type == "tab_discard") {
                tabs.erase(msg.tabId);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeTabDiscarded(seq++, msg.tabId, "memory_governor")));
            } else if (msg.type == "navigate") {
                std::string url = msg.payload.get("url").asString("");
                std::string matched;
                if (blocker.shouldBlockUrl(url, &matched)) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeAdblockHit(seq++, msg.tabId, matched, url)));
                    surface.paintCanvas(0x3A1D24);
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeTitleChanged(seq++, msg.tabId, "Bloqueado (" + matched + ")")));
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
                    continue;
                }
                StubTab& tab = tabs[msg.tabId];
                tab.id = msg.tabId;
                if (tab.histIndex + 1 < tab.history.size()) tab.history.resize(tab.histIndex + 1);
                tab.history.push_back(url);
                tab.histIndex = tab.history.size() - 1;
                tab.url = url;
                std::string host = UrlResolver::extractHost(url);

                surface.paintCanvas(url.compare(0, 8, "https://") == 0 ? 0x102536 : 0x262018);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeUrlChanged(seq++, msg.tabId, url, true)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeSecurityState(seq++, msg.tabId,
                                                   url.compare(0, 8, "https://") == 0 ? "secure" : "insecure",
                                                   host, "Stub libscreen ativo (compile Chromium 120 via build-chromium-qnx.sh)")));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeTitleChanged(seq++, msg.tabId,
                                                  host.empty() ? url : host + " [Motor Stub]")));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeNavState(seq++, msg.tabId, tab.histIndex > 0, false)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
            }
        }
    }

    client.close();
    return 0;
}
