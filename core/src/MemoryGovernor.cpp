/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/MemoryGovernor.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <cstring>

#ifdef __QNXNTO__
#include <devctl.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/procfs.h>
#include <unistd.h>
#endif

namespace estagibrowser {
namespace core {

MemoryGovernor::MemoryGovernor() {}

void MemoryGovernor::setConfig(const RamPolicyConfig& cfg) {
    cfg_ = cfg;
    if (cfg_.hardLimitMb < 450) cfg_.hardLimitMb = 450;
    if (cfg_.hardLimitMb > 850) cfg_.hardLimitMb = 850;
    if (cfg_.maxLiveTabs < 2) cfg_.maxLiveTabs = 2;
    if (cfg_.maxLiveTabs > 5) cfg_.maxLiveTabs = 5;
}

void MemoryGovernor::setHardLimitMb(int hardLimitMb) {
    if (hardLimitMb < 450) hardLimitMb = 450;
    if (hardLimitMb > 850) hardLimitMb = 850;
    cfg_.hardLimitMb = hardLimitMb;
    cfg_.softLimitMb = hardLimitMb - 120;
    if (cfg_.softLimitMb < 360) cfg_.softLimitMb = 360;
    cfg_.hysteresisTargetMb = hardLimitMb - 160;
    if (cfg_.hysteresisTargetMb < 320) cfg_.hysteresisTargetMb = 320;
    cfg_.emergencyLimitMb = hardLimitMb + 80;
    if (cfg_.emergencyLimitMb > 930) cfg_.emergencyLimitMb = 930;
}

void MemoryGovernor::setMaxLiveTabs(int maxLiveTabs) {
    if (maxLiveTabs < 2) maxLiveTabs = 2;
    if (maxLiveTabs > 5) maxLiveTabs = 5;
    cfg_.maxLiveTabs = maxLiveTabs;
}

MemoryDecision MemoryGovernor::evaluate(int64_t uiRssKb, int64_t engineRssKb, const TabManager& tabs) const {
    MemoryDecision dec;
    int64_t totalKb = (uiRssKb > 0 ? uiRssKb : 0) + (engineRssKb > 0 ? engineRssKb : 0);
    dec.combinedMb = static_cast<int>((totalKb + 1023) / 1024);

    std::vector<int64_t> lru = tabs.lruDiscardCandidates();
    int liveCount = tabs.liveTabsCount();

    if (dec.combinedMb >= cfg_.emergencyLimitMb) {
        dec.action = MemActionEmergencyDiscardAll;
        dec.trimModerate = true;
        dec.trimCritical = true;
        dec.tabsToDiscard = lru;
        return dec;
    }

    if (dec.combinedMb >= cfg_.hardLimitMb) {
        dec.trimModerate = true;
        int projectedMb = dec.combinedMb;
        for (size_t i = 0; i < lru.size(); ++i) {
            dec.tabsToDiscard.push_back(lru[i]);
            projectedMb -= cfg_.estimatedTabMb;
            --liveCount;
            if (projectedMb <= cfg_.hysteresisTargetMb && liveCount <= cfg_.maxLiveTabs) {
                break;
            }
        }
        if (!dec.tabsToDiscard.empty()) {
            dec.action = MemActionDiscardTabs;
        } else {
            dec.action = MemActionTrimModerate;
        }
        return dec;
    }

    if (liveCount > cfg_.maxLiveTabs && !lru.empty()) {
        int excess = liveCount - cfg_.maxLiveTabs;
        for (size_t i = 0; i < lru.size() && static_cast<int>(dec.tabsToDiscard.size()) < excess; ++i) {
            dec.tabsToDiscard.push_back(lru[i]);
        }
        if (!dec.tabsToDiscard.empty()) {
            dec.action = MemActionDiscardTabs;
            dec.trimModerate = (dec.combinedMb >= cfg_.softLimitMb);
            return dec;
        }
    }

    if (dec.combinedMb >= cfg_.softLimitMb) {
        dec.action = MemActionTrimModerate;
        dec.trimModerate = true;
        return dec;
    }

    dec.action = MemActionNone;
    return dec;
}

int64_t MemoryGovernor::readProcessRssKb(int64_t pid) {
    if (pid <= 0) return 0;

#ifdef __QNXNTO__
    char path[64];
    ::snprintf(path, sizeof(path), "/proc/%lld/as", static_cast<long long>(pid));
    int fd = ::open(path, O_RDONLY);
    if (fd < 0) return 0;

    int numMaps = 0;
    if (::devctl(fd, DCMD_PROC_PAGEDATA, NULL, 0, &numMaps) != 0 || numMaps <= 0) {
        if (::devctl(fd, DCMD_PROC_MAPINFO, NULL, 0, &numMaps) != 0 || numMaps <= 0) {
            ::close(fd);
            return 0;
        }
        std::vector<procfs_mapinfo> maps(static_cast<size_t>(numMaps));
        int got = 0;
        if (::devctl(fd, DCMD_PROC_MAPINFO, &maps[0],
                     static_cast<int>(maps.size() * sizeof(procfs_mapinfo)), &got) != 0) {
            ::close(fd);
            return 0;
        }
        ::close(fd);
        uint64_t totalBytes = 0;
        int count = got < numMaps ? got : numMaps;
        for (int i = 0; i < count; ++i) {
            if ((maps[i].flags & (MAP_ANON | PROT_WRITE)) != 0) {
                totalBytes += maps[i].size;
            }
        }
        return static_cast<int64_t>(totalBytes / 1024ULL);
    }

    std::vector<procfs_mapinfo> pages(static_cast<size_t>(numMaps));
    int got = 0;
    if (::devctl(fd, DCMD_PROC_PAGEDATA, &pages[0],
                 static_cast<int>(pages.size() * sizeof(procfs_mapinfo)), &got) != 0) {
        ::close(fd);
        return 0;
    }
    ::close(fd);

    uint64_t totalBytes = 0;
    int count = got < numMaps ? got : numMaps;
    for (int i = 0; i < count; ++i) {
        if ((pages[i].flags & PG_HWMAPPED) != 0 ||
            (pages[i].flags & (MAP_ANON | PROT_WRITE)) == (MAP_ANON | PROT_WRITE)) {
            totalBytes += pages[i].size;
        }
    }
    return static_cast<int64_t>(totalBytes / 1024ULL);
#else
    char path[64];
    ::snprintf(path, sizeof(path), "/proc/%lld/status", static_cast<long long>(pid));
    std::FILE* fp = std::fopen(path, "r");
    if (!fp) return 0;

    char line[256];
    int64_t rssKb = 0;
    while (std::fgets(line, sizeof(line), fp) != NULL) {
        if (std::strncmp(line, "VmRSS:", 6) == 0) {
            long long val = ::strtoll(line + 6, NULL, 10);
            if (val > 0) rssKb = static_cast<int64_t>(val);
            break;
        }
    }
    std::fclose(fp);
    return rssKb;
#endif
}

} // namespace core
} // namespace estagibrowser
