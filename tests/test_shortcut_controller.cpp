/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ShortcutController.hpp"

#include "TestAssert.hpp"
#include <iostream>

using namespace estagibrowser::core;

int main() {
    ShortcutController sc;
    TEST_CHECK(sc.areShortcutsActive());

    // Normal page navigation shortcuts
    TEST_CHECK(sc.routeKey('T', false, false, false) == ActionScrollTop);
    TEST_CHECK(sc.routeKey('b', false, false, false) == ActionScrollBottom);
    TEST_CHECK(sc.routeKey(' ', false, false, false) == ActionScrollPageDown);
    TEST_CHECK(sc.routeKey(' ', true, false, false) == ActionScrollPageUp);
    TEST_CHECK(sc.routeKey('R', false, false, false) == ActionReload);
    TEST_CHECK(sc.routeKey('L', false, false, false) == ActionFocusAddressBar);
    TEST_CHECK(sc.routeKey('W', false, false, false) == ActionCloseTab);
    TEST_CHECK(sc.routeKey('F', false, false, false) == ActionFindInPage);
    TEST_CHECK(sc.routeKey('I', false, false, false) == ActionZoomIn);
    TEST_CHECK(sc.routeKey('O', false, false, false) == ActionZoomOut);
    TEST_CHECK(sc.routeKey('0', false, false, false) == ActionZoomReset);

    // Alt-modified keys on Q5 (symbol layer) pass through
    TEST_CHECK(sc.routeKey('W', false, true, false) == ActionPassThrough);

    // When a web <input> has focus (RTA06), all single-letter/space shortcuts MUST pass through
    sc.setPageInputFocused(true);
    TEST_CHECK(!sc.areShortcutsActive());
    TEST_CHECK(sc.routeKey('T', false, false, false) == ActionPassThrough);
    TEST_CHECK(sc.routeKey('B', false, false, false) == ActionPassThrough);
    TEST_CHECK(sc.routeKey('L', false, false, false) == ActionPassThrough);
    TEST_CHECK(sc.routeKey(' ', false, false, false) == ActionPassThrough);
    TEST_CHECK(sc.routeKey('W', false, false, false) == ActionPassThrough);
    // Esc always works to blur/escape
    TEST_CHECK(sc.routeKey(0x01000000, false, false, false) == ActionEscape);

    // When UI TextField (URL bar / Find) has focus, shortcuts also pass through
    sc.setPageInputFocused(false);
    sc.setUiInputFocused(true);
    TEST_CHECK(sc.routeKey('R', false, false, false) == ActionPassThrough);
    TEST_CHECK(sc.routeKey(27, false, false, false) == ActionEscape);

    std::cout << "test_shortcut_controller: PASS\n";
    return 0;
}
