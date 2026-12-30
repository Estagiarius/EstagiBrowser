/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/StorageManager.hpp"

#include "TestAssert.hpp"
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
    TEST_CHECK(sm.open(dbPath, &err));
    TEST_CHECK(sm.isOpen());

    // 1. Default prefs from 05-modelo-dados-sqlite.sql
    TEST_CHECK(sm.getPref("search_engine") == "duckduckgo");
    TEST_CHECK(sm.getPrefInt("ram_hard_limit_mb", 0) == 680);
    TEST_CHECK(sm.getPrefInt("max_live_tabs", 0) == 3);
    TEST_CHECK(sm.getPrefBool("adblock_enabled", false) == true);

    // 2. Folders & bookmarks + Speed Dial pinning (RF07)
    int64_t devFolder = sm.createFolder("Desenvolvimento QNX");
    TEST_CHECK(devFolder > 1);
    int64_t bm1 = sm.addBookmark(devFolder, "Documentação BlackBerry", "https://developer.blackberry.com/", true);
    TEST_CHECK(bm1 > 0);
    TEST_CHECK(sm.isBookmarked("https://developer.blackberry.com/"));
    TEST_CHECK(sm.listPinnedBookmarks().size() == 1);
    TEST_CHECK(sm.listBookmarks(devFolder).size() == 1);

    // 3. History + private tab suppression + fast search (RF07, RF09)
    TEST_CHECK(sm.recordHistory("https://pt.wikipedia.org/wiki/BlackBerry_Q5", "BlackBerry Q5 - Wikipédia", false));
    TEST_CHECK(sm.recordHistory("https://pt.wikipedia.org/wiki/BlackBerry_Q5", "BlackBerry Q5 - Wikipédia", false));
    TEST_CHECK(sm.recordHistory("https://segredo.exemplo.com/privado", "Aba Privada", true)); // must NOT be recorded

    std::vector<HistoryEntry> hAll = sm.searchHistory("", 50);
    TEST_CHECK(hAll.size() == 1);
    TEST_CHECK(hAll[0].visitCount == 2);
    TEST_CHECK(sm.searchHistory("Wikipédia", 10).size() == 1);
    TEST_CHECK(sm.searchHistory("segredo", 10).empty());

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
    TEST_CHECK(sm.upsertDownload(dl));
    TEST_CHECK(sm.updateDownloadProgress("dl-100", 4096, 4096, "completed"));
    std::vector<DownloadItem> dls = sm.listDownloads(10);
    TEST_CHECK(dls.size() == 1);
    TEST_CHECK(dls[0].status == "completed");
    TEST_CHECK(dls[0].receivedBytes == 4096);

    // 5. Session save skips private tabs
    std::vector<TabRecord> tabs;
    TabRecord pub;
    pub.id = 1; pub.url = "https://duckduckgo.com/"; pub.title = "DDG"; pub.isPrivate = false;
    TabRecord priv;
    priv.id = 2; priv.url = "https://private.test/"; priv.title = "Priv"; priv.isPrivate = true;
    tabs.push_back(pub);
    tabs.push_back(priv);
    TEST_CHECK(sm.saveTabsSession(tabs, 1));
    std::vector<TabRecord> loaded;
    int64_t activeId = 0;
    TEST_CHECK(sm.loadTabsSession(loaded, activeId));
    TEST_CHECK(loaded.size() == 1);
    TEST_CHECK(loaded[0].url == "https://duckduckgo.com/");
    TEST_CHECK(activeId == 1);

    // 6. Selective clearing
    TEST_CHECK(sm.clearHistory());
    TEST_CHECK(sm.searchHistory("", 10).empty());
    TEST_CHECK(!sm.listBookmarks(devFolder).empty()); // bookmarks remain intact

    sm.close();
    std::remove(dbPath);
    std::remove((std::string(dbPath) + "-wal").c_str());
    std::remove((std::string(dbPath) + "-shm").c_str());

    std::cout << "test_storage_manager: PASS\n";
    return 0;
}
