# What is older than the hall: a machine still running inside its stone. Copyright 2026-2027 Cinqic. All rights reserved.
#
# Markus, 2026-12-26: the whole map connected, mysterious, with a subtle touch of advanced technology.
# The Court's pillar is the heart. Lines of light run from it through every door to every room and landmark,
# and pulses travel outward along them, so the floor itself shows that the hall is one thing. The rest is
# quiet: dark glass where stone should be, cables along the vaults, halos nobody lit, a door that is not wood.
#
# Colours keep clear of what matters in a fight (Grade.hlsl): pale sea-green, amber and pale blossom; never the
# azure, emerald or crimson of the eyes and the parry.
import math

from undercroft_kit import *  # noqa: F401,F403
import undercroft_hall as hall
import undercroft_vault as vault

SEA, AMBER, BLOSSOM = 0.0, 1.0, 2.0
SHINE = {SEA: (0.16, 0.90, 0.82), AMBER: (1.0, 0.58, 0.20), BLOSSOM: (1.0, 0.50, 0.74)}
FLOOR = 1.3  # cm above the paving's top, under the carpets

# Where the lines run on the floor, from the heart outward (cm). Between them they reach all four doors, all
# four rooms, the Bridge, the Gallery and every tomb.
ROUTES = []
for _s in (-1, 1):
    ROUTES += [
        [(_s * 108, 128), (_s * 108, 930), (_s * 190, 1012), (_s * 190, 1250), (_s * 190, 1546)],                       # north door, round the pillar, to the tombs
        [(-128, _s * 108), (-930, _s * 108), (-1012, _s * 190), (-1250, _s * 190), (-1446, _s * 190)],                  # west door, to the tombs
        [(_s * 108, -128), (_s * 108, -930), (_s * 79, -959), (_s * 79, -1995)],                                       # south door, over the Bridge
        [(128, _s * 108), (1400, _s * 108), (1900, _s * 108), (1950, _s * 58), (1995, _s * 58)],                       # east door, through the Gallery
    ]
ROUTES += [
    [(-190, 1250), (-420, 1480), (-1120, 1480), (-1330, 1690), (-1478, 1690)],                                         # the Bell
    [(190, 1250), (420, 1480), (760, 1480), (1080, 1800), (1380, 1800), (1446, 1734)],                                 # the Stair
    [(-1250, -190), (-1250, -920), (-1680, -1350), (-1680, -1692)],                                                    # the Candles
    [(108, -930), (180, -1002), (700, -1002), (760, -1062), (760, -1250), (1130, -1620), (1576, -1620)],               # the Statue
    [(-1250, 190), (-1250, 1350), (-1120, 1480)],                                                                      # west to north
    [(1400, 108), (1400, 1000), (1600, 1200), (1600, 1446)],                                                           # east to north
    [(1400, -108), (1400, -560), (1840, -1000), (1840, -1560), (1784, -1616)],                                         # east to south
]


def ribbon(m, path, width, hue, seed, start=0.0, up=Z, z=FLOOR):
    """A strip of light along a path. UV0 = metres from the heart, across; UV1 = where it ends."""
    p = [vec(x, y, z) for x, y in path]
    total = start + sum(float(np.linalg.norm(b - a)) for a, b in zip(p, p[1:])) / 100
    sides = []
    for i in range(len(p)):
        ways = [unit(b - a) for a, b in ((p[i - 1], p[i]) if i else (p[0], p[1]), (p[i], p[i + 1]) if i + 1 < len(p) else (p[-2], p[-1]))]
        across = [np.cross(up, w) for w in ways]
        s = unit(across[0] + across[1])
        sides.append(s / max(0.3, float(np.dot(s, across[0]))) * width / 2)
    run = start
    for i in range(len(p) - 1):
        length = float(np.linalg.norm(p[i + 1] - p[i])) / 100
        m.face([p[i] - sides[i], p[i + 1] - sides[i + 1], p[i + 1] + sides[i + 1], p[i] + sides[i]], up,
               [(run, 0), (run + length, 0), (run + length, 1), (run, 1)], (total, 0), 1.0, seed, hue, GLOW)
        run += length
    return total


