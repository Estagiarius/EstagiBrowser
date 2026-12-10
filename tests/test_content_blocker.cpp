/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ContentBlocker.hpp"

#include <cassert>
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

    assert(blocker.domainCount() == 3);
    assert(blocker.exceptionCount() == 1);

    std::string matched;
    assert(blocker.shouldBlockUrl("https://ad.doubleclick.net/pixel.js", &matched));
    assert(matched == "doubleclick.net");

    assert(blocker.shouldBlockUrl("https://tracker.example.com/collect", &matched));
    assert(matched == "tracker.example.com");

    assert(blocker.shouldBlockUrl("https://sub.metrics.news.org/v1", &matched));
    assert(matched == "metrics.news.org");

    // Whitelist exception overrides block
    assert(!blocker.shouldBlockUrl("https://safe.doubleclick.net/allowed"));

    // Clean domains are untouched
    assert(!blocker.shouldBlockUrl("https://duckduckgo.com/?q=qnx"));
    assert(blocker.blockedCount() == 3);

    // Disabled blocker lets everything pass
    blocker.setEnabled(false);
    assert(!blocker.shouldBlockUrl("https://ad.doubleclick.net/pixel.js"));

    std::cout << "test_content_blocker: PASS\n";
    return 0;
}
