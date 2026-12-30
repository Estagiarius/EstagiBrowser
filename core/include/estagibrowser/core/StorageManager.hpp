/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_STORAGEMANAGER_HPP
#define ESTAGIBROWSER_CORE_STORAGEMANAGER_HPP

#include "estagibrowser/core/TabManager.hpp"

#include <stdint.h>
#include <string>
#include <vector>

struct sqlite3;

namespace estagibrowser {
namespace core {

struct BookmarkFolder {
    int64_t id;
    int64_t parentId;
    std::string name;
    int sortOrder;

    BookmarkFolder() : id(0), parentId(0), sortOrder(0) {}
};

struct BookmarkItem {
    int64_t id;
    int64_t folderId;
    std::string title;
    std::string url;
    bool isPinned;
    int sortOrder;

    BookmarkItem() : id(0), folderId(1), isPinned(false), sortOrder(0) {}
};

struct HistoryEntry {
    int64_t id;
    std::string url;
    std::string title;
    int visitCount;
    int64_t lastVisited;

    HistoryEntry() : id(0), visitCount(1), lastVisited(0) {}
};

struct DownloadItem {
    std::string id;
    std::string url;
    std::string filename;
    std::string targetPath;
    std::string mimeType;
    int64_t totalBytes;
    int64_t receivedBytes;
    std::string status; // "queued", "downloading", "paused", "completed", "failed", "canceled"
    std::string errorMessage;
    int64_t createdAt;
    int64_t updatedAt;

    DownloadItem()
        : mimeType("application/octet-stream"),
          totalBytes(0),
          receivedBytes(0),
          status("queued"),
          createdAt(0),
          updatedAt(0) {}
};

struct CustomAdblockRule {
    int64_t id;
    std::string pattern;
    bool isException;
    bool enabled;

    CustomAdblockRule() : id(0), isException(false), enabled(true) {}
};

class StorageManager {
public:
    StorageManager();
    ~StorageManager();

    bool open(const std::string& dbPath, std::string* err = NULL);
    void close();
    bool isOpen() const { return db_ != NULL; }

    // Bookmark folders & bookmarks (RF07)
    std::vector<BookmarkFolder> listFolders() const;
    int64_t createFolder(const std::string& name, int64_t parentId = 0);
    bool deleteFolder(int64_t folderId);

    std::vector<BookmarkItem> listBookmarks(int64_t folderId = 0) const;
    std::vector<BookmarkItem> listPinnedBookmarks() const;
    int64_t addBookmark(int64_t folderId, const std::string& title, const std::string& url, bool isPinned = false);
    bool setBookmarkPinned(int64_t bookmarkId, bool isPinned);
    bool deleteBookmark(int64_t bookmarkId);
    bool isBookmarked(const std::string& url) const;

    // History (RF07, RF09)
    bool recordHistory(const std::string& url, const std::string& title, bool isPrivate);
    std::vector<HistoryEntry> searchHistory(const std::string& query, int limit = 100) const;
    bool deleteHistoryItem(int64_t id);
    bool clearHistory();

    // Downloads (RF08)
    bool upsertDownload(const DownloadItem& item);
    bool updateDownloadProgress(const std::string& id, int64_t receivedBytes, int64_t totalBytes,
                                const std::string& status, const std::string& errorMsg = "");
    std::vector<DownloadItem> listDownloads(int limit = 100) const;
    bool deleteDownload(const std::string& id);
    bool clearDownloadsHistory();

    // Session tabs (RF04, RNF07)
    bool saveTabsSession(const std::vector<TabRecord>& tabs, int64_t activeTabId);
    bool loadTabsSession(std::vector<TabRecord>& outTabs, int64_t& outActiveTabId) const;
    bool clearTabsSession();

    // Custom AdBlock rules (RF10)
    std::vector<CustomAdblockRule> listCustomAdblockRules() const;
    int64_t addCustomAdblockRule(const std::string& pattern, bool isException);
    bool deleteCustomAdblockRule(int64_t id);

    // Preferences
    std::string getPref(const std::string& key, const std::string& defaultVal = "") const;
    bool setPref(const std::string& key, const std::string& value);
    int getPrefInt(const std::string& key, int defaultVal) const;
    bool getPrefBool(const std::string& key, bool defaultVal) const;

private:
    StorageManager(const StorageManager&);
    StorageManager& operator=(const StorageManager&);

    bool execSql(const std::string& sql, std::string* err = NULL);

    sqlite3* db_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_STORAGEMANAGER_HPP
