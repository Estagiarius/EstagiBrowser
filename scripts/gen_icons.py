#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Gerador puro-Python de icones e splash screen PNG para EstagiBrowser (BlackBerry Q5).
Produz:
  ui/assets/images/icon-86.png
  ui/assets/images/icon-90.png
  ui/assets/images/icon-96.png
  ui/assets/images/icon-110.png
  ui/assets/images/splash-720x720.png
"""

import math
import os
import struct
import zlib


def write_png(path: str, width: int, height: int, pixels: bytes) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        start = y * stride
        raw.extend(pixels[start:start + stride])

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw), level=6)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


def blend(bg, fg, alpha: float):
    a = max(0.0, min(1.0, alpha))
    return (
        int(bg[0] * (1.0 - a) + fg[0] * a),
        int(bg[1] * (1.0 - a) + fg[1] * a),
        int(bg[2] * (1.0 - a) + fg[2] * a),
        int(min(255, bg[3] + fg[3] * a)),
    )


def render_icon(size: int) -> bytes:
    buf = bytearray(size * size * 4)
    cx = (size - 1) * 0.5
    cy = (size - 1) * 0.5
    radius = size * 0.44
    inner_ring = size * 0.31
    ring_thick = max(2.2, size * 0.055)
    corner = size * 0.22
    half_box = size * 0.46

    bg_top = (14, 24, 38, 255)
    bg_bot = (8, 52, 84, 255)
    cyan = (0, 184, 244, 255)
    bright = (232, 248, 255, 255)
    coral = (255, 112, 67, 255)

    for y in range(size):
        t = y / max(1, size - 1)
        base = (
            int(bg_top[0] * (1 - t) + bg_bot[0] * t),
            int(bg_top[1] * (1 - t) + bg_bot[1] * t),
            int(bg_top[2] * (1 - t) + bg_bot[2] * t),
            255,
        )
        for x in range(size):
            dx = abs(x - cx)
            dy = abs(y - cy)
            # Rounded square SDF
            qx = max(dx - (half_box - corner), 0.0)
            qy = max(dy - (half_box - corner), 0.0)
            dist_box = math.hypot(qx, qy) - corner
            if dist_box > 1.0:
                px = (0, 0, 0, 0)
            else:
                alpha_box = min(1.0, max(0.0, 1.0 - dist_box))
                px = (base[0], base[1], base[2], int(255 * alpha_box))

                r = math.hypot(x - cx, y - cy)
                # Outer cyan globe ring
                ring_err = abs(r - inner_ring)
                if ring_err < ring_thick:
                    a = max(0.0, 1.0 - ring_err / ring_thick)
                    px = blend(px, cyan, a)

                # Compass needle tilted +35 deg
                ang = math.radians(-35.0)
                rx = (x - cx) * math.cos(ang) - (y - cy) * math.sin(ang)
                ry = (x - cx) * math.sin(ang) + (y - cy) * math.cos(ang)
                needle_len = radius * 0.62
                needle_w = size * 0.095
                if abs(ry) <= needle_len:
                    w_here = needle_w * (1.0 - abs(ry) / needle_len)
                    if abs(rx) <= w_here + 0.8:
                        edge = min(1.0, max(0.0, (w_here + 0.8 - abs(rx))))
                        col = coral if ry < 0 else bright
                        px = blend(px, col, edge)

                # Center hub dot
                if r <= size * 0.065:
                    px = blend(px, (15, 25, 38, 255), 1.0)
                elif r <= size * 0.085:
                    px = blend(px, bright, 0.9)

            idx = (y * size + x) * 4
            buf[idx:idx + 4] = bytes(px)
    return bytes(buf)


def render_splash(width: int = 720, height: int = 720) -> bytes:
    buf = bytearray(width * height * 4)
    # Fast row-gradient fill
    for y in range(height):
        t = y / (height - 1)
        r = int(12 * (1 - t) + 18 * t)
        g = int(18 * (1 - t) + 34 * t)
        b = int(28 * (1 - t) + 54 * t)
        row = bytes((r, g, b, 255)) * width
        buf[y * width * 4:(y + 1) * width * 4] = row

    # Stamp 160x160 centered emblem
    badge = 160
    emblem = render_icon(badge)
    ox = (width - badge) // 2
    oy = (height - badge) // 2 - 20
    for y in range(badge):
        dy = oy + y
        for x in range(badge):
            dx = ox + x
            si = (y * badge + x) * 4
            a = emblem[si + 3] / 255.0
            if a <= 0.0:
                continue
            di = (dy * width + dx) * 4
            buf[di] = int(buf[di] * (1 - a) + emblem[si] * a)
            buf[di + 1] = int(buf[di + 1] * (1 - a) + emblem[si + 1] * a)
            buf[di + 2] = int(buf[di + 2] * (1 - a) + emblem[si + 2] * a)
            buf[di + 3] = 255
    return bytes(buf)


def main() -> None:
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    img_dir = os.path.join(root, "ui", "assets", "images")
    for sz in (86, 90, 96, 110):
        out = os.path.join(img_dir, f"icon-{sz}.png")
        write_png(out, sz, sz, render_icon(sz))
    splash = os.path.join(img_dir, "splash-720x720.png")
    write_png(splash, 720, 720, render_splash(720, 720))
    print("Generated icons and splash in", img_dir)


if __name__ == "__main__":
    main()
