/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"
#include "estagibrowser/core/DownloadUtil.hpp"
#include "estagibrowser/core/IpcProtocol.hpp"
#include "estagibrowser/core/IpcTransport.hpp"
#include "estagibrowser/core/UrlResolver.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <unistd.h>
#include <vector>

using namespace estagibrowser::core;

namespace {

struct MockTab {
    int64_t id;
    std::string url;
    std::string title;
    bool desktopUa;
    bool isPrivate;
    double zoom;
    std::vector<std::string> history;
    size_t histIndex;

    MockTab() : id(0), desktopUa(false), isPrivate(false), zoom(1.0), histIndex(0) {}
};

struct MockDownload {
    std::string id;
    std::string url;
    std::string filename;
    std::string targetPath;
    std::string mimeType;
    int64_t totalBytes;
    int64_t receivedBytes;
    bool paused;
    bool canceled;
    bool completed;
    MockDownload() : totalBytes(1024), receivedBytes(0), paused(false), canceled(false), completed(false) {}
};

} // namespace

int main(int argc, char** argv) {
    std::string sockPath;
    const char* envSock = std::getenv("BB10_IPC_SOCKET");
    if (envSock && envSock[0]) sockPath = envSock;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--ipc-socket") {
            sockPath = argv[i + 1];
        }
    }
    if (sockPath.empty()) {
        std::fprintf(stderr, "estagibrowser_engine_mock: BB10_IPC_SOCKET missing\n");
        return 2;
    }

    IpcClient client;
    std::string err;
    if (!client.connectTo(sockPath, 3000, &err)) {
        std::fprintf(stderr, "estagibrowser_engine_mock: connect failed: %s\n", err.c_str());
        return 3;
    }

    int64_t seq = 1;
    ContentBlocker blocker;
    std::map<int64_t, MockTab> tabs;
    std::map<std::string, MockDownload> downloads;
    int64_t activeTabId = 0;
    int dlCounter = 1;

    client.sendLine(IpcProtocol::serializeLine(
        IpcProtocol::makeReady(seq++, "mock", "120.0.6099-mock", "skia_cpu", true,
                               static_cast<int64_t>(::getpid()))));

    bool running = true;
    while (running) {
        std::vector<std::string> lines;
        bool disconnected = false;
        if (!client.pollRead(lines, disconnected, 25) || disconnected) {
            break;
        }

        for (size_t i = 0; i < lines.size(); ++i) {
            IpcMessage msg;
            if (!IpcProtocol::parseLine(lines[i], msg)) continue;

            if (msg.type == "hello") {
                blocker.setEnabled(msg.payload.get("adblock_enabled").asBool(true));
            } else if (msg.type == "ping") {
                int64_t ts = msg.payload.get("ts_ms").asInt(0);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makePong(seq++, ts, 180000, static_cast<int>(tabs.size()))));
            } else if (msg.type == "set_adblock_rules") {
                blocker.clear();
                blocker.setEnabled(msg.payload.get("enabled").asBool(true));
                const JsonValue::Array& doms = msg.payload.get("domains").asArray();
                for (size_t k = 0; k < doms.size(); ++k) {
                    blocker.addRule(doms[k].asString(), false);
                }
                const JsonValue::Array& excs = msg.payload.get("exceptions").asArray();
                for (size_t k = 0; k < excs.size(); ++k) {
                    blocker.addRule(excs[k].asString(), true);
                }
            } else if (msg.type == "tab_create") {
                MockTab t;
                t.id = msg.tabId;
                t.url = msg.payload.get("url").asString("");
                t.desktopUa = msg.payload.get("desktop_ua").asBool(false);
                t.isPrivate = msg.payload.get("private").asBool(false);
                t.zoom = msg.payload.get("zoom").asDouble(1.0);
                tabs[t.id] = t;
                activeTabId = t.id;
                if (!t.url.empty() && t.url != "about:speeddial") {
                    IpcMessage nav = IpcProtocol::makeNavigate(msg.seq, t.id, t.url);
                    lines.push_back(IpcProtocol::serializeLine(nav));
                }
            } else if (msg.type == "tab_switch") {
                activeTabId = msg.tabId;
                if (tabs.find(activeTabId) == tabs.end()) {
                    MockTab t;
                    t.id = activeTabId;
                    tabs[activeTabId] = t;
                }
            } else if (msg.type == "tab_close") {
                tabs.erase(msg.tabId);
            } else if (msg.type == "tab_discard") {
                tabs.erase(msg.tabId);
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeTabDiscarded(seq++, msg.tabId, "memory_governor")));
            } else if (msg.type == "navigate") {
                std::string url = msg.payload.get("url").asString("");
                MockTab& tab = tabs[msg.tabId];
                tab.id = msg.tabId;
                activeTabId = msg.tabId;

                std::string matched;
                if (blocker.shouldBlockUrl(url, &matched)) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeAdblockHit(seq++, msg.tabId, matched, url)));
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeTitleChanged(seq++, msg.tabId, "Bloqueado: " + matched)));
                    continue;
                }

                if (url.find("#download") != std::string::npos) {
                    char idBuf[32];
                    std::snprintf(idBuf, sizeof(idBuf), "dl-%d", dlCounter++);
                    MockDownload dl;
                    dl.id = idBuf;
                    dl.url = url;
                    dl.filename = DownloadUtil::sanitizeFilename("pacote_teste.txt", url);
                    std::string dir = DownloadUtil::defaultDownloadDir();
                    dl.targetPath = DownloadUtil::resolveUniquePath(dir, dl.filename);
                    dl.mimeType = DownloadUtil::inferMimeType(dl.filename);
                    dl.totalBytes = 256;
                    dl.receivedBytes = 128;
                    downloads[dl.id] = dl;

                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeDownloadRequested(seq++, msg.tabId, dl.id, dl.url,
                                                           dl.filename, dl.mimeType,
                                                           dl.totalBytes, dl.targetPath)));
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeDownloadProgress(seq++, dl.id, 128, dl.totalBytes, "downloading")));

                    std::string partPath = dl.targetPath + ".part";
                    std::FILE* fp = std::fopen(partPath.c_str(), "wb");
                    if (fp) {
                        const char* sample = "EstagiBrowser mock downloaded payload for E2E verification.\n";
                        std::fwrite(sample, 1, std::strlen(sample), fp);
                        std::fclose(fp);
                        std::rename(partPath.c_str(), dl.targetPath.c_str());
                        dl.receivedBytes = dl.totalBytes;
                        dl.completed = true;
                        downloads[dl.id] = dl;
                        client.sendLine(IpcProtocol::serializeLine(
                            IpcProtocol::makeDownloadFinished(seq++, dl.id, true,
                                                              dl.targetPath, dl.mimeType, "")));
                    } else {
                        client.sendLine(IpcProtocol::serializeLine(
                            IpcProtocol::makeDownloadFinished(seq++, dl.id, false,
                                                              dl.targetPath, dl.mimeType, "cannot open target")));
                    }
                    continue;
                }

                if (tab.histIndex + 1 < tab.history.size()) {
                    tab.history.resize(tab.histIndex + 1);
                }
                tab.history.push_back(url);
                tab.histIndex = tab.history.size() - 1;
                tab.url = url;
                std::string host = UrlResolver::extractHost(url);
                tab.title = host.empty() ? url : ("Pagina: " + host);

                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 0, true)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeUrlChanged(seq++, msg.tabId, url, true)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 45, true)));

                std::string secState = "neutral";
                std::string secDetail = "";
                if (url.find("#cert-error") != std::string::npos) {
                    secState = "cert_error";
                    secDetail = "Certificate authority invalid";
                } else if (url.compare(0, 8, "https://") == 0) {
                    secState = "secure";
                    secDetail = "TLS 1.3 (BoringSSL)";
                } else if (url.compare(0, 7, "http://") == 0) {
                    secState = "insecure";
                }
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeSecurityState(seq++, msg.tabId, secState, host, secDetail)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeTitleChanged(seq++, msg.tabId, tab.title)));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeNavState(seq++, msg.tabId,
                                              tab.histIndex > 0,
                                              tab.histIndex + 1 < tab.history.size())));
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));

                if (url.find("#focus-input") != std::string::npos) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeInputFocusChanged(seq++, msg.tabId, true, "text")));
                }
            } else if (msg.type == "back" || msg.type == "forward") {
                std::map<int64_t, MockTab>::iterator it = tabs.find(msg.tabId);
                if (it != tabs.end() && !it->second.history.empty()) {
                    MockTab& tab = it->second;
                    if (msg.type == "back" && tab.histIndex > 0) --tab.histIndex;
                    else if (msg.type == "forward" && tab.histIndex + 1 < tab.history.size()) ++tab.histIndex;
                    tab.url = tab.history[tab.histIndex];
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeUrlChanged(seq++, msg.tabId, tab.url, true)));
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeNavState(seq++, msg.tabId,
                                                  tab.histIndex > 0,
                                                  tab.histIndex + 1 < tab.history.size())));
                }
            } else if (msg.type == "reload") {
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
            } else if (msg.type == "stop") {
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeLoadProgress(seq++, msg.tabId, 100, false)));
            } else if (msg.type == "set_zoom") {
                tabs[msg.tabId].zoom = msg.payload.get("factor").asDouble(1.0);
            } else if (msg.type == "set_user_agent") {
                tabs[msg.tabId].desktopUa = msg.payload.get("desktop").asBool(false);
            } else if (msg.type == "find_in_page") {
                std::string q = msg.payload.get("query").asString("");
                client.sendLine(IpcProtocol::serializeLine(
                    IpcProtocol::makeFindResult(seq++, msg.tabId, q.empty() ? 0 : 1, q.empty() ? 0 : 3)));
            } else if (msg.type == "focus_state") {
                bool f = msg.payload.get("focused").asBool(false);
                if (!f) {
                    client.sendLine(IpcProtocol::serializeLine(
                        IpcProtocol::makeInputFocusChanged(seq++, msg.tabId, false, "none")));
                }
            } else if (msg.type == "download_action") {
                std::string did = msg.payload.get("download_id").asString("");
                std::string act = msg.payload.get("action").asString("");
                if (downloads.find(did) != downloads.end()) {
                    MockDownload& dl = downloads[did];
                    if (act == "cancel") {
                        dl.canceled = true;
                        client.sendLine(IpcProtocol::serializeLine(
                            IpcProtocol::makeDownloadFinished(seq++, did, false, dl.targetPath, dl.mimeType, "canceled")));
                    } else if (act == "pause") {
                        dl.paused = true;
                        client.sendLine(IpcProtocol::serializeLine(
                            IpcProtocol::makeDownloadProgress(seq++, did, dl.receivedBytes, dl.totalBytes, "paused")));
                    } else if (act == "resume") {
                        dl.paused = false;
                        client.sendLine(IpcProtocol::serializeLine(
                            IpcProtocol::makeDownloadProgress(seq++, did, dl.receivedBytes, dl.totalBytes, "downloading")));
                    }
                }
            }
        }
    }

    client.close();
    return 0;
}
