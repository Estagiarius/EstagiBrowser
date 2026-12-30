/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/TabManager.hpp"

#include <algorithm>
#include <stddef.h>

namespace estagibrowser {
namespace core {

namespace {

struct LruEntry {
    int64_t id;
    uint64_t seq;
};

bool compareLru(const LruEntry& a, const LruEntry& b) {
    return a.seq < b.seq;
}

} // namespace

TabManager::TabManager()
    : nextId_(1), seqCounter_(1), activeTabId_(0) {}

int64_t TabManager::createTab(const std::string& url, bool isPrivate, bool desktopUa, double zoomFactor) {
    TabRecord rec;
    rec.id = nextId_++;
    rec.url = url;
    rec.isSpeedDial = url.empty() || url == "about:speeddial";
    rec.title = rec.isSpeedDial ? "Speed Dial" : url;
    rec.isPrivate = isPrivate;
    rec.desktopUserAgent = desktopUa;
    rec.zoomFactor = zoomFactor > 0.25 ? zoomFactor : 1.0;
    rec.lastActiveSeq = seqCounter_++;
    tabs_.push_back(rec);
    activeTabId_ = rec.id;
    return rec.id;
}

bool TabManager::closeTab(int64_t tabId) {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i].id == tabId) {
            tabs_.erase(tabs_.begin() + static_cast<ptrdiff_t>(i));
            if (activeTabId_ == tabId) {
                if (!tabs_.empty()) {
                    size_t nextIdx = (i < tabs_.size()) ? i : (tabs_.size() - 1);
                    activeTabId_ = tabs_[nextIdx].id;
                    tabs_[nextIdx].lastActiveSeq = seqCounter_++;
                } else {
                    activeTabId_ = 0;
                }
            }
            return true;
        }
    }
    return false;
}

bool TabManager::switchTo(int64_t tabId, bool* outNeedsEngineRestore) {
    TabRecord* tab = findTab(tabId);
    if (!tab) return false;
    activeTabId_ = tabId;
    tab->lastActiveSeq = seqCounter_++;
    bool needsRestore = false;
    if (tab->isDiscarded && !tab->isSpeedDial) {
        tab->isDiscarded = false;
        needsRestore = true;
    }
    if (outNeedsEngineRestore) {
        *outNeedsEngineRestore = needsRestore;
    }
    return true;
}

TabRecord* TabManager::findTab(int64_t tabId) {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i].id == tabId) return &tabs_[i];
    }
    return NULL;
}

const TabRecord* TabManager::findTab(int64_t tabId) const {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i].id == tabId) return &tabs_[i];
    }
    return NULL;
}

TabRecord* TabManager::activeTab() {
    return findTab(activeTabId_);
}

const TabRecord* TabManager::activeTab() const {
    return findTab(activeTabId_);
}

int TabManager::liveTabsCount() const {
    int count = 0;
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (!tabs_[i].isDiscarded && !tabs_[i].isSpeedDial) {
            ++count;
        }
    }
    return count;
}

bool TabManager::markDiscarded(int64_t tabId) {
    TabRecord* tab = findTab(tabId);
    if (!tab) return false;
    if (tab->isSpeedDial) return false;
    tab->isDiscarded = true;
    tab->engineAlive = false;
    tab->isLoading = false;
    tab->progress = 0;
    return true;
}

void TabManager::markAllEngineDead() {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        tabs_[i].engineAlive = false;
        tabs_[i].isLoading = false;
    }
}

bool TabManager::restoreTabRecord(const TabRecord& saved) {
    if (saved.id <= 0) return false;
    TabRecord copy = saved;
    if (copy.id >= nextId_) {
        nextId_ = copy.id + 1;
    }
    copy.lastActiveSeq = seqCounter_++;
    tabs_.push_back(copy);
    if (activeTabId_ == 0) {
        activeTabId_ = copy.id;
    }
    return true;
}

std::vector<int64_t> TabManager::lruDiscardCandidates() const {
    std::vector<LruEntry> entries;
    for (size_t i = 0; i < tabs_.size(); ++i) {
        const TabRecord& t = tabs_[i];
        if (t.id == activeTabId_) continue;
        if (t.isDiscarded || t.isSpeedDial) continue;
        if (t.isPlayingMedia || t.hasActiveDownload) continue;
        LruEntry e;
        e.id = t.id;
        e.seq = t.lastActiveSeq;
        entries.push_back(e);
    }
    std::sort(entries.begin(), entries.end(), compareLru);
    std::vector<int64_t> result;
    result.reserve(entries.size());
    for (size_t i = 0; i < entries.size(); ++i) {
        result.push_back(entries[i].id);
    }
    return result;
}

} // namespace core
} // namespace estagibrowser
