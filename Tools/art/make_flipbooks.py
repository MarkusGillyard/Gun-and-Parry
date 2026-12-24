#!/usr/bin/env python3
"""Draws the effect flipbooks (First Direction section 14: "ink splashes, muzzle stars, parry rings
and reward streaks as 12-frame-per-second flipbooks") as one mask atlas. Copyright 2026-2027
Cinqic. All rights reserved.

    python3 -I Tools/art/make_flipbooks.py      -> SourceArt/Effects/T_Flipbooks.png
    Tools/ue.sh editor_py Tools/editor/build_effects.py

Drawn by this script from seeded, wobbly brush shapes, so they are our own work and look hand-made
rather than geometric. The atlas is 8 columns (frames) by 4 rows (effects), 256 px per cell, white
where the effect is. The game colors each effect from the palette, so the art is only a shape. Markus
can repaint any row in Krita over this file; the layout is the contract:

    row 0  ink splash      8 frames: a burst of ink, droplets flying out, then drying back
    row 1  muzzle star     8 frames: a four-point star flash that shrinks (the game plays 3)
    row 2  parry ring      8 frames: a jagged clash inside a brush ring that expands and thins
    row 3  spark           8 frames: a glowing mote with a short tail (the reward streak's head)

Standard library only (zlib PNG writer).
"""
import math
import os
import random
import struct
import sys
import zlib

CELL = 256
COLS = 8
ROWS = 4
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Effects", "T_Flipbooks.png")


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = bytearray(w * h)

    def blob(self, cx, cy, radius, wobble, seed, value=255, squash=1.0, angle=0.0):
        """A filled shape whose edge wobbles like a brush stroke."""
        rng = random.Random(seed)
        harmonics = [(k, rng.uniform(-1, 1) * wobble / k, rng.uniform(0, math.tau)) for k in range(2, 7)]
        r_max = radius * (1 + wobble) + 2
        x0, x1 = max(0, int(cx - r_max)), min(self.w - 1, int(cx + r_max))
        y0, y1 = max(0, int(cy - r_max)), min(self.h - 1, int(cy + r_max))
        ca, sa = math.cos(angle), math.sin(angle)
        for y in range(y0, y1 + 1):
            row = y * self.w
            for x in range(x0, x1 + 1):
                dx, dy = x - cx, y - cy
                u = (dx * ca + dy * sa)
                v = (-dx * sa + dy * ca) / squash
                d = math.hypot(u, v)
                if d > r_max:
                    continue
                a = math.atan2(v, u)
                edge = radius * (1 + sum(amp * math.sin(k * a + ph) for k, amp, ph in harmonics))
                if d <= edge:
                    self.px[row + x] = value

    def ring(self, cx, cy, radius, width, seed, gaps=0):
        rng = random.Random(seed)
        harmonics = [(k, rng.uniform(-1, 1) * 0.04 / k, rng.uniform(0, math.tau)) for k in range(2, 6)]
        gap_angles = [rng.uniform(0, math.tau) for _ in range(gaps)]
        r_max = radius + width + 4
        for y in range(max(0, int(cy - r_max)), min(self.h, int(cy + r_max) + 1)):
            for x in range(max(0, int(cx - r_max)), min(self.w, int(cx + r_max) + 1)):
                dx, dy = x - cx, y - cy
                d = math.hypot(dx, dy)
                a = math.atan2(dy, dx)
                if any(abs(math.remainder(a - g, math.tau)) < 0.25 for g in gap_angles):
                    continue
                r = radius * (1 + sum(amp * math.sin(k * a + ph) for k, amp, ph in harmonics))
                # The stroke thins and thickens around the ring, like a brush.
                w = width * (0.6 + 0.4 * math.sin(a * 2 + seed))
                if abs(d - r) <= w / 2:
                    self.px[y * self.w + x] = 255

    def spike(self, cx, cy, angle, length, width):
        """A tapering spike from the centre (a star's point)."""
        ca, sa = math.cos(angle), math.sin(angle)
        reach = length + 2
        for y in range(max(0, int(cy - reach)), min(self.h, int(cy + reach) + 1)):
            for x in range(max(0, int(cx - reach)), min(self.w, int(cx + reach) + 1)):
                dx, dy = x - cx, y - cy
                along = dx * ca + dy * sa
                if along < 0 or along > length:
                    continue
                across = abs(-dx * sa + dy * ca)
                if across <= width * (1 - along / length) ** 1.3:
                    self.px[y * self.w + x] = 255


