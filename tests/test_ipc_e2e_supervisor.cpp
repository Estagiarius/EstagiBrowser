/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"

#include "TestAssert.hpp"
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace estagibrowser::core;

namespace {

pid_t spawnMock(const std::string& sockPath, const std::string& dlDir) {
    pid_t pid = ::fork();
    if (pid == 0) {
        ::setenv("BB10_IPC_SOCKET", sockPath.c_str(), 1);
        ::setenv("ESTAGIBROWSER_DOWNLOAD_DIR", dlDir.c_str(), 1);
        char* argv[] = { const_cast<char*>(ENGINE_MOCK_PATH), NULL };
        ::execv(ENGINE_MOCK_PATH, argv);
        ::_exit(127);
    }
    TEST_CHECK(pid > 0);
    return pid;
}

bool waitForEvent(IpcServer& srv, std::vector<IpcMessage>& inbox,
                  const std::string& expectedType,
                  IpcMessage& outMsg, int timeoutTotalMs = 3000) {
    for (size_t i = 0; i < inbox.size(); ++i) {
        if (inbox[i].type == expectedType) {
            outMsg = inbox[i];
            inbox.erase(inbox.begin() + static_cast<std::vector<IpcMessage>::difference_type>(i));
            return true;
        }
    }
    int elapsed = 0;
    while (elapsed < timeoutTotalMs) {
        std::vector<std::string> lines;
        bool disc = false;
        srv.pollRead(lines, disc, 20);
        for (size_t i = 0; i < lines.size(); ++i) {
            IpcMessage m;
            if (IpcProtocol::parseLine(lines[i], m)) {
                inbox.push_back(m);
            }
        }
        for (size_t i = 0; i < inbox.size(); ++i) {
            if (inbox[i].type == expectedType) {
                outMsg = inbox[i];
                inbox.erase(inbox.begin() + static_cast<std::vector<IpcMessage>::difference_type>(i));
                return true;
            }
        }
        if (disc) return false;
        elapsed += 20;
    }
    return false;
}

} // namespace

int main() {
    char sockPath[128];
    char dlDir[128];
    std::snprintf(sockPath, sizeof(sockPath), "/tmp/eb_e2e_%ld.sock", static_cast<long>(::getpid()));
    std::snprintf(dlDir, sizeof(dlDir), "/tmp/eb_dl_%ld", static_cast<long>(::getpid()));
    ::mkdir(dlDir, 0700);

    IpcServer srv;
    std::string err;
    TEST_CHECK(srv.listenOn(sockPath, &err));

    // 1. Spawn mock engine and accept connection
    pid_t child = spawnMock(sockPath, dlDir);
    bool accepted = false;
    for (int i = 0; i < 100; ++i) {
        if (srv.acceptPending()) {
            accepted = true;
            break;
        }
        ::usleep(20000);
    }
    TEST_CHECK(accepted);

    std::vector<IpcMessage> inbox;
    IpcMessage msg;
    TEST_CHECK(waitForEvent(srv, inbox, "ready", msg));
    TEST_CHECK(msg.payload.get("engine_mode").asString() == "mock");

    // 2. Handshake + AdBlock rules sync
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeHello(1, "wg_q5", "estagibrowser_viewport", 720, 556, 1.0, false, true))));
    std::vector<std::string> doms;
    doms.push_back("ads.tracker.test");
    std::vector<std::string> excs;
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeSetAdblockRules(2, true, doms, excs))));

    // 3. Navigate + focus_input trigger + security_state
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeTabCreate(3, 1, "https://example.org/form#focus-input", false, false, 1.0))));
    TEST_CHECK(waitForEvent(srv, inbox, "security_state", msg));
    TEST_CHECK(msg.payload.get("state").asString() == "secure");
    TEST_CHECK(waitForEvent(srv, inbox, "input_focus_changed", msg));
    TEST_CHECK(msg.payload.get("focused").asBool(false) == true);

    // Release focus via Esc sync
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeFocusState(4, 1, false))));
    TEST_CHECK(waitForEvent(srv, inbox, "input_focus_changed", msg));
    TEST_CHECK(msg.payload.get("focused").asBool(true) == false);

    // 4. AdBlock rejection
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeNavigate(5, 1, "https://sub.ads.tracker.test/banner.js"))));
    TEST_CHECK(waitForEvent(srv, inbox, "adblock_hit", msg));
    TEST_CHECK(msg.payload.get("host").asString() == "ads.tracker.test");

    // 5. Real file download E2E
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeNavigate(6, 1, "https://example.org/files/pacote_teste.txt#download"))));
    TEST_CHECK(waitForEvent(srv, inbox, "download_finished", msg));
    TEST_CHECK(msg.payload.get("success").asBool(false) == true);
    std::string targetFile = msg.payload.get("target_path").asString();
    struct stat st;
    TEST_CHECK(::stat(targetFile.c_str(), &st) == 0 && st.st_size > 0);
    std::remove(targetFile.c_str());

    // 6. Tab discard + Ping/Pong
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makeTabDiscard(7, 1))));
    TEST_CHECK(waitForEvent(srv, inbox, "tab_discarded", msg));
    TEST_CHECK(srv.sendLine(IpcProtocol::serializeLine(IpcProtocol::makePing(8, 123456))));
    TEST_CHECK(waitForEvent(srv, inbox, "pong", msg));
    TEST_CHECK(msg.payload.get("ts_ms").asInt(0) == 123456);

    // 7. Crash detection (SIGKILL) and clean recovery restart (RNF07)
    ::kill(child, SIGKILL);
    int status = 0;
    ::waitpid(child, &status, 0);

    bool detectedDisconnect = false;
    for (int i = 0; i < 20; ++i) {
        std::vector<std::string> dummy;
        bool disc = false;
        srv.pollRead(dummy, disc, 20);
        if (disc) {
            detectedDisconnect = true;
            break;
        }
    }
    TEST_CHECK(detectedDisconnect);
    inbox.clear();

    // Restart engine on same server socket without shutting down supervisor
    pid_t child2 = spawnMock(sockPath, dlDir);
    bool reaccepted = false;
    for (int i = 0; i < 100; ++i) {
        if (srv.acceptPending()) {
            reaccepted = true;
            break;
        }
        ::usleep(20000);
    }
    TEST_CHECK(reaccepted);
    TEST_CHECK(waitForEvent(srv, inbox, "ready", msg));

    ::kill(child2, SIGTERM);
    ::waitpid(child2, &status, 0);
    srv.closeAll();
    ::rmdir(dlDir);

    std::cout << "test_ipc_e2e_supervisor: PASS\n";
    return 0;
}
