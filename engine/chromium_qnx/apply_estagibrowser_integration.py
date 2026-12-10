#!/usr/bin/env python3
# Copyright 2026 EstagiBrowser Contributors.
# Use of this source code is governed by a BSD-style license compatible with Chromium.
"""
Idempotently integrates EstagiBrowser QnxScreenForeignWindow and QnxIpcBridge into
a Chromium 120 + qnx_screen source checkout.
"""

import argparse
import os
import sys


MARKER = "ESTAGIBROWSER_INTEGRATION"


def patch_file(path: str, transform_fn, label: str) -> None:
    if not os.path.isfile(path):
        raise FileNotFoundError(f"Expected Chromium source file missing: {path}")
    with open(path, "r", encoding="utf-8") as f:
        src = f.read()
    if MARKER in src:
        print(f"[SKIP] {label}: already integrated")
        return
    updated = transform_fn(src)
    if updated == src:
        raise RuntimeError(f"Could not locate integration anchor in {path} ({label})")
    with open(path, "w", encoding="utf-8") as f:
        f.write(updated)
    print(f"[OK]   {label}: patched {path}")


def patch_ozone_build_gn(src: str) -> str:
    anchor = '"qnx_screen_window.cc",'
    if anchor not in src:
        return src
    addition = (
        anchor
        + '\n    # '
        + MARKER
        + '\n    "qnx_screen_foreign_window.cc",\n    "qnx_screen_foreign_window.h",'
    )
    return src.replace(anchor, addition, 1)


def patch_qnx_screen_window_h(src: str) -> str:
    anchor = "class QnxScreenWindowManager;"
    if anchor not in src:
        anchor = "namespace ui {"
    header_add = (
        "#include <memory>\n"
        f"// {MARKER}\n"
        "namespace ui { class QnxScreenForeignWindow; }\n"
    )
    out = header_add + src
    field_anchor = "screen_window_t window_"
    if field_anchor in out:
        out = out.replace(
            field_anchor,
            f"// {MARKER}\n  std::unique_ptr<QnxScreenForeignWindow> foreign_window_;\n  {field_anchor}",
            1,
        )
    return out


def patch_qnx_screen_window_cc(src: str) -> str:
    inc_anchor = '#include "ui/ozone/platform/qnx_screen/qnx_screen_window.h"'
    if inc_anchor not in src:
        return src
    out = src.replace(
        inc_anchor,
        inc_anchor + f'\n#include "ui/ozone/platform/qnx_screen/qnx_screen_foreign_window.h"  // {MARKER}',
        1,
    )
    win_anchor = "screen_create_window("
    idx = out.find(win_anchor)
    if idx == -1:
        return src
    line_start = out.rfind("\n", 0, idx) + 1
    hook = (
        f"  // {MARKER}: Attach as SCREEN_CHILD_WINDOW into BB10_WINDOW_GROUP under Cascades.\n"
        "  if (std::getenv(\"BB10_WINDOW_GROUP\")) {\n"
        "    foreign_window_ = std::make_unique<QnxScreenForeignWindow>();\n"
        "    if (foreign_window_->Initialize(ctx_, bounds_.width(), bounds_.height(),\n"
        "        !base::CommandLine::ForCurrentProcess()->HasSwitch(\"disable-gpu\"))) {\n"
        "      window_ = foreign_window_->window();\n"
        "      delegate_->OnAcceleratedWidgetAvailable(widget_);\n"
        "      return;\n"
        "    }\n"
        "  }\n"
    )
    return out[:line_start] + hook + out[line_start:]


def patch_shell_build_gn(src: str) -> str:
    anchor = '"browser/shell.h",'
    if anchor not in src:
        anchor = '"browser/shell.cc",'
    if anchor not in src:
        return src
    add = (
        anchor
        + f'\n    # {MARKER}\n'
        + '    "browser/qnx_ipc_bridge.cc",\n'
        + '    "browser/qnx_ipc_bridge.h",\n'
        + '    "browser/qnx_ipc_bridge_chromium.cc",'
    )
    out = src.replace(anchor, add, 1)
    if "ESTAGIBROWSER_CHROMIUM_BUILD" not in out:
        if "defines = [" in out:
            out = out.replace("defines = [", 'defines = [\n    "ESTAGIBROWSER_CHROMIUM_BUILD",', 1)
        elif "defines += [" in out:
            out = out.replace("defines += [", 'defines += [\n    "ESTAGIBROWSER_CHROMIUM_BUILD",', 1)
        else:
            pos = out.find(anchor)
            close_br = out.find("]", pos)
            if close_br != -1:
                out = out[:close_br + 1] + '\n  defines = [ "ESTAGIBROWSER_CHROMIUM_BUILD" ]' + out[close_br + 1:]
    return out


