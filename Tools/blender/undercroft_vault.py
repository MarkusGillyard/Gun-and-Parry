# The Undercroft's roof: fan vaults that spring from every shaft, pillar and corbel and close the hall.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
# Each support carries a cone of stone that rises and flattens as it leaves it. The ceiling anywhere is the
# lowest of the cones around, so cones always meet edge to edge: there is no gap to leave and no rib that
# ends in the air. Where a cone reaches its full height before it meets another, a flat of plain slabs
# closes the middle. The hall is five kinds of space with walls between them (region()); each has its own
# supports. ceiling(x, y) tells everything that hangs how long its chain must be.
import math

from undercroft_kit import *  # noqa: F401,F403

CAP = {"court": 800.0, "ring": 730.0, "east": 700.0, "room": 720.0}
OVERLAP = 26.0  # cm each cone runs on past the crease, behind its neighbour


def region(x, y):
    a, b = abs(x), abs(y)
    if max(a, b) < 822:
        return "court"
    if a > 1300 and b > 1300:
        return f"room{int(math.copysign(1, x))}{int(math.copysign(1, y))}"
    if x > 1300 and b < 1300:
        return "east"
    return "ring"


def cap_of(name):
    return CAP["room" if name.startswith("room") else name]


class Support:
    def __init__(self, name, x, y, r0, z0, reach):
        self.region, self.x, self.y, self.r0, self.z0, self.reach = name, x, y, r0, z0, reach
        self.cap = cap_of(name)

    def height(self, x, y):
        d = math.hypot(x - self.x, y - self.y)
        t = 1.0 - min(1.0, max(0.0, (d - self.r0) / (self.reach - self.r0)))
        return self.z0 + arch_height(t, self.cap - self.z0)


def supports():
    out = []
    both = (-1, 1)
    for sx in both:
        for sy in both:
            out.append(Support("court", sx * 733, sy * 733, 18, 392, 430))
            out.append(Support("ring", sx * 871, sy * 871, 20, 392, 520))
            room = f"room{sx}{sy}"
            out.append(Support(room, sx * 1297, sy * 1297, 44, 392, 430))
            out.append(Support("ring", sx * 1297, sy * 1297, 44, 392, 430))
            out.append(Support(room, sx * 1986, sy * 1986, 18, 392, 430))
            out.append(Support(room, sx * 1327, sy * 1531, 14, 392, 400))
            out.append(Support(room, sx * 1531, sy * 1327, 14, 392, 400))
            out.append(Support("ring", sx * 1273, sy * 1531, 14, 392, 430))
            out.append(Support("ring" if sx < 0 else "east", sx * 1531, sy * 1273, 14, 392, 430))
            if sx > 0:
                out.append(Support("east", 1303, sy * 1297, 44, 392, 430))
            out.append(Support(room, sx * 1306, sy * 1990, 20, 392, 430))
            out.append(Support(room, sx * 1990, sy * 1306, 20, 392, 430))
            out.append(Support("ring", sx * 1294, sy * 1990, 20, 392, 600))
            out.append(Support("ring" if sx < 0 else "east", sx * 1990, sy * 1294, 20, 392, 600 if sx < 0 else 430))
    for s in both:
        for e in both:
            out.append(Support("court", s * 269, e * 788, 14, 392, 430))
            out.append(Support("court", e * 788, s * 269, 14, 392, 430))
            out.append(Support("ring", s * 433, e * 1990, 20, 392, 620))
            out.append(Support("ring", s * 433, e * 850, 20, 392, 620))
        out.append(Support("ring", -1990, s * 433, 20, 392, 620))
        out.append(Support("ring", -850, s * 433, 20, 392, 620))
        out.append(Support("ring", 850, s * 433, 20, 392, 430))
        for y in (260, 780):
            out.append(Support("east", 1990, s * y, 20, 392, 430))
            out.append(Support("east", 1326, s * y, 20, 392, 430))
            out.append(Support("ring", 1274, s * y, 20, 392, 430))
    out.append(Support("court", 0, 0, 92, 476, 480))
    out.append(Support("ring", -1050, 0, 74, 476, 440))
    out.append(Support("ring", 0, 1050, 74, 476, 440))
    return out


ALL = supports()
BY = {}
for _s in ALL:
    BY.setdefault(_s.region, []).append(_s)


def ceiling(x, y):
    name = region(x, y)
    return min(s.height(x, y) for s in BY[name])


def corbel(m, x, y, rng, z=392.0, r=24.0):
    """Where a vault springs from a bare wall: a carved bracket."""
    turned(m, x, y, [(2, z - 78), (6, z - 70), (7, z - 58), (13, z - 40), (15, z - 34), (13, z - 30), (r - 2, z - 10), (r, z - 8), (r, z)], 10, rng)


