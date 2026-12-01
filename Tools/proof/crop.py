#!/usr/bin/env python3
# Crops the same region from several captures, enlarges it (nearest neighbour, so pixels stay
# visible) and places the crops side by side in one PNG, for comparing edges between AA modes.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/proof/crop.py <out.png> <x0> <y0> <x1> <y1> <scale> <capture.png>...
# Standard library only.
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from check_colors import read_png  # noqa: E402

GAP = 8
GAP_COLOR = (0x0A, 0x0A, 0x0C)


def write_png(path, width, height, rows):
    raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n")
        handle.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        handle.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        handle.write(chunk(b"IEND", b""))


def main(argv):
    if len(argv) < 7:
        print("usage: crop.py <out.png> <x0> <y0> <x1> <y1> <scale> <capture.png>...")
        return 2
    out = argv[0]
    x0, y0, x1, y1, scale = (int(v) for v in argv[1:6])
    crops = []
    for path in argv[6:]:
        _, _, pixels = read_png(path)
        crop = []
        for y in range(y0, y1):
            line = []
            for x in range(x0, x1):
                line.extend([pixels[y][x]] * scale)
            crop.extend([line] * scale)
        crops.append(crop)
    cw, ch = (x1 - x0) * scale, (y1 - y0) * scale
    width = cw * len(crops) + GAP * (len(crops) - 1)
    rows = []
    for y in range(ch):
        row = []
        for index, crop in enumerate(crops):
            if index:
                row.extend([GAP_COLOR] * GAP)
            row.extend(crop[y])
        rows.append(row)
    write_png(out, width, ch, rows)
    print(f"{out}: {width}x{ch}, {len(crops)} crops of ({x0},{y0})-({x1},{y1}) x{scale}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