def disc(m, at, normal, r, hue, seed, mode=1.0, inner=0.0, segs=40):
    """A flat round of light; UV0 runs from its middle, -1 to 1."""
    c, n = np.asarray(at, float), unit(np.asarray(normal, float))
    u = unit(np.cross(Z, n)) if abs(n[2]) < 0.9 else X
    v = np.cross(n, u)
    ring = [(math.cos(math.tau * i / segs), math.sin(math.tau * i / segs)) for i in range(segs)]
    for (a0, b0), (a1, b1) in zip(ring, ring[1:] + ring[:1]):
        pts = [(a0 * inner, b0 * inner), (a0, b0), (a1, b1), (a1 * inner, b1 * inner)]
        if inner <= 0:
            pts = [(0.0, 0.0), (a0, b0), (a1, b1)]
        m.face([c + u * a * r + v * b * r for a, b in pts], n, pts, (r / 100, 0), mode, seed, hue, GLOW)


def panel(m, iron, f, x0, x1, z0, z1, d, hue, rng, frame=2.2, mode=1.0, power=0.0):
    """Dark glass with something moving in it, in a thin metal frame."""
    w, h = (x1 - x0) / 100, (z1 - z0) / 100
    m.face([f.at(x0, z0, d), f.at(x1, z0, d), f.at(x1, z1, d), f.at(x0, z1, d)], f.n, [(0, 0), (w, 0), (w, h), (0, h)], (w, h), mode, rng.random(), hue, GLOW)
    if frame > 0:
        for a, b, p, q in ((x0 - frame, x0, z0 - frame, z1 + frame), (x1, x1 + frame, z0 - frame, z1 + frame), (x0, x1, z0 - frame, z0), (x0, x1, z1, z1 + frame)):
            hall.fbox(iron, f, a, b, p, q, d - 1.0, d + 1.2, rng, 1.0, METAL)
    if power > 0:
        hall.LIGHTS.append({"kind": "area", "at": tuple(f.at((x0 + x1) / 2, (z0 + z1) / 2, d + 4)), "way": tuple(f.n), "size": (x1 - x0, z1 - z0), "color": SHINE[hue], "power": power})


def cable(m, a, b, sag, r, rng, steps=14):
    """A black cable hanging between two fixed ends."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    pts = [a + (b - a) * t - Z * sag * 4 * t * (1 - t) for t in (i / steps for i in range(steps + 1))]
    for p, q in zip(pts, pts[1:]):
        hall.rod(m, p, q, r, rng, 5, 0.5)


def heart(x, y, size, top, hue, rng, power):
    """Between a pillar's shafts, where there ought to be stone: glass."""
    glass, iron = mesh_of("Panels"), mesh_of("Iron")
    r = size / 2
    half = r * 0.96 * math.sin(math.pi / 8) - r * 0.17
    for k in range(8):
        a = math.tau * k / 8
        n, u = vec(math.cos(a), math.sin(a), 0), vec(-math.sin(a), math.cos(a), 0)
        f = Frame(vec(x, y, 0) + n * (r * 0.96 * math.cos(math.pi / 8)), u, n)
        panel(glass, iron, f, -half, half, 78, top - 66, 1.6, hue, rng, 1.8, power=power)


def lines():
    m, nodes, rng = mesh_of("Lines"), mesh_of("Holos"), rng_of("lines")
    reach = {}
    for route in ROUTES:
        start = reach.get(route[0], 0.0)
        at, run = route[0], start
        for a, b in zip(route, route[1:]):
            run += math.dist(a, b) / 100
            reach.setdefault(b, run)
        ribbon(m, route, 30, SEA, 0.5, start)
    starts = {r[0] for r in ROUTES[8:]}
    for x, y in starts | {r[-1] for r in ROUTES[8:10]}:
        disc(nodes, (x, y, FLOOR + 0.2), Z, 27, SEA, rng.random(), 2.0)
    for route in ROUTES:
        x, y = route[-1]
        px, py = route[-2]
        d = math.dist((x, y), (px, py))
        hall.glow((x - (x - px) / d * 26, y - (y - py) / d * 34, 40), SHINE[SEA], 9, 10)


