/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/StorageManager.hpp"

#include <cassert>
#include <cstdio>
#include <iostream>
#include <unistd.h>

using namespace estagibrowser::core;

int main() {
    char dbPath[128];
    std::snprintf(dbPath, sizeof(dbPath), "/tmp/eb_storage_test_%ld.db", static_cast<long>(::getpid()));
    std::remove(dbPath);

    StorageManager sm;
    std::string err;
    assert(sm.open(dbPath, &err));
    assert(sm.isOpen());

    // 1. Default prefs from 05-modelo-dados-sqlite.sql
    assert(sm.getPref("search_engine") == "duckduckgo");
    assert(sm.getPrefInt("ram_hard_limit_mb", 0) == 680);
    assert(sm.getPrefInt("max_live_tabs", 0) == 3);
    assert(sm.getPrefBool("adblock_enabled", false) == true);

    // 2. Folders & bookmarks + Speed Dial pinning (RF07)
    int64_t devFolder = sm.createFolder("Desenvolvimento QNX");
    assert(devFolder > 1);
    int64_t bm1 = sm.addBookmark(devFolder, "Documentação BlackBerry", "https://developer.blackberry.com/", true);
    assert(bm1 > 0);
    assert(sm.isBookmarked("https://developer.blackberry.com/"));
    assert(sm.listPinnedBookmarks().size() == 1);
    assert(sm.listBookmarks(devFolder).size() == 1);

    // 3. History + private tab suppression + fast search (RF07, RF09)
    assert(sm.recordHistory("https://pt.wikipedia.org/wiki/BlackBerry_Q5", "BlackBerry Q5 - Wikipédia", false));
    assert(sm.recordHistory("https://pt.wikipedia.org/wiki/BlackBerry_Q5", "BlackBerry Q5 - Wikipédia", false));
    assert(sm.recordHistory("https://segredo.exemplo.com/privado", "Aba Privada", true)); // must NOT be recorded

    std::vector<HistoryEntry> hAll = sm.searchHistory("", 50);
    assert(hAll.size() == 1);
    assert(hAll[0].visitCount == 2);
    assert(sm.searchHistory("Wikipédia", 10).size() == 1);
    assert(sm.searchHistory("segredo", 10).empty());

    // 4. Downloads persistence (RF08)
    DownloadItem dl;
    dl.id = "dl-100";
    dl.url = "https://example.org/manual.pdf";
    dl.filename = "manual.pdf";
    dl.targetPath = "/accounts/1000/shared/downloads/manual.pdf";
    dl.mimeType = "application/pdf";
    dl.totalBytes = 4096;
    dl.receivedBytes = 1024;
    dl.status = "downloading";
    assert(sm.upsertDownload(dl));
    assert(sm.updateDownloadProgress("dl-100", 4096, 4096, "completed"));
    std::vector<DownloadItem> dls = sm.listDownloads(10);
    assert(dls.size() == 1);
    assert(dls[0].status == "completed");
    assert(dls[0].receivedBytes == 4096);

    // 5. Session save skips private tabs
    std::vector<TabRecord> tabs;
    TabRecord pub;
    pub.id = 1; pub.url = "https://duckduckgo.com/"; pub.title = "DDG"; pub.isPrivate = false;
    TabRecord priv;
    priv.id = 2; priv.url = "https://private.test/"; priv.title = "Priv"; priv.isPrivate = true;
    tabs.push_back(pub);
    tabs.push_back(priv);
    assert(sm.saveTabsSession(tabs, 1));
    std::vector<TabRecord> loaded;
    int64_t activeId = 0;
    assert(sm.loadTabsSession(loaded, activeId));
    assert(loaded.size() == 1);
    assert(loaded[0].url == "https://duckduckgo.com/");
    assert(activeId == 1);

    // 6. Selective clearing
    assert(sm.clearHistory());
    assert(sm.searchHistory("", 10).empty());
    assert(!sm.listBookmarks(devFolder).empty()); // bookmarks remain intact

    sm.close();
    std::remove(dbPath);
    std::remove((std::string(dbPath) + "-wal").c_str());
    std::remove((std::string(dbPath) + "-shm").c_str());

    std::cout << "test_storage_manager: PASS\n";
    return 0;
}