def patch_shell_main_parts(src: str) -> str:
    inc_anchor = '#include "content/shell/browser/shell.h"'
    if inc_anchor not in src:
        return src
    out = src.replace(
        inc_anchor,
        inc_anchor + f'\n#include "content/shell/browser/qnx_ipc_bridge.h"  // {MARKER}',
        1,
    )
    init_anchor = "Shell::Initialize("
    idx = out.find(init_anchor)
    if idx == -1:
        return src
    line_end = out.find("\n", idx) + 1
    hook = (
        f"  // {MARKER}\n"
        "#if BUILDFLAG(IS_QNX)\n"
        "  if (QnxIpcBridge::GetInstance()->StartFromEnv()) {\n"
        "    QnxIpcBridge::GetInstance()->NotifyReady(\n"
        "        \"egl\", std::getenv(\"BB10_WINDOW_GROUP\") != nullptr);\n"
        "  }\n"
        "#endif\n"
    )
    return out[:line_end] + hook + out[line_end:]


def patch_download_delegate(src: str) -> str:
    inc_anchor = '#include "content/shell/browser/shell_download_manager_delegate.h"'
    if inc_anchor not in src:
        return src
    out = src.replace(
        inc_anchor,
        inc_anchor + f'\n#include "content/shell/browser/qnx_ipc_bridge.h"  // {MARKER}',
        1,
    )
    fn_anchor = "DetermineDownloadTarget("
    idx = out.find(fn_anchor)
    if idx == -1:
        return src
    brace = out.find("{", idx)
    if brace == -1:
        return src
    hook = (
        f"\n  // {MARKER}\n"
        "#if BUILDFLAG(IS_QNX)\n"
        "  const char* dl_dir = std::getenv(\"ESTAGIBROWSER_DOWNLOAD_DIR\");\n"
        "  if (!dl_dir || !dl_dir[0]) dl_dir = \"/accounts/1000/shared/downloads\";\n"
        "  QnxIpcBridge::GetInstance()->NotifyDownloadRequested(\n"
        "      0, item->GetGuid(), item->GetURL().spec(),\n"
        "      item->GetSuggestedFilename(), item->GetMimeType(),\n"
        "      item->GetTotalBytes(), std::string(dl_dir) + \"/\" + item->GetSuggestedFilename());\n"
        "#endif\n"
    )
    return out[:brace + 1] + hook + out[brace + 1:]


def apply_all(chromium_src: str) -> None:
    patch_file(os.path.join(chromium_src, "ui/ozone/platform/qnx_screen/BUILD.gn"),
               patch_ozone_build_gn, "ozone_qnx_screen_BUILD")
    patch_file(os.path.join(chromium_src, "ui/ozone/platform/qnx_screen/qnx_screen_window.h"),
               patch_qnx_screen_window_h, "qnx_screen_window_h")
    patch_file(os.path.join(chromium_src, "ui/ozone/platform/qnx_screen/qnx_screen_window.cc"),
               patch_qnx_screen_window_cc, "qnx_screen_window_cc")
    patch_file(os.path.join(chromium_src, "content/shell/BUILD.gn"),
               patch_shell_build_gn, "content_shell_BUILD")
    patch_file(os.path.join(chromium_src, "content/shell/browser/shell_browser_main_parts.cc"),
               patch_shell_main_parts, "shell_browser_main_parts")
    patch_file(os.path.join(chromium_src, "content/shell/browser/shell_download_manager_delegate.cc"),
               patch_download_delegate, "shell_download_manager_delegate")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("chromium_src", help="Path to chromium/src checkout")
    args = parser.parse_args()
    try:
        apply_all(os.path.abspath(args.chromium_src))
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
