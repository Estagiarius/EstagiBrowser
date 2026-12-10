/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "content/shell/browser/qnx_ipc_bridge.h"
#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"

#include "TestAssert.hpp"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace estagibrowser::core;

namespace {

class TestCommandDelegate : public content::QnxIpcCommandDelegate {
public:
    bool gotHello = false;
    std::string helloGroup;
    bool gotTabCreate = false;
    int64_t createdTabId = 0;
    std::string createdUrl;
    bool gotTabSwitch = false;
    int64_t switchedTabId = 0;
    bool gotTabClose = false;
    bool gotTabDiscard = false;
    bool gotNavigate = false;
    std::string navigatedUrl;
    bool gotBack = false;
    bool gotForward = false;
    bool gotReload = false;
    bool reloadBypass = false;
    bool gotStop = false;
    double zoomFactor = 1.0;
    std::string findQuery;
    bool gotFindStop = false;
    bool desktopUa = false;
    int resizeW = 0;
    int resizeH = 0;
    std::string keyCommand;
    std::string textInput;
    bool focusState = true;
    bool privateMode = false;
    bool clearedCache = false;
    bool clearedCookies = false;
    std::string dlActionId;
    std::string dlAction;
    std::string lifecycle;
    std::string trimLevel;
    std::string pastedText;
    int mediaDelta = 0;
    bool gotExitFullscreen = false;