def build(web, ribs, rng, steps=32, bands=7):
    every = 2  # a rib on each third line: 22.5 degrees apart
    for index, s in enumerate(ALL):
        others = [o for o in BY[s.region] if o is not s]
        ends = []
        for k in range(steps):
            t = math.tau * k / steps
            dx, dy = math.cos(t), math.sin(t)
            if region(s.x + dx * (s.r0 + 16), s.y + dy * (s.r0 + 16)) != s.region:
                ends.append(None)
                continue

            def open_(r):
                x, y = s.x + dx * r, s.y + dy * r
                if region(x, y) != s.region or max(abs(x), abs(y)) > 2001:
                    return "wall"
                h = s.height(x, y)
                for o in others:
                    if o.height(x, y) < h - 1e-6:
                        return o
                return None
            r, why = s.r0, "rim"
            while r < s.reach:
                step = min(20.0, s.reach - r)
                stop = open_(r + step)
                if stop is not None:
                    lo, hi = r, r + step
                    for _ in range(12):
                        mid = (lo + hi) / 2
                        got = open_(mid)
                        if got is None:
                            lo = mid
                        else:
                            hi, stop = mid, got
                    r, why = lo, stop
                    break
                r += step
                if step < 1e-6:
                    break
            ends.append((r, why, dx, dy))

        def at(e, share, past=0.0):
            r = s.r0 * 0.6 + (e[0] + past - s.r0 * 0.6) * share
            x, y = s.x + e[2] * r, s.y + e[3] * r
            return vec(x, y, s.height(x, y))
        for k in range(steps):
            a, b = ends[k], ends[(k + 1) % steps]
            if a is None or b is None:
                continue
            for i in range(bands):
                p = [at(a, i / bands, OVERLAP), at(b, i / bands, OVERLAP), at(b, (i + 1) / bands, OVERLAP), at(a, (i + 1) / bands, OVERLAP)]
                n = unit(np.cross(p[2] - p[0], p[3] - p[1]))
                n = -n if n[2] > 0 else n
                w, h = float(np.linalg.norm(p[3] - p[2])) / 100, float(np.linalg.norm(p[3] - p[0])) / 100
                if w < 0.03 or h < 0.03:
                    continue
                web.face(p, n, [(0, 0), (w, 0), (w, h), (0, h)], (w, h), tone_of(rng, 0.15), rng.random(), rng.random() * 0.7)
            # Beside a wall: the last line runs along it a hand's width off, so the cone is carried on into the stone.
            for e, short, side in ((a, b, 1), (b, a, -1)):
                if short[1] != "wall" or e[1] == "wall" and e[0] < short[0] * 2.05:
                    continue
                away = vec(-e[3], e[2], 0) * side
                inside = lambda q: region(q[0], q[1]) == s.region and max(abs(q[0]), abs(q[1])) <= 2001
                lines = []
                for i in range(13):
                    q = at(e, i / 12, OVERLAP)
                    far = next((d for d in range(4, 41, 4) if not inside(q + away * d)), None)
                    lines.append(None if far is None else (q, q + away * (far + 24)))
                for g, h2 in zip(lines, lines[1:]):
                    if g and h2:
                        p = [g[0], g[1], h2[1], h2[0]]
                        n = unit(np.cross(p[2] - p[0], p[3] - p[1]))
                        web.face(p, -n if n[2] > 0 else n, [(5, 5), (5.3, 5), (5.3, 5.3), (5, 5.3)], (FAR, FAR), 1.0, 0.5, 0.3)
            # The crease between two cones, and the rim of the flat, carry a rib of their own.
            if a[1] == "wall" or b[1] == "wall":
                continue
            theirs = a[1] if a[1] is b[1] or a[1] == b[1] else None
            if theirs == "rim" or (theirs is not None and theirs != "rim" and ALL.index(theirs) > index):
                p, q = at(a, 1.0), at(b, 1.0)
                along = q - p
                if float(np.linalg.norm(along)) > 4:
                    e = unit(along) * 3
                    rib(ribs, [p - e, q + e], unit(vec(-along[1], along[0], 0)), 15, 15, rng)
        for k in range(0, steps, every):
            e = ends[k]
            if e is None or e[0] - s.r0 < 40:
                continue
            path = [at(e, i / 12) for i in range(13)]
            rib(ribs, path, unit(vec(-e[3], e[2], 0)), 13, 17, rng, stone=70)
    # A second skin a little above, behind every crease, so no seam between two cones is ever open.
    cell = 40
    for x in range(-2000, 2000, cell):
        for y in range(-2000, 2000, cell):
            name = region(x + cell / 2, y + cell / 2)
            at = [(x, y), (x + cell, y), (x + cell, y + cell), (x, y + cell)]
            z = [min(s.height(px, py) for s in BY[name]) + 12 for px, py in at]
            if max(z) - min(z) > 24 or min(z) > cap_of(name) + 11:
                z = [cap_of(name) + 9] * 4  # too steep to follow closely, or a flat: a level lid
            p = [vec(px, py, h) for (px, py), h in zip(at, z)]
            n = unit(np.cross(p[2] - p[0], p[3] - p[1]))
            web.face(p, -n if n[2] > 0 else n, [(0, 0), (0.4, 0), (0.4, 0.4), (0, 0.4)], (FAR, FAR), 0.8, 0.5, 0.4)
    # The flats.
    cell = 50
    for x in range(-2000, 2000, cell):
        for y in range(-2000, 2000, cell):
            cx, cy = x + cell / 2, y + cell / 2
            name = region(cx, cy)
            z = cap_of(name)
            if max(ceiling(px, py) if region(px, py) == name else 0 for px in (x, cx, x + cell) for py in (y, cy, y + cell)) < z - 2:
                continue
            p = [vec(x, y, z), vec(x + cell, y, z), vec(x + cell, y + cell, z), vec(x, y + cell, z)]
            u, v = (x % 100) / 100, (y % 100) / 100
            web.face(p, -Z, [(u, v), (u + 0.5, v), (u + 0.5, v + 0.5), (u, v + 0.5)], (1.0, 1.0), 1.0, abs(math.sin((x // 100) * 12.9 + (y // 100) * 78.2)) % 1, 0.4)
