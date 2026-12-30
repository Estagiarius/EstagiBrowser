/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"

#include "TestAssert.hpp"
#include <iostream>

using namespace estagibrowser::core;

int main() {
    ContentBlocker blocker;
    blocker.loadFromText(
        "# Comment line\n"
        "0.0.0.0 tracker.example.com\n"
        "||doubleclick.net^\n"
        "metrics.news.org\n"
        "@@||safe.doubleclick.net^\n");

    TEST_CHECK(blocker.domainCount() == 3);
    TEST_CHECK(blocker.exceptionCount() == 1);

    std::string matched;
    TEST_CHECK(blocker.shouldBlockUrl("https://ad.doubleclick.net/pixel.js", &matched));
    TEST_CHECK(matched == "doubleclick.net");

    TEST_CHECK(blocker.shouldBlockUrl("https://tracker.example.com/collect", &matched));
    TEST_CHECK(matched == "tracker.example.com");

    TEST_CHECK(blocker.shouldBlockUrl("https://sub.metrics.news.org/v1", &matched));
    TEST_CHECK(matched == "metrics.news.org");

    // Whitelist exception overrides block
    TEST_CHECK(!blocker.shouldBlockUrl("https://safe.doubleclick.net/allowed"));

    // Clean domains are untouched
    TEST_CHECK(!blocker.shouldBlockUrl("https://duckduckgo.com/?q=qnx"));
    TEST_CHECK(blocker.blockedCount() == 3);

    // Disabled blocker lets everything pass
    blocker.setEnabled(false);
    TEST_CHECK(!blocker.shouldBlockUrl("https://ad.doubleclick.net/pixel.js"));

    std::cout << "test_content_blocker: PASS\n";
    return 0;
}
