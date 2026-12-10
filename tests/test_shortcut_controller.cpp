/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ShortcutController.hpp"

#include <cassert>
#include <iostream>

using namespace estagibrowser::core;

int main() {
    ShortcutController sc;
    assert(sc.areShortcutsActive());

    // Normal page navigation shortcuts
    assert(sc.routeKey('T', false, false, false) == ActionScrollTop);
    assert(sc.routeKey('b', false, false, false) == ActionScrollBottom);
    assert(sc.routeKey(' ', false, false, false) == ActionScrollPageDown);
    assert(sc.routeKey(' ', true, false, false) == ActionScrollPageUp);
    assert(sc.routeKey('R', false, false, false) == ActionReload);
    assert(sc.routeKey('L', false, false, false) == ActionFocusAddressBar);
    assert(sc.routeKey('W', false, false, false) == ActionCloseTab);
    assert(sc.routeKey('F', false, false, false) == ActionFindInPage);
    assert(sc.routeKey('I', false, false, false) == ActionZoomIn);
    assert(sc.routeKey('O', false, false, false) == ActionZoomOut);
    assert(sc.routeKey('0', false, false, false) == ActionZoomReset);

    // Alt-modified keys on Q5 (symbol layer) pass through
    assert(sc.routeKey('W', false, true, false) == ActionPassThrough);

    // When a web <input> has focus (RTA06), all single-letter/space shortcuts MUST pass through
    sc.setPageInputFocused(true);
    assert(!sc.areShortcutsActive());
    assert(sc.routeKey('T', false, false, false) == ActionPassThrough);
    assert(sc.routeKey('B', false, false, false) == ActionPassThrough);
    assert(sc.routeKey('L', false, false, false) == ActionPassThrough);
    assert(sc.routeKey(' ', false, false, false) == ActionPassThrough);
    assert(sc.routeKey('W', false, false, false) == ActionPassThrough);
    // Esc always works to blur/escape
    assert(sc.routeKey(0x01000000, false, false, false) == ActionEscape);

    // When UI TextField (URL bar / Find) has focus, shortcuts also pass through
    sc.setPageInputFocused(false);
    sc.setUiInputFocused(true);
    assert(sc.routeKey('R', false, false, false) == ActionPassThrough);
    assert(sc.routeKey(27, false, false, false) == ActionEscape);

    std::cout << "test_shortcut_controller: PASS\n";
    return 0;
}
