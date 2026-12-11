#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Packs upstream's app icon PNGs into port/windows/red.ico (PNG-compressed ICO entries,
Windows Vista+). Rerun when upstream changes its icon:

    python3 port/windows/make-ico.py
"""
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
ICONS = os.path.join(HERE, "..", "..", "src", "resources", "icons", "hicolor")
SIZES = [16, 32, 64, 128, 256]


def main():
    images = []
    for size in SIZES:
        with open(os.path.join(ICONS, f"{size}x{size}", "apps", "com.ktechpit.red.png"), "rb") as f:
            data = f.read()
        w, h = struct.unpack(">II", data[16:24])
        if (w, h) != (size, size):
            raise SystemExit(f"make-ico: {size}px icon is {w}x{h}")
        images.append((size, data))
    out = bytearray(struct.pack("<HHH", 0, 1, len(images)))
    offset = 6 + 16 * len(images)
    for size, data in images:
        dim = 0 if size >= 256 else size
        out += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        offset += len(data)
    for _, data in images:
        out += data
    with open(os.path.join(HERE, "red.ico"), "wb") as f:
        f.write(out)
    print("red.ico:", len(out), "bytes")


if __name__ == "__main__":
    main()
