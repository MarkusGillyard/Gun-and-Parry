#!/usr/bin/env python3
"""Draws the menus' brush shapes (First Direction section 16). Copyright 2026-2027 Cinqic.
All rights reserved.

    python3 -I Tools/art/make_ui.py             -> SourceArt/UI/T_UI_*.png, Content/Slate/GPCursor.png
    Tools/ue.sh editor_py Tools/editor/import_art.py

Seeded brush strokes drawn by this script, so they are our own work. Each is a white shape with
transparency; the game colors it from the palette.

    T_UI_Edge     the torn right-hand edge of an ink panel, solid on its left
    T_UI_Stroke   one brush stroke, left to right, running dry at its end
    T_UI_Hatch    diagonal hatching that tiles, laid over the frozen game when paused
    GPCursor      the menu cursor: a chalk arrow with an ink line round it (a real cursor image)

Standard library only (zlib PNG writer). About ten seconds.
"""
import math
import os
import random
import struct
import zlib

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
UI = os.path.join(REPO, "SourceArt", "UI")
SLATE = os.path.join(REPO, "Content", "Slate")


class Noise:
    def __init__(self, seed):
        rng = random.Random(seed)
        self.v = [rng.random() for _ in range(4096)]

    def line(self, x):
        i = math.floor(x)
        f = x - i
        f = f * f * (3 - 2 * f)
        return self.v[i & 4095] * (1 - f) + self.v[(i + 1) & 4095] * f

    def at(self, x, y):
        j = math.floor(y)
        f = y - j
        f = f * f * (3 - 2 * f)
        return self.line(x + j * 57.0) * (1 - f) + self.line(x + (j + 1) * 57.0) * f


def png(path, w, h, rgba):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = b"".join(b"\0" + bytes(rgba[y * w * 4:(y + 1) * w * 4]) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    print(f"{os.path.relpath(path, REPO)}: {w} x {h}")


def mask(path, w, h, rows, ss=2):
    """rows(v) returns inside(u) for that line of the picture; ss x ss samples a pixel."""
    out = bytearray()
    for y in range(h):
        lines = [rows((y + (j + 0.5) / ss) / h) for j in range(ss)]
        for x in range(w):
            n = 0
            for inside in lines:
                for i in range(ss):
                    n += inside((x + (i + 0.5) / ss) / w)
            out += bytes((255, 255, 255, round(255 * n / (ss * ss))))
    png(path, w, h, out)


def edge():
    a, b = Noise(5), Noise(6)

    def rows(v):
        solid = 0.10 + 0.30 * a.line(v * 6) + 0.16 * a.line(v * 17 + 40) + 0.05 * a.line(v * 70 + 90)
        streak = max(0.0, b.line(v * 150) - 0.42) * 1.15 * (0.4 + 0.6 * a.line(v * 9 + 300))

        def inside(u):
            if u < solid:
                return 1
            if u < solid + streak:
                return 1 if b.at(u * 5, v * 210) > 0.15 + 0.75 * (u - solid) / streak else 0
            return 0
        return inside
    mask(os.path.join(UI, "T_UI_Edge.png"), 256, 1024, rows)


def stroke():
    a, b = Noise(11), Noise(12)

    def rows(v):
        start = 0.012 + 0.022 * a.line(v * 7) + 0.10 * max(0.0, abs(v - 0.5) - 0.28)
        end = 0.80 + 0.13 * a.line(v * 5 + 60) - 0.25 * max(0.0, abs(v - 0.5) - 0.25)
        streak = max(0.0, b.line(v * 34) - 0.35) * 0.20

        def inside(u):
            top = 0.10 + 0.06 * a.line(u * 7 + 20) + 0.02 * a.line(u * 40 + 80)
            low = 0.90 - 0.07 * a.line(u * 6 + 120) - 0.02 * a.line(u * 37 + 160)
            if not (top < v < low) or u < start:
                return 0
            dry = max(0.0, (u - 0.45) / 0.5)  # the brush runs out as it goes
            if u < end:
                return 0 if b.at(u * 7, v * 46) > 1.02 - 0.34 * dry * dry else 1
            return 1 if u < end + streak and b.at(u * 16, v * 46) > 0.2 + 0.7 * (u - end) / streak else 0
        return inside
    mask(os.path.join(UI, "T_UI_Stroke.png"), 1024, 128, rows)


def hatch():
    n = Noise(21)
    size, lines = 128, 8

    def rows(v):
        def inside(u):
            p = ((u + v) * lines) % 1.0
            return 1 if abs(p - 0.5) < 0.19 + 0.0 * n.line(0) else 0
        return inside
    mask(os.path.join(UI, "T_UI_Hatch.png"), size, size, rows, 4)


def cursor():
    """A brushy arrow, 40 px, its tip at (3, 3)."""
    size, ss = 40, 4
    shape = [(3, 3), (5.2, 30), (11.4, 23.6), (17.6, 36), (23.2, 33.4), (17.4, 21.4), (27.4, 20.2)]

    def distance(px, py):
        inside, best = False, 1e9
        for (x0, y0), (x1, y1) in zip(shape, shape[1:] + shape[:1]):
            if (y0 > py) != (y1 > py) and px < (x1 - x0) * (py - y0) / (y1 - y0) + x0:
                inside = not inside
            dx, dy = x1 - x0, y1 - y0
            t = max(0.0, min(1.0, ((px - x0) * dx + (py - y0) * dy) / (dx * dx + dy * dy)))
            best = min(best, math.hypot(px - x0 - t * dx, py - y0 - t * dy))
        return -best if inside else best
    out = bytearray()
    for y in range(size):
        for x in range(size):
            chalk = ink = 0
            for j in range(ss):
                for i in range(ss):
                    d = distance(x + (i + 0.5) / ss, y + (j + 0.5) / ss)
                    chalk += d < -0.4
                    ink += -0.4 <= d < 2.3
            total = chalk + ink
            if total:
                mix = [round((c * chalk + k * ink) / total) for c, k in ((0xF3, 0x0A), (0xF0, 0x0A), (0xEA, 0x0C))]
                out += bytes(mix + [round(255 * total / (ss * ss))])
            else:
                out += b"\x0a\x0a\x0c\0"
    png(os.path.join(SLATE, "GPCursor.png"), size, size, out)


if __name__ == "__main__":
    edge()
    stroke()
    hatch()
    cursor()