    void OnHello(const std::string& window_group, const std::string&,
                 int, int, double, bool, bool) override {
        gotHello = true;
        helloGroup = window_group;
    }
    void OnTabCreate(int64_t tab_id, const std::string& url,
                     bool, bool, double) override {
        gotTabCreate = true;
        createdTabId = tab_id;
        createdUrl = url;
    }
    void OnTabSwitch(int64_t tab_id, bool, double) override {
        gotTabSwitch = true;
        switchedTabId = tab_id;
    }
    void OnTabClose(int64_t) override { gotTabClose = true; }
    void OnTabDiscard(int64_t) override { gotTabDiscard = true; }
    void OnNavigate(int64_t, const std::string& url) override {
        gotNavigate = true;
        navigatedUrl = url;
    }
    void OnBack(int64_t) override { gotBack = true; }
    void OnForward(int64_t) override { gotForward = true; }
    void OnReload(int64_t, bool bypass_cache) override {
        gotReload = true;
        reloadBypass = bypass_cache;
    }
    void OnStop(int64_t) override { gotStop = true; }
    void OnSetZoom(int64_t, double factor) override { zoomFactor = factor; }
    void OnFindInPage(int64_t, const std::string& query, bool, bool, bool) override {
        findQuery = query;
    }
    void OnFindStop(int64_t) override { gotFindStop = true; }
    void OnSetUserAgent(int64_t, bool desktop) override { desktopUa = desktop; }
    void OnResize(int width, int height) override { resizeW = width; resizeH = height; }
    void OnKeyEvent(int64_t, const std::string&, int, const std::string&, int,
                    const std::string& command) override {
        keyCommand = command;
    }
    void OnTextInput(int64_t, const std::string& text) override { textInput = text; }
    void OnFocusState(int64_t, bool focused) override { focusState = focused; }
    void OnSetPrivateMode(int64_t, bool enabled) override { privateMode = enabled; }
    void OnClearBrowsingData(bool cache, bool cookies, bool) override {
        clearedCache = cache;
        clearedCookies = cookies;
    }
    void OnDownloadAction(const std::string& id, const std::string& action) override {
        dlActionId = id;
        dlAction = action;
    }
    void OnLifecycleState(const std::string& state) override { lifecycle = state; }
    void OnTrimMemory(const std::string& level) override { trimLevel = level; }
    void OnClipboardPaste(int64_t, const std::string& text) override { pastedText = text; }
    void OnMediaVolume(int64_t, int delta) override { mediaDelta = delta; }
    void OnExitFullscreen(int64_t) override { gotExitFullscreen = true; }
};

void writeFile(const std::string& path, const std::string& content) {
    FILE* fp = std::fopen(path.c_str(), "wb");
    TEST_CHECK(fp != nullptr);
    std::fwrite(content.data(), 1, content.size(), fp);
    std::fclose(fp);
}

void testPatchScriptIdempotency() {
    char baseDir[128];
    std::snprintf(baseDir, sizeof(baseDir), "/tmp/eb_patch_test_%ld", static_cast<long>(::getpid()));
    std::string root(baseDir);

    std::string rmCmd = "rm -rf " + root;
    TEST_CHECK(std::system(rmCmd.c_str()) == 0);

    std::string mkCmd = "mkdir -p " + root + "/ui/ozone/platform/qnx_screen " + root + "/content/shell/browser";
    TEST_CHECK(std::system(mkCmd.c_str()) == 0);

    writeFile(root + "/ui/ozone/platform/qnx_screen/BUILD.gn",
              "source_set(\"qnx_screen\") {\n  sources = [\n    \"qnx_screen_window.cc\",\n  ]\n}\n");
    writeFile(root + "/ui/ozone/platform/qnx_screen/qnx_screen_window.h",
              "namespace ui {\nclass QnxScreenWindowManager;\nclass QnxScreenWindow {\n private:\n  screen_window_t window_;\n};\n}\n");
    writeFile(root + "/ui/ozone/platform/qnx_screen/qnx_screen_window.cc",
              "#include \"ui/ozone/platform/qnx_screen/qnx_screen_window.h\"\nnamespace ui {\nvoid Init() {\n  screen_create_window(&window_, ctx_);\n}\n}\n");
    writeFile(root + "/content/shell/BUILD.gn",
              "static_library(\"content_shell_lib\") {\n  sources = [\n    \"browser/shell.h\",\n  ]\n}\n");
    writeFile(root + "/content/shell/browser/shell_browser_main_parts.cc",
              "#include \"content/shell/browser/shell.h\"\nint PreMain() {\n  Shell::Initialize(nullptr);\n  return 0;\n}\n");
    writeFile(root + "/content/shell/browser/shell_download_manager_delegate.cc",
              "#include \"content/shell/browser/shell_download_manager_delegate.h\"\nbool DetermineDownloadTarget(DownloadItem* item) {\n  return true;\n}\n");

    std::string cmd = "python3 " + std::string(INTEGRATION_SCRIPT_PATH) + " " + root;
    TEST_CHECK(std::system(cmd.c_str()) == 0);
    // Run a second time to verify idempotency ([SKIP] without errors)
    TEST_CHECK(std::system(cmd.c_str()) == 0);

    TEST_CHECK(std::system(rmCmd.c_str()) == 0);
}

bool waitMessage(IpcServer& srv, std::vector<IpcMessage>& inbox,
                 const std::string& type, IpcMessage& out) {
    for (size_t i = 0; i < inbox.size(); ++i) {
        if (inbox[i].type == type) {
            out = inbox[i];
            inbox.erase(inbox.begin() + static_cast<std::vector<IpcMessage>::difference_type>(i));
            return true;
        }
    }
    for (int i = 0; i < 100; ++i) {
        std::vector<std::string> lines;
        bool disc = false;
        srv.pollRead(lines, disc, 15);
        for (const auto& l : lines) {
            IpcMessage m;
            if (IpcProtocol::parseLine(l, m)) {
                inbox.push_back(m);
            }
        }
        for (size_t k = 0; k < inbox.size(); ++k) {
            if (inbox[k].type == type) {
                out = inbox[k];
                inbox.erase(inbox.begin() + static_cast<std::vector<IpcMessage>::difference_type>(k));
                return true;
            }
        }
        if (disc) return false;
    }
    return false;
}

} // namespace

