#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Static validator for BlackBerry 10 Cascades 1.4 QML views in EstagiBrowser.
Checks:
  1. Balanced braces/brackets and clean string literals.
  2. Forbidden QtQuick 1.0 Timer usage directly inside Cascades Page/Container.
  3. Forbidden non-Cascades properties (paddingTop/paddingBottom/paddingLeft/paddingRight/anchors.).
  4. Cross-checks every browserApp.<member> and viewportCtrl.<member> reference
     against Q_PROPERTY / Q_INVOKABLE / signals declared in C++ headers.
"""

import glob
import os
import re
import sys


FORBIDDEN_PATTERNS = [
    (r"\bimport\s+QtQuick\s+1\.0\b", "QtQuick 1.0 import not permitted in Cascades 1.4 views"),
    (r"\bTimer\s*\{", "QtQuick Timer component not permitted under Cascades Page/Container (use C++ QTimer)"),
    (r"\bpaddingTop\s*:", "Invalid Cascades property 'paddingTop:' (use 'topPadding:')"),
    (r"\bpaddingBottom\s*:", "Invalid Cascades property 'paddingBottom:' (use 'bottomPadding:')"),
    (r"\bpaddingLeft\s*:", "Invalid Cascades property 'paddingLeft:' (use 'leftPadding:')"),
    (r"\bpaddingRight\s*:", "Invalid Cascades property 'paddingRight:' (use 'rightPadding:')"),
    (r"\banchors\.", "Invalid QtQuick 'anchors.' property in Cascades (use DockLayout/StackLayout)"),
]


def strip_comments_and_strings(text: str):
    out = []
    i = 0
    n = len(text)
    in_line_comment = False
    in_block_comment = False
    in_str = None
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if in_line_comment:
            if ch == "\n":
                in_line_comment = False
                out.append(ch)
            i += 1
        elif in_block_comment:
            if ch == "*" and nxt == "/":
                in_block_comment = False
                i += 2
            else:
                if ch == "\n":
                    out.append(ch)
                i += 1
        elif in_str:
            if ch == "\\" and i + 1 < n:
                i += 2
            elif ch == in_str:
                in_str = None
                out.append(" ")
                i += 1
            else:
                i += 1
        else:
            if ch == "/" and nxt == "/":
                in_line_comment = True
                i += 2
            elif ch == "/" and nxt == "*":
                in_block_comment = True
                i += 2
            elif ch in ('"', "'"):
                in_str = ch
                i += 1
            else:
                out.append(ch)
                i += 1
    return "".join(out), in_str is not None, in_block_comment


def check_delimiters(stripped: str, path: str) -> None:
    stack = []
    pairs = {"{": "}", "[": "]"}
    closing = {"}": "{", "]": "["}
    for ch in stripped:
        if ch in pairs:
            stack.append(ch)
        elif ch in closing:
            if not stack or stack[-1] != closing[ch]:
                raise ValueError(f"{path}: unmatched closing '{ch}'")
            stack.pop()
    if stack:
        raise ValueError(f"{path}: unclosed '{stack[-1]}'")


def parse_cpp_exposed_members(header_path: str) -> set:
    with open(header_path, "r", encoding="utf-8") as f:
        src = f.read()
    members = set()

    # Q_PROPERTY(Type name READ ...)
    for m in re.finditer(r"Q_PROPERTY\s*\(\s*[^\s()]+\s+([A-Za-z_][A-Za-z0-9_]*)\s+READ\b", src):
        members.add(m.group(1))

    # Q_INVOKABLE ret name(...)
    for m in re.finditer(r"Q_INVOKABLE\s+[^;()]+?\b([A-Za-z_][A-Za-z0-9_]*)\s*\(", src):
        members.add(m.group(1))

    # signals: ... void sigName(...)
    sig_block = re.search(r"signals\s*:(.*?)(?:protected:|private:|public:|slots:|$)", src, re.S)
    if sig_block:
        for m in re.finditer(r"\bvoid\s+([A-Za-z_][A-Za-z0-9_]*)\s*\(", sig_block.group(1)):
            members.add(m.group(1))

    return members


def main() -> int:
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    if len(sys.argv) > 1:
        root = os.path.abspath(sys.argv[1])

    qml_files = sorted(glob.glob(os.path.join(root, "ui", "assets", "*.qml")))
    if not qml_files:
        print("ERROR: No QML files found under ui/assets/", file=sys.stderr)
        return 1

    browser_members = parse_cpp_exposed_members(os.path.join(root, "ui", "src", "BrowserApp.hpp"))
    viewport_members = parse_cpp_exposed_members(os.path.join(root, "ui", "src", "ForeignViewportController.hpp"))

    errors = []
    for path in qml_files:
        with open(path, "r", encoding="utf-8") as f:
            raw = f.read()
        stripped, unterminated_str, unterminated_blk = strip_comments_and_strings(raw)
        if unterminated_str:
            errors.append(f"{path}: unterminated string literal")
        if unterminated_blk:
            errors.append(f"{path}: unterminated block comment")
        try:
            check_delimiters(stripped, path)
        except ValueError as exc:
            errors.append(str(exc))

        for pat, desc in FORBIDDEN_PATTERNS:
            if re.search(pat, stripped):
                errors.append(f"{os.path.basename(path)}: {desc}")

        for m in re.finditer(r"\bbrowserApp\.([A-Za-z_][A-Za-z0-9_]*)", stripped):
            name = m.group(1)
            if name not in browser_members:
                errors.append(f"{os.path.basename(path)}: unknown browserApp member '{name}'")

        for m in re.finditer(r"\bviewportCtrl\.([A-Za-z_][A-Za-z0-9_]*)", stripped):
            name = m.group(1)
            if name not in viewport_members:
                errors.append(f"{os.path.basename(path)}: unknown viewportCtrl member '{name}'")

    if errors:
        for e in errors:
            print("QML VALIDATION ERROR:", e, file=sys.stderr)
        return 1

    print(f"validate-qml: PASS ({len(qml_files)} QML files verified against BrowserApp & ForeignViewportController)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
