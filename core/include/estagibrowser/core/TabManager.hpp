/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_TABMANAGER_HPP
#define ESTAGIBROWSER_CORE_TABMANAGER_HPP

#include <stdint.h>
#include <string>
#include <vector>

namespace estagibrowser {
namespace core {

struct TabRecord {
    int64_t id;
    std::string url;
    std::string title;
    std::string securityState; // "neutral", "secure", "insecure", "cert_error"
    bool isLoading;
    int progress;
    bool canGoBack;
    bool canGoForward;
    double zoomFactor;
    bool desktopUserAgent;
    bool isPrivate;
    bool isDiscarded;
    bool isPlayingMedia;
    bool hasActiveDownload;
    bool isSpeedDial;
    bool engineAlive;
    int scrollY;
    uint64_t lastActiveSeq;

    TabRecord()
        : id(0),
          securityState("neutral"),
          isLoading(false),
          progress(0),
          canGoBack(false),
          canGoForward(false),
          zoomFactor(1.0),
          desktopUserAgent(false),
          isPrivate(false),
          isDiscarded(false),
          isPlayingMedia(false),
          hasActiveDownload(false),
          isSpeedDial(true),
          engineAlive(false),
          scrollY(0),
          lastActiveSeq(0) {}
};

class TabManager {
public:
    TabManager();

    int64_t createTab(const std::string& url, bool isPrivate, bool desktopUa, double zoomFactor);
    bool closeTab(int64_t tabId);
    bool switchTo(int64_t tabId, bool* outNeedsEngineRestore = NULL);

    TabRecord* findTab(int64_t tabId);
    const TabRecord* findTab(int64_t tabId) const;
    TabRecord* activeTab();
    const TabRecord* activeTab() const;

    int64_t activeTabId() const { return activeTabId_; }
    size_t totalTabsCount() const { return tabs_.size(); }
    int liveTabsCount() const;
    const std::vector<TabRecord>& tabs() const { return tabs_; }

    bool markDiscarded(int64_t tabId);
    void markAllEngineDead();
    bool restoreTabRecord(const TabRecord& saved);

    // Returns eligible background live tab IDs sorted from least recently used to most recent.
    std::vector<int64_t> lruDiscardCandidates() const;

private:
    int64_t nextId_;
    uint64_t seqCounter_;
    int64_t activeTabId_;
    std::vector<TabRecord> tabs_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_TABMANAGER_HPP
