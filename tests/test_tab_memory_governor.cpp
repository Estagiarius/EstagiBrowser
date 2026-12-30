/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/MemoryGovernor.hpp"
#include "estagibrowser/core/TabManager.hpp"

#include "TestAssert.hpp"
#include <iostream>
#include <unistd.h>

using namespace estagibrowser::core;

int main() {
    MemoryGovernor gov;
    TEST_CHECK(gov.config().softLimitMb == 560);
    TEST_CHECK(gov.config().hardLimitMb == 680);
    TEST_CHECK(gov.config().hysteresisTargetMb == 520);
    TEST_CHECK(gov.config().emergencyLimitMb == 760);
    TEST_CHECK(gov.config().maxLiveTabs == 3);

    TabManager tm;
    int64_t t1 = tm.createTab("https://site1.example/", false, false, 1.0);
    int64_t t2 = tm.createTab("https://site2.example/", false, true, 1.25);
    int64_t t3 = tm.createTab("https://site3.example/", false, false, 1.0);
    // t3 is active; t1 is oldest LRU, t2 is second oldest
    TEST_CHECK(tm.liveTabsCount() == 3);
    TEST_CHECK(tm.findTab(t2)->desktopUserAgent == true);

    // Below soft limit -> No action
    MemoryDecision d0 = gov.evaluate(60 * 1024, 420 * 1024, tm); // 480 MiB
    TEST_CHECK(d0.action == MemActionNone);
    TEST_CHECK(d0.tabsToDiscard.empty());

    // Between soft (560) and hard (680) -> Moderate trim only
    MemoryDecision d1 = gov.evaluate(60 * 1024, 540 * 1024, tm); // 600 MiB
    TEST_CHECK(d1.action == MemActionTrimModerate);
    TEST_CHECK(d1.trimModerate == true);
    TEST_CHECK(d1.tabsToDiscard.empty());

    // At hard limit (680 MiB) -> Discard LRU background tabs down toward hysteresis target (520 MiB)
    MemoryDecision d2 = gov.evaluate(60 * 1024, 640 * 1024, tm); // 700 MiB -> frees t1 (565) then t2 (430 <= 520)
    TEST_CHECK(d2.action == MemActionDiscardTabs);
    TEST_CHECK(d2.tabsToDiscard.size() == 2);
    TEST_CHECK(d2.tabsToDiscard[0] == t1);
    TEST_CHECK(d2.tabsToDiscard[1] == t2);

    // Protect media playback and active download tabs from LRU discard
    tm.findTab(t1)->isPlayingMedia = true;
    tm.findTab(t2)->hasActiveDownload = true;
    MemoryDecision d3 = gov.evaluate(60 * 1024, 640 * 1024, tm);
    TEST_CHECK(d3.tabsToDiscard.empty());
    TEST_CHECK(d3.action == MemActionTrimModerate);

    // Emergency limit (>= 760 MiB) discards all eligible background tabs immediately
    tm.findTab(t1)->isPlayingMedia = false;
    tm.findTab(t2)->hasActiveDownload = false;
    MemoryDecision d4 = gov.evaluate(60 * 1024, 720 * 1024, tm); // 780 MiB
    TEST_CHECK(d4.action == MemActionEmergencyDiscardAll);
    TEST_CHECK(d4.trimCritical == true);
    TEST_CHECK(d4.tabsToDiscard.size() == 2);

    // Self RSS read works on Linux host
    int64_t selfRss = MemoryGovernor::readProcessRssKb(static_cast<int64_t>(::getpid()));
    TEST_CHECK(selfRss > 0);

    std::cout << "test_tab_memory_governor: PASS\n";
    return 0;
}