int main() {
    char sockPath[128];
    std::snprintf(sockPath, sizeof(sockPath), "/tmp/eb_bridge_%ld.sock", static_cast<long>(::getpid()));

    IpcServer srv;
    std::string err;
    TEST_CHECK(srv.listenOn(sockPath, &err));

    auto* bridge = content::QnxIpcBridge::GetInstance();
    TestCommandDelegate del;
    bridge->SetDelegate(&del);
    TEST_CHECK(bridge->StartOnPath(sockPath));

    bool accepted = false;
    for (int i = 0; i < 50; ++i) {
        if (srv.acceptPending()) { accepted = true; break; }
        ::usleep(10000);
    }
    TEST_CHECK(accepted);

    std::vector<IpcMessage> inbox;
    bridge->NotifyReady("egl", true);
    IpcMessage readyMsg;
    TEST_CHECK(waitMessage(srv, inbox, "ready", readyMsg));
    TEST_CHECK(readyMsg.payload.get("engine_mode").asString() == "chromium");
    TEST_CHECK(readyMsg.payload.get("gpu_backend").asString() == "egl");
    TEST_CHECK(readyMsg.payload.get("window_attached").asBool(false) == true);

    std::vector<std::string> doms = {"doubleclick.net", "metrics.test"};
    std::vector<std::string> excs = {"ok.doubleclick.net"};

    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeHello(1, "bb10_grp_1", "estagibrowser_viewport", 720, 556, 1.0, false, true)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSetAdblockRules(2, true, doms, excs)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTabCreate(3, 10, "https://duckduckgo.com/", false, false, 1.0)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeNavigate(4, 10, "https://pt.wikipedia.org/")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTabSwitch(5, 10, true, 1.25)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSimpleTabCmd("back", 6, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSimpleTabCmd("forward", 7, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeReload(8, 10, true)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSimpleTabCmd("stop", 9, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSetZoom(10, 10, 1.4)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeFindInPage(11, 10, "QNX", true, false, true)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSimpleTabCmd("find_stop", 12, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSetUserAgent(13, 10, true)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeResize(14, 720, 720)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeKeyEvent(15, 10, "press", 'T', "", 0, "scroll_top")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTextInput(16, 10, "programação Q5")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeFocusState(17, 10, false)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSetPrivateMode(18, 10, true)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeClearBrowsingData(19, true, true, false)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeDownloadAction(20, "dl-5", "pause")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeLifecycleState(21, "background")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTrimMemory(22, "critical")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeClipboardPaste(23, 10, "colado")));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeMediaVolume(24, 10, 1)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeSimpleTabCmd("exit_fullscreen", 25, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTabDiscard(26, 10)));
    srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makePing(27, 999888)));

    for (int i = 0; i < 10; ++i) {
        bridge->PollIncoming();
        ::usleep(5000);
    }

    TEST_CHECK(del.gotHello && del.helloGroup == "bb10_grp_1");
    TEST_CHECK(del.gotTabCreate && del.createdTabId == 10 && del.createdUrl == "https://duckduckgo.com/");
    TEST_CHECK(del.gotNavigate && del.navigatedUrl == "https://pt.wikipedia.org/");
    TEST_CHECK(del.gotTabSwitch && del.switchedTabId == 10);
    TEST_CHECK(del.gotTabDiscard);
    TEST_CHECK(del.gotBack && del.gotForward && del.gotReload && del.reloadBypass && del.gotStop);
    TEST_CHECK(del.zoomFactor > 1.39 && del.zoomFactor < 1.41);
    TEST_CHECK(del.findQuery == "QNX" && del.gotFindStop);
    TEST_CHECK(del.desktopUa == true);
    TEST_CHECK(del.resizeW == 720 && del.resizeH == 720);
    TEST_CHECK(del.keyCommand == "scroll_top");
    TEST_CHECK(del.textInput == "programação Q5");
    TEST_CHECK(del.focusState == false);
    TEST_CHECK(del.privateMode == true);
    TEST_CHECK(del.clearedCache && del.clearedCookies);
    TEST_CHECK(del.dlActionId == "dl-5" && del.dlAction == "pause");
    TEST_CHECK(del.lifecycle == "background");
    TEST_CHECK(del.trimLevel == "critical");
    TEST_CHECK(del.pastedText == "colado");
    TEST_CHECK(del.mediaDelta == 1);
    TEST_CHECK(del.gotExitFullscreen);

    // AdBlock rules parsed and matching subdomains while honoring exceptions
    TEST_CHECK(bridge->IsAdblockEnabled());
    TEST_CHECK(bridge->BlockedDomainsCount() == 2);
    TEST_CHECK(bridge->ExceptionDomainsCount() == 1);
    std::string hit;
    TEST_CHECK(bridge->ShouldBlockRequestUrl("https://ad.doubleclick.net/js", &hit));
    TEST_CHECK(hit == "doubleclick.net");
    TEST_CHECK(!bridge->ShouldBlockRequestUrl("https://ok.doubleclick.net/safe", &hit));

    IpcMessage discardedMsg, pongMsg;
    TEST_CHECK(waitMessage(srv, inbox, "tab_discarded", discardedMsg));
    TEST_CHECK(waitMessage(srv, inbox, "pong", pongMsg));
    TEST_CHECK(pongMsg.payload.get("ts_ms").asInt(0) == 999888);

    bridge->Shutdown();
    srv.closeAll();

    testPatchScriptIdempotency();

    std::cout << "test_chromium_ipc_bridge: PASS\n";
    return 0;
}
