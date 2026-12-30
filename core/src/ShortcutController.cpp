/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#include "estagibrowser/core/ShortcutController.hpp"

#include <cctype>

namespace estagibrowser {
namespace core {

namespace {

const int kQtKeyEscape = 0x01000000;
const int kQtKeyBackspace = 0x01000003;
const int kQtKeySpace = 0x20;

} // namespace

ShortcutController::ShortcutController()
    : pageInputFocused_(false),
      uiInputFocused_(false),
      fullscreenActive_(false) {}

ShortcutAction ShortcutController::routeKey(int keyCode, bool shiftPressed,
                                            bool altPressed, bool ctrlPressed) const {
    // Esc always bypasses text input focus to exit find/fullscreen/web input focus.
    if (keyCode == kQtKeyEscape || keyCode == 27) {
        return ActionEscape;
    }

    // When a web input field or Cascades TextField has focus, never swallow letters/symbols
    // so Q5 physical keyboard + PT-BR accented character composition works unimpeded.
    if (pageInputFocused_ || uiInputFocused_) {
        return ActionPassThrough;
    }

    // Alt-modified keys on Q5 produce numbers/symbols (e.g. Alt+Q -> #, Alt+W -> 1); pass unless pure.
    if (altPressed || ctrlPressed) {
        return ActionPassThrough;
    }

    if (keyCode == kQtKeySpace) {
        return shiftPressed ? ActionScrollPageUp : ActionScrollPageDown;
    }

    if (keyCode == kQtKeyBackspace || keyCode == 8 || keyCode == 127) {
        return ActionNavigateBack;
    }

    if (keyCode > 0 && keyCode <= 127) {
        char ch = static_cast<char>(std::toupper(static_cast<unsigned char>(keyCode)));
        switch (ch) {
            case 'T': return ActionScrollTop;
            case 'B': return ActionScrollBottom;
            case 'R': return ActionReload;
            case 'L': return ActionFocusAddressBar;
            case 'N': return ActionNewTab;
            case 'W': return ActionCloseTab;
            case 'F': return ActionFindInPage;
            case 'I': return ActionZoomIn;
            case 'O': return ActionZoomOut;
            case '0': return ActionZoomReset;
            case 'K': return ActionOpenBookmarks;
            case 'H': return ActionOpenHistory;
            case 'D': return ActionOpenDownloads;
            case 'P': return ActionNavigateBack;
            default: break;
        }
    }

    return ActionPassThrough;
}

const char* ShortcutController::actionName(ShortcutAction action) {
    switch (action) {
        case ActionNone: return "none";
        case ActionPassThrough: return "pass_through";
        case ActionScrollTop: return "scroll_top";
        case ActionScrollBottom: return "scroll_bottom";
        case ActionScrollPageDown: return "scroll_page_down";
        case ActionScrollPageUp: return "scroll_page_up";
        case ActionReload: return "reload";
        case ActionFocusAddressBar: return "focus_address_bar";
        case ActionNewTab: return "new_tab";
        case ActionCloseTab: return "close_tab";
        case ActionFindInPage: return "find_in_page";
        case ActionZoomIn: return "zoom_in";
        case ActionZoomOut: return "zoom_out";
        case ActionZoomReset: return "zoom_reset";
        case ActionOpenBookmarks: return "open_bookmarks";
        case ActionOpenHistory: return "open_history";
        case ActionOpenDownloads: return "open_downloads";
        case ActionNavigateBack: return "navigate_back";
        case ActionEscape: return "escape";
        default: return "unknown";
    }
}

const char* ShortcutController::engineScrollCommand(ShortcutAction action) {
    switch (action) {
        case ActionScrollTop: return "scroll_top";
        case ActionScrollBottom: return "scroll_bottom";
        case ActionScrollPageDown: return "page_down";
        case ActionScrollPageUp: return "page_up";
        default: return "";
    }
}

} // namespace core
} // namespace estagibrowser