def cables():
    m, iron, rng = mesh_of("Cables"), mesh_of("Iron"), rng_of("cables")
    # From the heart to the Court's four corners.
    for sx in (-1, 1):
        for sy in (-1, 1):
            for k in range(3):
                a = math.atan2(sy, sx) + (k - 1) * 0.16
                cable(m, (math.cos(a) * 126, math.sin(a) * 126, 470), (sx * 727 + sy * (k - 1) * 7, sy * 727 - sx * (k - 1) * 7, 402 + 5 * k), 46 + 24 * k, 2.4 - 0.4 * k, rng)
    # Along the outer walls above the string course, clipped to the stone, dropping to a box here and there.
    glass = mesh_of("Panels")
    for n, u, drops in ((-Y, X, (-1090, 640)), (Y, X, (-640, 1110)), (-X, Y, (-1420, 300)), (X, Y, (-640, 1120))):
        f = Frame(-n * 2000 - u * 2000, u, n)
        for k, r in enumerate((3.0, 1.9, 2.3)):
            z = 362 + k * 6.5
            for c in range(-1980, 1980, 220):
                if n[1] > 0.5 and c in (-1760, -1540):
                    continue  # the rose window
                p, q = f.at(c + 2000, z, 5.5), f.at(min(c + 220, 1980) + 2000, z, 5.5)
                cable(m, p, q, 2.5 + 2 * k, r, rng, 4)
                if k == 0:
                    hall.fbox(iron, f, c + 1997, c + 2003, 354, 384, 0, 9.5, rng, 1.0, METAL)
        for c in drops:
            x = c + 2000
            for k, r in enumerate((3.0, 1.9)):
                hall.rod(m, f.at(x - 6 + 11 * k, 362, 5.5), f.at(x - 6 + 11 * k, 204, 5.5), r, rng, 5, 0.5)
            hall.fbox(iron, f, x - 19, x + 19, 136, 206, 0, 13, rng, 1.0, METAL)
            panel(glass, iron, f, x - 13, x + 13, 156, 198, 13.6, AMBER, rng, 1.2, power=3.0)
            hall.fbox(iron, f, x - 13, x + 13, 143, 148, 12, 15, rng, 1.0, METAL)


def halos():
    m, rng = mesh_of("Holos"), rng_of("halos")
    # Behind the crowned figures in their niches, and round the great one in its room.
    for at, n in (((-867, 2098, 262), -Y), ((0, -2098, 262), Y), ((2098, 0, 262), -X), ((-2098, -867, 262), X)):
        disc(m, at, n, 62, SEA, rng.random(), 1.0)
    d = unit(vec(-1, 1, 0))
    disc(m, vec(1680, -1620, 438) - d * 46, d, 118, SEA, rng.random(), 1.0)
    hall.glow(vec(1680, -1620, 438) - d * 64, SHINE[SEA], 26, 30)
    # Round the heart, and under the Bell.
    disc(m, (0, 0, 520), Z, 236, SEA, 0.31, 3.0, inner=0.62, segs=64)
    disc(m, (-1650, 1650, 214), Z, 176, AMBER, 0.77, 3.0, inner=0.70, segs=56)
    hall.glow((-1650, 1650, 196), SHINE[AMBER], 70, 30)


def door(f, x):
    """At the top of the Stair: the door of whoever keeps this place. Petals fall there (motes())."""
    glass, iron, rng = mesh_of("Panels"), mesh_of("Iron"), rng_of("door")
    panel(glass, iron, f, x - 85, x + 85, 445, 616, -42, BLOSSOM, rng, 0.0, mode=2.0, power=260)


# Set by build_undercroft.py: where meshes and repeatable chance come from.
mesh_of = rng_of = None


def build():
    rng = rng_of("machine")
    heart(0, 0, 200, 470, SEA, rng, 8.0)
    heart(-1050, 0, 160, 470, AMBER, rng, 6.0)
    heart(0, 1050, 160, 470, AMBER, rng, 6.0)
    lines()
    cables()
    halos()
