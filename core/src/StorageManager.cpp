/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/StorageManager.hpp"
#include "estagibrowser/core/SchemaSql.hpp"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sqlite3.h>

namespace estagibrowser {
namespace core {

namespace {

int64_t nowUnixSec() {
    return static_cast<int64_t>(std::time(NULL));
}

std::string colText(sqlite3_stmt* stmt, int col) {
    const unsigned char* txt = sqlite3_column_text(stmt, col);
    if (!txt) return "";
    int bytes = sqlite3_column_bytes(stmt, col);
    return std::string(reinterpret_cast<const char*>(txt), static_cast<size_t>(bytes));
}

std::string escapeLikePattern(const std::string& q) {
    std::string out;
    out.reserve(q.size() + 8);
    for (size_t i = 0; i < q.size(); ++i) {
        char c = q[i];
        if (c == '%' || c == '_' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

} // namespace

StorageManager::StorageManager() : db_(NULL) {}

StorageManager::~StorageManager() {
    close();
}

bool StorageManager::open(const std::string& dbPath, std::string* err) {
    close();
    int rc = sqlite3_open(dbPath.c_str(), &db_);
    if (rc != SQLITE_OK) {
        if (err) *err = db_ ? sqlite3_errmsg(db_) : "sqlite3_open failed";
        close();
        return false;
    }

    if (!execSql("PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=ON; PRAGMA cache_size=-2048;", err)) {
        close();
        return false;
    }

    if (!execSql(kSchemaSql, err)) {
        close();
        return false;
    }

    return true;
}

void StorageManager::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = NULL;
    }
}

bool StorageManager::execSql(const std::string& sql, std::string* err) {
    if (!db_) return false;
    char* errmsg = NULL;
    int rc = sqlite3_exec(db_, sql.c_str(), NULL, NULL, &errmsg);
    if (rc != SQLITE_OK) {
        if (err) *err = errmsg ? errmsg : "sqlite3_exec failed";
        if (errmsg) sqlite3_free(errmsg);
        return false;
    }
    return true;
}

std::vector<BookmarkFolder> StorageManager::listFolders() const {
    std::vector<BookmarkFolder> out;
    if (!db_) return out;

    const char* sql = "SELECT id, COALESCE(parent_id, 0), name, sort_order FROM bookmark_folders ORDER BY sort_order ASC, id ASC;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        BookmarkFolder f;
        f.id = sqlite3_column_int64(stmt, 0);
        f.parentId = sqlite3_column_int64(stmt, 1);
        f.name = colText(stmt, 2);
        f.sortOrder = sqlite3_column_int(stmt, 3);
        out.push_back(f);
    }
    sqlite3_finalize(stmt);
    return out;
}

int64_t StorageManager::createFolder(const std::string& name, int64_t parentId) {
    if (!db_ || name.empty()) return 0;
    const char* sql = "INSERT INTO bookmark_folders(parent_id, name, sort_order, created_at) VALUES (?, ?, 0, ?);";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    if (parentId > 0) sqlite3_bind_int64(stmt, 1, parentId);
    else sqlite3_bind_null(stmt, 1);
    sqlite3_bind_text(stmt, 2, name.c_str(), static_cast<int>(name.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, nowUnixSec());
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(db_);
}

bool StorageManager::deleteFolder(int64_t folderId) {
    if (!db_ || folderId <= 1) return false;
    const char* sql = "DELETE FROM bookmark_folders WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, folderId);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

std::vector<BookmarkItem> StorageManager::listBookmarks(int64_t folderId) const {
    std::vector<BookmarkItem> out;
    if (!db_) return out;

    const char* sqlAll = "SELECT id, folder_id, title, url, is_pinned, sort_order FROM bookmarks ORDER BY sort_order ASC, id DESC;";
    const char* sqlFld = "SELECT id, folder_id, title, url, is_pinned, sort_order FROM bookmarks WHERE folder_id = ? ORDER BY sort_order ASC, id DESC;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, folderId > 0 ? sqlFld : sqlAll, -1, &stmt, NULL) != SQLITE_OK) return out;
    if (folderId > 0) sqlite3_bind_int64(stmt, 1, folderId);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        BookmarkItem b;
        b.id = sqlite3_column_int64(stmt, 0);
        b.folderId = sqlite3_column_int64(stmt, 1);
        b.title = colText(stmt, 2);
        b.url = colText(stmt, 3);
        b.isPinned = sqlite3_column_int(stmt, 4) != 0;
        b.sortOrder = sqlite3_column_int(stmt, 5);
        out.push_back(b);
    }
    sqlite3_finalize(stmt);
    return out;
}

std::vector<BookmarkItem> StorageManager::listPinnedBookmarks() const {
    std::vector<BookmarkItem> out;
    if (!db_) return out;

    const char* sql = "SELECT id, folder_id, title, url, is_pinned, sort_order FROM bookmarks WHERE is_pinned = 1 ORDER BY sort_order ASC, id ASC LIMIT 9;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        BookmarkItem b;
        b.id = sqlite3_column_int64(stmt, 0);
        b.folderId = sqlite3_column_int64(stmt, 1);
        b.title = colText(stmt, 2);
        b.url = colText(stmt, 3);
        b.isPinned = sqlite3_column_int(stmt, 4) != 0;
        b.sortOrder = sqlite3_column_int(stmt, 5);
        out.push_back(b);
    }
    sqlite3_finalize(stmt);
    return out;
}

int64_t StorageManager::addBookmark(int64_t folderId, const std::string& title, const std::string& url, bool isPinned) {
    if (!db_ || url.empty()) return 0;
    int64_t targetFolder = folderId > 0 ? folderId : 1;
    std::string effectiveTitle = title.empty() ? url : title;

    const char* sql = "INSERT INTO bookmarks(folder_id, title, url, is_pinned, sort_order, created_at) VALUES (?, ?, ?, ?, 0, ?);";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_int64(stmt, 1, targetFolder);
    sqlite3_bind_text(stmt, 2, effectiveTitle.c_str(), static_cast<int>(effectiveTitle.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, url.c_str(), static_cast<int>(url.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 4, isPinned ? 1 : 0);
    sqlite3_bind_int64(stmt, 5, nowUnixSec());
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(db_);
}

bool StorageManager::setBookmarkPinned(int64_t bookmarkId, bool isPinned) {
    if (!db_ || bookmarkId <= 0) return false;
    const char* sql = "UPDATE bookmarks SET is_pinned = ? WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int(stmt, 1, isPinned ? 1 : 0);
    sqlite3_bind_int64(stmt, 2, bookmarkId);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool StorageManager::deleteBookmark(int64_t bookmarkId) {
    if (!db_ || bookmarkId <= 0) return false;
    const char* sql = "DELETE FROM bookmarks WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, bookmarkId);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool StorageManager::isBookmarked(const std::string& url) const {
    if (!db_ || url.empty()) return false;
    const char* sql = "SELECT 1 FROM bookmarks WHERE url = ? LIMIT 1;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, url.c_str(), static_cast<int>(url.size()), SQLITE_TRANSIENT);
    bool found = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);
    return found;
}

bool StorageManager::recordHistory(const std::string& url, const std::string& title, bool isPrivate) {
    if (isPrivate) return true;
    if (!db_ || url.empty() || url == "about:blank" || url == "about:speeddial") return false;

    int64_t now = nowUnixSec();
    const char* updSql =
        "UPDATE history SET "
        "title = CASE WHEN length(?) > 0 THEN ? ELSE title END, "
        "visit_count = visit_count + 1, "
        "last_visited = ? "
        "WHERE url = ?;";
    sqlite3_stmt* updStmt = NULL;
    if (sqlite3_prepare_v2(db_, updSql, -1, &updStmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(updStmt, 1, title.c_str(), static_cast<int>(title.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(updStmt, 2, title.c_str(), static_cast<int>(title.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(updStmt, 3, now);
    sqlite3_bind_text(updStmt, 4, url.c_str(), static_cast<int>(url.size()), SQLITE_TRANSIENT);
    int rc = sqlite3_step(updStmt);
    sqlite3_finalize(updStmt);
    if (rc != SQLITE_DONE) return false;

    if (sqlite3_changes(db_) > 0) return true;

    const char* insSql = "INSERT INTO history(url, title, visit_count, last_visited) VALUES (?, ?, 1, ?);";
    sqlite3_stmt* insStmt = NULL;
    if (sqlite3_prepare_v2(db_, insSql, -1, &insStmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(insStmt, 1, url.c_str(), static_cast<int>(url.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 2, title.c_str(), static_cast<int>(title.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(insStmt, 3, now);
    rc = sqlite3_step(insStmt);
    sqlite3_finalize(insStmt);
    return rc == SQLITE_DONE;
}

std::vector<HistoryEntry> StorageManager::searchHistory(const std::string& query, int limit) const {
    std::vector<HistoryEntry> out;
    if (!db_) return out;
    if (limit <= 0) limit = 50;

    const char* sqlAll = "SELECT id, url, title, visit_count, last_visited FROM history ORDER BY last_visited DESC, id DESC LIMIT ?;";
    const char* sqlSearch = "SELECT id, url, title, visit_count, last_visited FROM history WHERE url LIKE ? ESCAPE '\\' OR title LIKE ? ESCAPE '\\' ORDER BY visit_count DESC, last_visited DESC LIMIT ?;";

    sqlite3_stmt* stmt = NULL;
    if (query.empty()) {
        if (sqlite3_prepare_v2(db_, sqlAll, -1, &stmt, NULL) != SQLITE_OK) return out;
        sqlite3_bind_int(stmt, 1, limit);
    } else {
        if (sqlite3_prepare_v2(db_, sqlSearch, -1, &stmt, NULL) != SQLITE_OK) return out;
        std::string likePat = "%" + escapeLikePattern(query) + "%";
        sqlite3_bind_text(stmt, 1, likePat.c_str(), static_cast<int>(likePat.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, likePat.c_str(), static_cast<int>(likePat.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 3, limit);
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        HistoryEntry h;
        h.id = sqlite3_column_int64(stmt, 0);
        h.url = colText(stmt, 1);
        h.title = colText(stmt, 2);
        h.visitCount = sqlite3_column_int(stmt, 3);
        h.lastVisited = sqlite3_column_int64(stmt, 4);
        out.push_back(h);
    }
    sqlite3_finalize(stmt);
    return out;
}

bool StorageManager::deleteHistoryItem(int64_t id) {
    if (!db_ || id <= 0) return false;
    const char* sql = "DELETE FROM history WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool StorageManager::clearHistory() {
    return execSql("DELETE FROM history;");
}

bool StorageManager::upsertDownload(const DownloadItem& item) {
    if (!db_ || item.id.empty()) return false;
    int64_t now = nowUnixSec();
    int64_t created = item.createdAt > 0 ? item.createdAt : now;
    int64_t updated = item.updatedAt > 0 ? item.updatedAt : now;

    const char* updSql =
        "UPDATE downloads SET "
        "target_path = ?, mime_type = ?, total_bytes = ?, received_bytes = ?, "
        "status = ?, error_message = ?, updated_at = ? "
        "WHERE id = ?;";
    sqlite3_stmt* updStmt = NULL;
    if (sqlite3_prepare_v2(db_, updSql, -1, &updStmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(updStmt, 1, item.targetPath.c_str(), static_cast<int>(item.targetPath.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(updStmt, 2, item.mimeType.c_str(), static_cast<int>(item.mimeType.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(updStmt, 3, item.totalBytes);
    sqlite3_bind_int64(updStmt, 4, item.receivedBytes);
    sqlite3_bind_text(updStmt, 5, item.status.c_str(), static_cast<int>(item.status.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(updStmt, 6, item.errorMessage.c_str(), static_cast<int>(item.errorMessage.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(updStmt, 7, updated);
    sqlite3_bind_text(updStmt, 8, item.id.c_str(), static_cast<int>(item.id.size()), SQLITE_TRANSIENT);
    int rc = sqlite3_step(updStmt);
    sqlite3_finalize(updStmt);
    if (rc != SQLITE_DONE) return false;

    if (sqlite3_changes(db_) > 0) return true;

    const char* insSql =
        "INSERT INTO downloads(id, url, filename, target_path, mime_type, total_bytes, received_bytes, status, error_message, created_at, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* insStmt = NULL;
    if (sqlite3_prepare_v2(db_, insSql, -1, &insStmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(insStmt, 1, item.id.c_str(), static_cast<int>(item.id.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 2, item.url.c_str(), static_cast<int>(item.url.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 3, item.filename.c_str(), static_cast<int>(item.filename.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 4, item.targetPath.c_str(), static_cast<int>(item.targetPath.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 5, item.mimeType.c_str(), static_cast<int>(item.mimeType.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(insStmt, 6, item.totalBytes);
    sqlite3_bind_int64(insStmt, 7, item.receivedBytes);
    sqlite3_bind_text(insStmt, 8, item.status.c_str(), static_cast<int>(item.status.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(insStmt, 9, item.errorMessage.c_str(), static_cast<int>(item.errorMessage.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(insStmt, 10, created);
    sqlite3_bind_int64(insStmt, 11, updated);
    rc = sqlite3_step(insStmt);
    sqlite3_finalize(insStmt);
    return rc == SQLITE_DONE;
}

bool StorageManager::updateDownloadProgress(const std::string& id, int64_t receivedBytes, int64_t totalBytes,
                                            const std::string& status, const std::string& errorMsg) {
    if (!db_ || id.empty()) return false;
    const char* sql =
        "UPDATE downloads SET received_bytes = ?, total_bytes = CASE WHEN ? > 0 THEN ? ELSE total_bytes END, "
        "status = ?, error_message = ?, updated_at = ? WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, receivedBytes);
    sqlite3_bind_int64(stmt, 2, totalBytes);
    sqlite3_bind_int64(stmt, 3, totalBytes);
    sqlite3_bind_text(stmt, 4, status.c_str(), static_cast<int>(status.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, errorMsg.c_str(), static_cast<int>(errorMsg.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 6, nowUnixSec());
    sqlite3_bind_text(stmt, 7, id.c_str(), static_cast<int>(id.size()), SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

std::vector<DownloadItem> StorageManager::listDownloads(int limit) const {
    std::vector<DownloadItem> out;
    if (!db_) return out;
    if (limit <= 0) limit = 100;

    const char* sql =
        "SELECT id, url, filename, target_path, mime_type, total_bytes, received_bytes, status, error_message, created_at, updated_at "
        "FROM downloads ORDER BY updated_at DESC LIMIT ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return out;
    sqlite3_bind_int(stmt, 1, limit);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        DownloadItem d;
        d.id = colText(stmt, 0);
        d.url = colText(stmt, 1);
        d.filename = colText(stmt, 2);
        d.targetPath = colText(stmt, 3);
        d.mimeType = colText(stmt, 4);
        d.totalBytes = sqlite3_column_int64(stmt, 5);
        d.receivedBytes = sqlite3_column_int64(stmt, 6);
        d.status = colText(stmt, 7);
        d.errorMessage = colText(stmt, 8);
        d.createdAt = sqlite3_column_int64(stmt, 9);
        d.updatedAt = sqlite3_column_int64(stmt, 10);
        out.push_back(d);
    }
    sqlite3_finalize(stmt);
    return out;
}

bool StorageManager::deleteDownload(const std::string& id) {
    if (!db_ || id.empty()) return false;
    const char* sql = "DELETE FROM downloads WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, id.c_str(), static_cast<int>(id.size()), SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

bool StorageManager::clearDownloadsHistory() {
    return execSql("DELETE FROM downloads;");
}

bool StorageManager::saveTabsSession(const std::vector<TabRecord>& tabs, int64_t activeTabId) {
    if (!db_) return false;
    if (!execSql("BEGIN IMMEDIATE;")) return false;
    if (!execSql("DELETE FROM tabs_session;")) {
        execSql("ROLLBACK;");
        return false;
    }

    const char* sql =
        "INSERT INTO tabs_session(id, url, title, desktop_ua, zoom_factor, is_active, sort_order, updated_at) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?);";
    int64_t now = nowUnixSec();
    int order = 0;
    for (size_t i = 0; i < tabs.size(); ++i) {
        if (tabs[i].isPrivate) continue;
        sqlite3_stmt* stmt = NULL;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) {
            execSql("ROLLBACK;");
            return false;
        }
        sqlite3_bind_int64(stmt, 1, tabs[i].id);
        sqlite3_bind_text(stmt, 2, tabs[i].url.c_str(), static_cast<int>(tabs[i].url.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, tabs[i].title.c_str(), static_cast<int>(tabs[i].title.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 4, tabs[i].desktopUserAgent ? 1 : 0);
        sqlite3_bind_double(stmt, 5, tabs[i].zoomFactor);
        sqlite3_bind_int(stmt, 6, tabs[i].id == activeTabId ? 1 : 0);
        sqlite3_bind_int(stmt, 7, order++);
        sqlite3_bind_int64(stmt, 8, now);
        int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
            execSql("ROLLBACK;");
            return false;
        }
    }
    return execSql("COMMIT;");
}

bool StorageManager::loadTabsSession(std::vector<TabRecord>& outTabs, int64_t& outActiveTabId) const {
    outTabs.clear();
    outActiveTabId = 0;
    if (!db_) return false;

    const char* sql =
        "SELECT id, url, title, desktop_ua, zoom_factor, is_active "
        "FROM tabs_session ORDER BY sort_order ASC, id ASC;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        TabRecord t;
        t.id = sqlite3_column_int64(stmt, 0);
        t.url = colText(stmt, 1);
        t.title = colText(stmt, 2);
        t.desktopUserAgent = sqlite3_column_int(stmt, 3) != 0;
        t.zoomFactor = sqlite3_column_double(stmt, 4);
        if (t.zoomFactor < 0.25) t.zoomFactor = 1.0;
        t.isPrivate = false;
        t.isSpeedDial = t.url.empty() || t.url == "about:speeddial";
        t.isDiscarded = !t.isSpeedDial;
        if (sqlite3_column_int(stmt, 5) != 0) {
            outActiveTabId = t.id;
        }
        outTabs.push_back(t);
    }
    sqlite3_finalize(stmt);
    return true;
}

bool StorageManager::clearTabsSession() {
    return execSql("DELETE FROM tabs_session;");
}

std::vector<CustomAdblockRule> StorageManager::listCustomAdblockRules() const {
    std::vector<CustomAdblockRule> out;
    if (!db_) return out;

    const char* sql = "SELECT id, pattern, is_exception, enabled FROM adblock_rules ORDER BY id DESC;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return out;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        CustomAdblockRule r;
        r.id = sqlite3_column_int64(stmt, 0);
        r.pattern = colText(stmt, 1);
        r.isException = sqlite3_column_int(stmt, 2) != 0;
        r.enabled = sqlite3_column_int(stmt, 3) != 0;
        out.push_back(r);
    }
    sqlite3_finalize(stmt);
    return out;
}

int64_t StorageManager::addCustomAdblockRule(const std::string& pattern, bool isException) {
    if (!db_ || pattern.empty()) return 0;
    const char* sql =
        "INSERT OR REPLACE INTO adblock_rules(pattern, is_exception, enabled, created_at) VALUES (?, ?, 1, ?);";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return 0;
    sqlite3_bind_text(stmt, 1, pattern.c_str(), static_cast<int>(pattern.size()), SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, isException ? 1 : 0);
    sqlite3_bind_int64(stmt, 3, nowUnixSec());
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) return 0;
    return sqlite3_last_insert_rowid(db_);
}

bool StorageManager::deleteCustomAdblockRule(int64_t id) {
    if (!db_ || id <= 0) return false;
    const char* sql = "DELETE FROM adblock_rules WHERE id = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_int64(stmt, 1, id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

std::string StorageManager::getPref(const std::string& key, const std::string& defaultVal) const {
    if (!db_ || key.empty()) return defaultVal;
    const char* sql = "SELECT value FROM preferences WHERE key = ?;";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return defaultVal;
    sqlite3_bind_text(stmt, 1, key.c_str(), static_cast<int>(key.size()), SQLITE_TRANSIENT);
    std::string val = defaultVal;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        val = colText(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return val;
}

bool StorageManager::setPref(const std::string& key, const std::string& value) {
    if (!db_ || key.empty()) return false;
    const char* sql = "INSERT OR REPLACE INTO preferences(key, value) VALUES (?, ?);";
    sqlite3_stmt* stmt = NULL;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, NULL) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, key.c_str(), static_cast<int>(key.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

int StorageManager::getPrefInt(const std::string& key, int defaultVal) const {
    std::string raw = getPref(key, "");
    if (raw.empty()) return defaultVal;
    char* endptr = NULL;
    long parsed = std::strtol(raw.c_str(), &endptr, 10);
    if (endptr == raw.c_str()) return defaultVal;
    return static_cast<int>(parsed);
}

bool StorageManager::getPrefBool(const std::string& key, bool defaultVal) const {
    std::string raw = getPref(key, "");
    if (raw.empty()) return defaultVal;
    return raw == "1" || raw == "true" || raw == "TRUE";
}

} // namespace core
} // namespace estagibrowser
