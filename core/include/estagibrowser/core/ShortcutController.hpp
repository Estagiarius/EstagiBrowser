/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_CORE_SHORTCUTCONTROLLER_HPP
#define ESTAGIBROWSER_CORE_SHORTCUTCONTROLLER_HPP

namespace estagibrowser {
namespace core {

enum ShortcutAction {
    ActionNone = 0,
    ActionPassThrough = 1,
    ActionScrollTop = 2,
    ActionScrollBottom = 3,
    ActionScrollPageDown = 4,
    ActionScrollPageUp = 5,
    ActionReload = 6,
    ActionFocusAddressBar = 7,
    ActionNewTab = 8,
    ActionCloseTab = 9,
    ActionFindInPage = 10,
    ActionZoomIn = 11,
    ActionZoomOut = 12,
    ActionZoomReset = 13,
    ActionOpenBookmarks = 14,
    ActionOpenHistory = 15,
    ActionOpenDownloads = 16,
    ActionNavigateBack = 17,
    ActionEscape = 18
};

class ShortcutController {
public:
    ShortcutController();

    void setPageInputFocused(bool focused) { pageInputFocused_ = focused; }
    bool isPageInputFocused() const { return pageInputFocused_; }

    void setUiInputFocused(bool focused) { uiInputFocused_ = focused; }
    bool isUiInputFocused() const { return uiInputFocused_; }

    void setFullscreenActive(bool active) { fullscreenActive_ = active; }
    bool isFullscreenActive() const { return fullscreenActive_; }

    bool areShortcutsActive() const { return !pageInputFocused_ && !uiInputFocused_; }

    // Accepts ASCII/Qt key codes (e.g. 'T', 't', 0x20 for Space, 0x01000000/27 for Esc,
    // 0x01000003/8 for Backspace).
    ShortcutAction routeKey(int keyCode, bool shiftPressed, bool altPressed, bool ctrlPressed) const;

    static const char* actionName(ShortcutAction action);
    static const char* engineScrollCommand(ShortcutAction action);

private:
    bool pageInputFocused_;
    bool uiInputFocused_;
    bool fullscreenActive_;
};

} // namespace core
} // namespace estagibrowser

#endif // ESTAGIBROWSER_CORE_SHORTCUTCONTROLLER_HPP