def ink_splash(c, ox, oy, f):
    t = f / (COLS - 1)
    cx, cy = ox + CELL / 2, oy + CELL / 2
    grow = math.sin(min(1.0, t * 2.2) * math.pi / 2)
    shrink = 1.0 - max(0.0, (t - 0.55) / 0.45) ** 1.5
    c.blob(cx, cy, 50 * grow * shrink + 4, 0.42, 11 + f // 3)
    for k in range(5):  # lobes, so the splat is never a plain disc
        a = k * math.tau / 5 + 0.4
        c.blob(cx + math.cos(a) * 40 * grow * shrink, cy + math.sin(a) * 40 * grow * shrink, 22 * grow * shrink + 1, 0.3, 30 + k)
    rng = random.Random(7)
    for k in range(11):
        a = rng.uniform(0, math.tau)
        speed = rng.uniform(60, 115)
        size = rng.uniform(6, 15)
        dist = speed * min(1.0, t * 1.6) ** 0.7
        r = size * (1.0 - t * 0.8)
        if r > 1.5:
            # Droplets stretch along their flight while moving fast.
            c.blob(cx + math.cos(a) * dist, cy + math.sin(a) * dist, r, 0.15, 100 + k, squash=0.55 if t < 0.5 else 1.0, angle=a + math.pi / 2)


def muzzle_star(c, ox, oy, f):
    t = f / (COLS - 1)
    cx, cy = ox + CELL / 2, oy + CELL / 2
    size = (1.0 - t) ** 1.2
    if size <= 0.02:
        return
    twist = 0.25 * t
    for k, length in enumerate((116, 52, 116, 52, 116, 52, 116, 52)):
        a = twist + k * math.pi / 4
        c.spike(cx, cy, a, length * size, 15 * size + 2)
    c.blob(cx, cy, 30 * size + 3, 0.12, 200 + f)


def parry_ring(c, ox, oy, f):
    t = f / (COLS - 1)
    cx, cy = ox + CELL / 2, oy + CELL / 2
    radius = 46 + 69 * (1 - (1 - t) ** 2)
    width = 15 * (1 - t) + 3
    c.ring(cx, cy, radius, width, 300 + f, gaps=0 if t < 0.4 else 3)
    # The clash: uneven splinters from the point of contact. The parry's hit-stop holds the first
    # frame, so it must not be a disc (until 0.15.1 it was, and every parry showed a blue ball).
    if f < 3:
        for k, length in enumerate((118, 58, 92, 50, 112, 64, 84, 48, 104)):
            c.spike(cx, cy, 0.35 + k * math.tau / 9 + 0.12 * (-1) ** k, length * (1 - 0.28 * f), 13 - 4 * f)


def spark(c, ox, oy, f):
    t = f / (COLS - 1)
    cx, cy = ox + CELL * 0.62, oy + CELL / 2
    pulse = 0.85 + 0.15 * math.sin(t * math.tau * 2)
    c.blob(cx, cy, 30 * pulse, 0.08, 400 + f)
    # The tail points left (the game turns the card so the tail trails the motion).
    for k in range(5):
        c.blob(cx - 30 - k * 16, cy + math.sin(f + k) * 3, 18 - k * 3.2, 0.2, 410 + k + f)


def write_png(path, w, h, px):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += px[y * w:(y + 1) * w]

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 0, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(data)


def main():
    c = Canvas(CELL * COLS, CELL * ROWS)
    for row, draw in enumerate((ink_splash, muzzle_star, parry_ring, spark)):
        for f in range(COLS):
            draw(c, f * CELL, row * CELL, f)
    write_png(OUT, c.w, c.h, c.px)
    print(f"{os.path.relpath(OUT)}: {c.w} x {c.h}")


if __name__ == "__main__":
    main()
