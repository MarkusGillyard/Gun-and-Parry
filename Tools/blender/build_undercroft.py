# Builds the Undercroft (First Direction sections 12 and 14) in stone, from this script alone.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/build_undercroft.py      -> SourceArt/Undercroft/*.fbx
#   Tools/ue.sh editor_py Tools/editor/build_undercroft.py
#
# The layout is the greybox's (Tools/editor/build_game.py), which stays underneath as the invisible
# collision: walls, cover, the Pit and the ink pools are exactly where they were tested. This script only
# decides what they look like, in the game's own coordinates, so every mesh is placed at the origin.
#
#   Lamp Court   a chapter house: a clustered pillar whose ribs fan out to the walls, ringed paving
#   the ring     bays with niches, wall shafts and ribs; four corner rooms behind pointed doors
#   the Gallery  an arcade with a low vault and a drain
#   the Pit      ashlar sides and a one-arch bridge
#   landmarks    the cracked bell, the stair to a dark door, the candle shrine under its rose window,
#                the broken faceless man looking up
#
# Needs SourceArt/Shadow/SK_Shadow.fbx (build_shadow.py) for the statue, the tombs' effigies and the
# figures in the niches: they are the Shadow's own body, in stone.
import json
import math
import os
import random
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import shadow_anim  # noqa: E402
from undercroft_kit import *  # noqa: E402,F401,F403

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "SourceArt", "Undercroft")
SHADOW = os.path.join(REPO, "SourceArt", "Shadow", "SK_Shadow.fbx")

H, COURT, DOOR, T = 2000.0, 800.0, 250.0, 40.0
TOP = 900.0          # how high the walls go before the dark has them
LOW = 352.0          # below this the stone casts shadows; above it is only seen
SPRING, RISE = 392.0, 215.0  # every door's arch: clear of the highest bounce
PIT = (-600.0, -1850.0, 600.0, -1150.0)
DEEP = -160.0
SEED = 1222

meshes = {}


def mesh(name):
    if name not in meshes:
        meshes[name] = Mesh("SM_UC_" + name)
    return meshes[name]


def rng_for(name):
    return random.Random(f"{SEED}:{name}")


# ---- Walls ----

STRING = [(1.0, 330.0), (4.0, 332.0), (9.0, 339.0), (9.0, 345.0), (5.0, 348.0), (1.0, 352.0)]
PLINTH = [(9.0, 44.0), (9.0, 48.0), (6.0, 52.0), (1.5, 57.0)]


def wall_face(low, high, f, width, rng, openings=(), base=0.0, plinth=True, string=True, tone=1.0):
    """One dressed face: plinth, field, string course, and the tall upper wall going into the dark."""
    z = base
    if plinth:
        for s0, s1 in free(0, width, [g for o in openings for g in o.gap(0, 44)]):
            points = cuts(s0, s1, (110, 170), rng)
            for p, q in zip(points, points[1:]):
                slab(low, f, p, q, 0, 44, 9.0, rng, tone_of(rng, 0.08, tone), sides=9.0, side_style=DRESSED)
        moulding(low, f, 0, width, PLINTH, rng, tone, openings)
        z = 57.0
    courses(low, f, 0, width, z, 330.0 if string else LOW, rng, openings=openings, base=tone)
    if string:
        moulding(low, f, 0, width, STRING, rng, tone, openings)
    courses(high, f, 0, width, LOW, TOP, rng, course=58.0, lengths=(80, 150), openings=openings, base=tone, grey=0.18)
    for o in openings:
        if o.ring > 0:
            arch_face(high if o.spring > 300 else low, f, o, rng, TOP if o.spring > 300 else 330.0, tone=tone)


def niche(low, f, c, rng, half=72.0, sill=57.0, spring=212.0, rise=92.0, depth=44.0, back=0.07):
    """A pointed recess in a wall. Returns the arch (to cut the courses) and where its floor is."""
    arch = Arch(c, half, spring, rise, sill, ring=20.0, point=0.45)
    inner = Frame(f.at(0, 0, -depth), f.u, f.n, f.v)
    # The back wall, seen through the arch: a plain sheet of smaller courses.
    courses(low, inner, c - half - 4, c + half + 4, sill, spring + rise + 4, rng, course=36, lengths=(45, 80), out=(0, 1.0), grey=0.2, base=back)
    arch_soffit(low, f, arch, -depth, 0.0, rng, stones=9, tone=max(0.3, back), course=38)
    g = Frame(f.at(c - half - 6, sill, -depth), f.u, f.v, f.n)
    slab(low, g, 0, 2 * half + 12, 0, depth + 8, 0.0, rng, 1.0, sides=0)
    return arch, f.at(c, sill, -depth * 0.5)


def candle(m, flames, x, y, z, height, rng, r=2.6):
    turned(m, x, y, [(r * 1.5, z), (r * 1.6, z + 1.0), (r * 1.05, z + 2.2), (r, z + height * 0.55), (r * 1.12, z + height * 0.6),
                     (r * 0.98, z + height * 0.68), (r * 1.06, z + height), (0, z + height - 0.6)], 7, rng, 1.0, CARVED, lined=False)
    flame(flames, x, y, z + height, rng)


def flame(m, x, y, z, rng, size=1.0):
    """A teardrop of light: V runs up it, so the material can sway the tip."""
    seed = rng.random()
    shape = [(0.4, 0.0), (1.7, 1.8), (1.9, 3.2), (1.2, 6.0), (0.4, 9.0), (0.0, 11.5)]
    segs = 6
    for (r0, z0), (r1, z1) in zip(shape, shape[1:]):
        for i in range(segs):
            t0, t1 = math.tau * i / segs, math.tau * (i + 1) / segs
            p = [vec(x + math.cos(t) * r * size, y + math.sin(t) * r * size, z + 1.0 + h * size) for t, r, h in ((t0, r0, z0), (t1, r0, z0), (t1, r1, z1), (t0, r1, z1))]
            uv = [(0, z0 / 11.5), (1, z0 / 11.5), (1, z1 / 11.5), (0, z1 / 11.5)]
            mid = vec(math.cos((t0 + t1) / 2), math.sin((t0 + t1) / 2), 0.2)
            m.face(p if r1 > 0.01 else p[:3], mid, uv if r1 > 0.01 else uv[:3], (1, 1), 1.0, seed, 1.0, GLOW)


def candles(m, flames, centre, spread_x, spread_y, count, rng, z=0.0, tall=(8, 34)):
    placed = []
    for _ in range(count * 12):
        if len(placed) == count:
            break
        x, y = centre[0] + rng.uniform(-1, 1) * spread_x, centre[1] + rng.uniform(-1, 1) * spread_y
        if all(math.hypot(x - a, y - b) > 8.5 for a, b in placed):
            placed.append((x, y))
            candle(m, flames, x, y, z, rng.uniform(*tall), rng, rng.uniform(2.2, 3.4))


def outer_walls(bodies):
    rib_mesh, flames, props = mesh("Ribs"), mesh("Flames"), mesh("Niches")
    # What stands in each bay's niche, by wall and bay (positions along the wall: -1650, -867, 0, 867, 1650).
    plan = {
        "N": ["candles", "figure", "candles", "empty", "empty"],
        "S": ["rose", "candles", "figure", "empty", "candles"],
        "E": ["candles", "empty", "figure", "candles", "stair"],
        "W": ["candles", "figure", "empty", "candles", "candles"],
    }
    at = [-1650.0, -867.0, 0.0, 867.0, 1650.0]
    for side, (n, u) in {"N": (-Y, X), "S": (Y, X), "E": (-X, Y), "W": (X, Y)}.items():
        rng = rng_for("outer" + side)
        low, high = mesh("Outer%s_Low" % side), mesh("Outer%s_High" % side)
        f = Frame(-n * H - u * H, u, n)
        openings = []
        for c, what in zip(at, plan[side]):
            x = c + H
            if what == "rose":
                # A wide dark apse behind the candle shrine, so its flames have something to burn against.
                arch, _ = niche(low, f, x, rng, half=186, sill=57, spring=200, rise=104, back=0.05)
                openings.append(arch)
                continue
            if what == "stair":
                # The Stair climbs to a dark door above the string course.
                door = Arch(x + 25, 85, 445 + 165, 100, sill=445, ring=26, point=0.5)
                back = Frame(f.at(0, 0, -70), f.u, f.n)
                back_z = 445
                p = [back.at(x - 70, back_z), back.at(x + 120, back_z), back.at(x + 120, 730), back.at(x - 70, 730)]
                high.face(p, f.n, [(5, 5)] * 4, (FAR, FAR), 1.0, 0.5, 0, INK)
                arch_soffit(high, f, door, -70.0, 0.0, rng, stones=9, tone=1.0)
                openings.append(door)
                continue
            arch, floor = niche(low, f, x, rng)
            openings.append(arch)
            if what == "candles":
                spread = (52.0, 12.0) if abs(u[0]) > 0.5 else (12.0, 52.0)
                candles(props, flames, floor, spread[0], spread[1], rng.randint(6, 9), rng, z=floor[2])
            elif what == "figure":
                verts, polys, normals = bodies["mourner"]
                solid(props, verts, polys, normals, floor - Z * 2, math.atan2(n[1], n[0]) - math.pi / 2, 1.0, 0.95)
        rings = [o for o in openings]
        wall_face(low, high, f, 2 * H, rng, openings=rings)
        # Shafts between the bays, carrying the ribs.
        for c in (-1300.0, -433.0, 433.0, 1300.0):
            p = f.at(c + H, 0, 7.0)
            shaft(low, p[0], p[1], 13.0, 9.0, SPRING, rng)
        if side == "S":
            rose(high, mesh("Flames"), f, -1650.0 + H, 470.0, rng)


def rose(m, glow, f, c, z, rng, r=112.0):
    """A wheel of tracery with light behind it, over the candle shrine."""
    segs = 48
    ring = lambda radius, d: [f.at(c + math.cos(math.tau * i / segs) * radius, z + math.sin(math.tau * i / segs) * radius, d) for i in range(segs)]
    disc = ring(r, 3.0)
    glow.face(disc, f.n, [(0.5, 0.5)] * segs, (1, 1), 0.8, 0.3, 0.0, GLOW)

    def band(r0, r1, d, tone=1.0, style=DRESSED):
        a, b, back = ring(r0, d), ring(r1, d), ring(r0, 2.0)
        for i in range(segs):
            j = (i + 1) % segs
            m.face([a[i], a[j], b[j], b[i]], f.n, [(0, 0), (0.3, 0), (0.3, 0.2), (0, 0.2)], (FAR if i % 4 else 0.3, FAR), tone, rng.random(), 0.2, style)
            m.face([a[i], a[j], back[j], back[i]], f.n * 0.1 - (a[i] - f.at(c, z, d)), [(5, 5)] * 4, (FAR, FAR), tone, 0.5, 0, INK)
    band(r - 6, r + 26, 9.0)
    band(r * 0.60, r * 0.60 + 7, 6.0, 1.0, INK)
    band(r * 0.17, r * 0.17 + 9, 6.0, 1.0, INK)
    for k in range(12):
        t = math.tau * k / 12
        d, s = f.u * math.cos(t) + Z * math.sin(t), -f.u * math.sin(t) + Z * math.cos(t)
        o = f.at(c, z, 6.0)
        m.face([o + d * r * 0.2 - s * 3, o + d * (r - 3) - s * 3, o + d * (r - 3) + s * 3, o + d * r * 0.2 + s * 3], f.n, [(5, 5)] * 4, (FAR, FAR), 1.0, 0.5, 0, INK)
        # A small arch between each pair of spokes: a leaf-shaped cusp in ink.
        t2 = t + math.tau / 24
        d, s = f.u * math.cos(t2) + Z * math.sin(t2), -f.u * math.sin(t2) + Z * math.cos(t2)
        for a, b in (((0.70, 0.0), (0.97, 0.21)), ((0.70, 0.0), (0.97, -0.21))):
            p, q = o + d * r * a[0], o + d * r * b[0] + s * r * b[1]
            w = unit(np.cross(q - p, f.n)) * 2.4
            m.face([p - w, q - w, q + w, p + w], f.n, [(5, 5)] * 4, (FAR, FAR), 1.0, 0.5, 0, INK)


def court():
    low, high = mesh("Court_Low"), mesh("Court_High")
    rng = rng_for("court")
    door = lambda c: Arch(c, DOOR, SPRING, RISE, ring=36)
    for n, u in ((Y, X), (-Y, X), (X, Y), (-X, Y)):
        inner = Frame(n * COURT - u * COURT, u, -n)
        outer = Frame(n * (COURT + T) - u * COURT, u, n)
        width = 2 * COURT
        for f, depth in ((inner, 11.0), (outer, 11.0)):
            blind = []
            for c in (COURT - 455, COURT + 455):
                arch, floor = niche(low, f, c, rng, half=58, spring=205, rise=84, depth=depth, back=0.3)
                blind.append(arch)
            wall_face(low, high, f, width, rng, openings=[door(COURT)] + blind)
        arch_soffit(low, inner, door(COURT), -T, 0.0, rng, stones=13, course=48)
        for side in (-1, 1):
            # A colonette either side of each door, inside and out.
            for f, d in ((inner, 8.0), (outer, 8.0)):
                p = f.at(COURT + side * (DOOR + 19), 0, d)
                shaft(low, p[0], p[1], 9.0, 9.0, SPRING, rng)
            # The wall shafts the ring's ribs stand on.
            p = outer.at(COURT + side * 433, 0, 7.0)
            if side * 433 != 0:
                shaft(low, p[0], p[1], 13.0, 9.0, SPRING, rng)
    # The four corners, bevelled at 45 degrees inside and out.
    for cx in (-COURT, COURT):
        for cy in (-COURT, COURT):
            for k in range(4):
                a = math.pi / 4 + k * math.pi / 2
                n = vec(math.cos(a), math.sin(a), 0)
                u = vec(-math.sin(a), math.cos(a), 0)
                if abs(cx + n[0] * 90) > COURT + T and abs(cy + n[1] * 90) < COURT or abs(cx + n[0] * 90) < COURT and abs(cy + n[1] * 90) > COURT + T:
                    continue  # buried in the walls
                f = Frame(vec(cx, cy, 0) + n * 90 - u * 90, u, n)
                wall_face(low, high, f, 180, rng)
                p = f.at(90, 0, 8.0)
                shaft(low, p[0], p[1], 14.0, 9.0, SPRING, rng)


def rooms():
    for sx in (-1, 1):
        for sy in (-1, 1):
            name = {(-1, 1): "Bell", (1, 1): "Stair", (-1, -1): "Candle", (1, -1): "Statue"}[(sx, sy)]
            rng = rng_for("room" + name)
            low, high = mesh(f"Room{name}_Low"), mesh(f"Room{name}_High")
            for along, across in ((vec(0, sy, 0), vec(sx, 0, 0)), (vec(sx, 0, 0), vec(0, sy, 0))):
                # From the partition's corner out to the outer wall: 2.5 m of wall, then the door.
                start = across * 1300 + along * 1300
                arch = Arch(475.0, 225.0, SPRING, RISE, ring=34)
                room = Frame(start + across * T / 2, along, across)
                ring = Frame(start - across * T / 2, along, -across)
                for f in (room, ring):
                    wall_face(low, high, f, 700, rng, openings=[arch])
                    p = f.at(250 - 19, 0, 7.0)
                    shaft(low, p[0], p[1], 9.0, 9.0, SPRING, rng)
                arch_soffit(low, room, arch, -T, 0.0, rng, stones=12, course=48)
            # A round pier hides the corner where the two partitions meet.
            x, y = sx * 1297, sy * 1297
            turned(low, x, y, [(40, 0), (41, 34), (36, 40), (37, 46), (31, 57)], 12, rng)
            turned(low, x, y, [(30, z) for z in cuts(57, 352, (52, 70), rng)], 12, rng)
            turned(low, x, y, [(30, 352), (34, 356), (31, 362), (44, 386), (47, 388), (47, SPRING)], 12, rng)
            turned(high, x, y, [(30, z) for z in (SPRING, 460, 530, 600, 700, 800, TOP)], 12, rng)


def ribs():
    """The vaults: ribs over the ring, crossed ribs in the rooms, a fan over the Lamp Court."""
    m = mesh("Ribs")
    rng = rng_for("ribs")
    z = SPRING
    for c in (-433.0, 433.0):
        rib(m, arch_path((c, 847, z), (c, 1993, z), 330), X, 26, 30, rng)
        rib(m, arch_path((c, -847, z), (c, -1993, z), 330), X, 26, 30, rng)
        rib(m, arch_path((-847, c, z), (-1993, c, z), 330), Y, 26, 30, rng)
        rib(m, arch_path((1318, c * 0.6, z), (1993, c, z), 250), Y, 26, 30, rng)
    for sx in (-1, 1):
        for sy in (-1, 1):
            a, b = vec(sx * 872, sy * 872, z), vec(sx * 1290, sy * 1290, z)
            rib(m, arch_path(a, b, 210), unit(vec(-sy, sx, 0)), 26, 30, rng)
            # The corner room's cross: from the pier to the far corner, and between the two doors.
            rib(m, arch_path((sx * 1310, sy * 1310, z), (sx * 1990, sy * 1990, z), 330), unit(vec(-sy, sx, 0)), 26, 30, rng)
            rib(m, arch_path((sx * 1990, sy * 1310, z), (sx * 1310, sy * 1990, z), 330), unit(vec(sy, sx, 0)), 26, 30, rng)
    # The Lamp Court's fan: from the pillar to the corners and to both sides of every door.
    fan = mesh("Fan")
    ends = [(sx * 736, sy * 736) for sx in (-1, 1) for sy in (-1, 1)]
    for s in (-1, 1):
        ends += [(s * 269, 792), (s * 269, -792), (792, s * 269), (-792, s * 269)]
    for x, y in ends:
        d = unit(vec(x, y, 0))
        rib(fan, arch_path(d * 82 + Z * 470, (x, y, z), 360, n=24), unit(vec(-y, x, 0)), 24, 32, rng)


def clustered(m, high, x, y, size, rng, top=470.0, fan=0):
    """A pillar of eight shafts around an eight-sided core."""
    r = size / 2
    turned(m, x, y, [(r * 1.22, 0), (r * 1.22, 30), (r * 1.14, 38), (r * 1.14, 44), (r * 1.04, 54)], 8, rng, smooth=False, turn=math.pi / 8)
    turned(m, x, y, [(r * 0.96, z) for z in cuts(54, top - 40, (52, 66), rng)], 8, rng, smooth=False, turn=math.pi / 8)
    for k in range(8):
        a = math.tau * k / 8 + math.pi / 8
        shaft(m, x + math.cos(a) * r * 0.98, y + math.sin(a) * r * 0.98, r * 0.15, 54, top - 36, rng, segs=7)
    turned(m, x, y, [(r * 0.96, top - 40), (r * 1.14, top - 34), (r * 1.08, top - 28), (r * 1.34, top - 6), (r * 1.4, top - 5), (r * 1.4, top + 6)], 8, rng, smooth=False, turn=math.pi / 8)
    turned(high, x, y, [(r * 0.8, z) for z in (top + 6, 560, 640, 760, TOP)], 8, rng, smooth=False, turn=math.pi / 8)
    for k in range(fan):
        a = math.tau * k / fan + math.pi / 8
        d = vec(math.cos(a), math.sin(a), 0)
        path = [vec(x, y, 0) + d * (r * 0.8 + 250 * (1 - math.cos(t))) + Z * (top + 290 * math.sin(t)) for t in (math.pi / 2 * i / 12 for i in range(13))]
        rib(high, path, vec(-d[1], d[0], 0), 18, 24, rng)


def gallery():
    low, high = mesh("Gallery_Low"), mesh("Gallery_High")
    rng = rng_for("gallery")
    columns = [-780.0, -260.0, 260.0, 780.0]
    for y in columns:
        turned(low, 1300, y, [(33, 0), (33, 22), (30, 28), (32, 34), (27, 44)], 8, rng, smooth=False, turn=math.pi / 8)
        turned(low, 1300, y, [(24, z) for z in cuts(44, 262, (52, 66), rng)], 12, rng)
        turned(low, 1300, y, [(24, 262), (28, 266), (25, 271), (34, 290), (36, 292), (36, 302)], 8, rng, smooth=False, turn=math.pi / 8)
    bays = [Arch(1300 + c, 236.0, 300.0, 178.0, ring=26, point=0.25) for c in (-1040, -520, 0, 520, 1040)]
    for f in (Frame((1320, -1300, 0), Y, X), Frame((1280, -1300, 0), Y, -X)):
        courses(high, f, 0, 2600, 300, TOP, rng, course=54, lengths=(70, 130), openings=bays)
        for arch in bays:
            arch_face(high, f, arch, rng, TOP, stones=13)
    for arch in bays:
        arch_soffit(high, Frame((1320, -1300, 0), Y, X), arch, -T, 0.0, rng, stones=13, jambs=False)
    # The two ends: a pointed door from wall to wall.
    for y, n in ((-1300.0, -Y), (1300.0, Y)):
        f = Frame((840, y, 0), X, n)
        arch = Arch(230, 226, 300, 172, ring=26, point=0.25)
        courses(high, f, 0, 460, 300, TOP, rng, course=54, openings=[arch])
        arch_face(high, f, arch, rng, TOP, stones=11)
        arch_soffit(high, f, arch, -T, 0.0, rng, stones=11, jambs=False)
    # The low vault: plain, dim webs between ribs.
    n = 18
    curve = [(840 + 230 + x, 316 + z) for x, z in arch_points(230, 172, n, 0.25)]
    for y0, y1 in zip([-1300] + columns, columns + [1300]):
        for (x0, z0), (x1, z1) in zip(curve, curve[1:]):
            nrm = unit(vec(z1 - z0, 0, -(x1 - x0)))
            nrm = nrm if nrm[2] <= 0 else -nrm
            parts = cuts(y0, y1, (90, 140), rng)
            for a, b in zip(parts, parts[1:]):
                w, h = (b - a) / 100, math.hypot(x1 - x0, z1 - z0) / 100
                high.face([vec(x0, a, z0), vec(x0, b, z0), vec(x1, b, z1), vec(x1, a, z1)], nrm, [(0, 0), (w, 0), (w, h), (0, h)], (w, h), 0.55, rng.random(), rng.random())
    for y in columns:
        rib(high, [vec(x, y, z) for x, z in [(840 + 230 + x, 300 + z) for x, z in arch_points(226, 172, 18, 0.25)]], Y, 24, 26, rng)


def floors():
    x0, y0, x1, y1 = PIT
    c = 18.0  # the kerb round the Pit covers the paving's edge
    for name, (a, b, p, q) in {"FloorS": (-H, -H, H, y0 - c), "FloorN": (-H, 0, H, H), "FloorSW": (-H, y0 - c, x0 - c, 0), "FloorSE": (x1 + c, y0 - c, H, 0),
                               "FloorC": (x0 - c, y1 + c, x1 + c, 0)}.items():
        m, rng = mesh(name), rng_for(name)
        f = Frame((0, 0, 0), X, Z, Y)
        rows = cuts(b, q, (92, 128), rng)
        for r0, r1 in zip(rows, rows[1:]):
            points = cuts(a, p, (85, 185), rng, rng.uniform(50, 180))
            for s0, s1 in zip(points, points[1:]):
                slab(m, f, s0, s1, r0, r1, -rng.uniform(0.2, 1.4), rng, tone_of(rng, 0.10), sides=2.5)
    # The Lamp Court's paving: rings round the pillar, a dark band at the edge and a star of darker
    # stones pointing at the doors.
    m, rng = mesh("CourtFloor"), rng_for("CourtFloor")
    rings = [118, 170, 235, 305, 380, 455, 535, 615, 690, 712, 768]
    for k, (r0, r1) in enumerate(zip(rings, rings[1:])):
        count = max(12, round(math.tau * (r0 + r1) / 2 / (96 if k != 8 else 60)) // 4 * 4)
        turn = (k % 2) * math.pi / count
        band = k == 8
        for i in range(count):
            t0, t1 = turn + math.tau * i / count, turn + math.tau * (i + 1) / count
            mid = (t0 + t1) / 2
            ray = abs(((mid + math.pi / 4) % (math.pi / 2)) - math.pi / 4) * (r0 + r1) / 2
            tone = 0.03 if band else 0.16 if ray < 52 and 0 < k < 8 else tone_of(rng, 0.05)
            z = 0.35 - rng.uniform(0, 0.25)
            steps = max(1, math.ceil((t1 - t0) / 0.12))
            w, h = (t1 - t0) * (r0 + r1) / 200, (r1 - r0) / 100
            seed, wear = rng.random(), rng.random()
            for s in range(steps):
                a, b = t0 + (t1 - t0) * s / steps, t0 + (t1 - t0) * (s + 1) / steps
                p = [vec(math.cos(t) * r, math.sin(t) * r, z) for t, r in ((a, r0), (b, r0), (b, r1), (a, r1))]
                m.face(p, Z, [(w * s / steps, 0), (w * (s + 1) / steps, 0), (w * (s + 1) / steps, h), (w * s / steps, h)], (w, h), tone, seed, wear)
    # The Gallery's drain: iron grates down the middle.
    m, rng = mesh("Drain"), rng_for("Drain")
    f = Frame((0, 0, 0), X, Z, Y)
    for i in range(16):
        y = -1200 + i * 160
        slab(m, f, 1042, 1098, y - 34, y + 34, 0.3, rng, 0.9, 0.0, sides=0)
        for k in range(5):
            slab(m, f, 1048, 1092, y - 28 + k * 12, y - 21 + k * 12, 0.45, rng, 1.0, 0.0, INK, sides=0)


def pit_and_bridge():
    m, rng = mesh("Pit"), rng_for("pit")
    x0, y0, x1, y1 = PIT
    f = Frame((0, 0, DEEP), X, Z, Y)
    rows = cuts(y0, y1, (92, 128), rng)
    for r0, r1 in zip(rows, rows[1:]):
        points = cuts(x0, x1, (85, 185), rng, rng.uniform(50, 180))
        for s0, s1 in zip(points, points[1:]):
            slab(m, f, s0, s1, r0, r1, -rng.uniform(0, 1.2), rng, tone_of(rng, 0.12), sides=2)
    for o, u, n, w in (((x0, y0, 0), X, Y, x1 - x0), ((x0, y1, 0), X, -Y, x1 - x0), ((x0, y0, 0), Y, X, y1 - y0), ((x1, y0, 0), Y, -X, y1 - y0)):
        g = Frame(o, u, n)
        courses(m, g, 0, w, DEEP, -14, rng, course=36, lengths=(60, 120), out=(0, 1.5))
        moulding(m, g, 0, w, [(0.5, -14), (4, -12), (4, 0.3)], rng, ends=False)
    # The kerb: long stones flush with the paving.
    top = Frame((0, 0, 0), X, Z, Y)
    k = 46.0
    for a, b, p, q, along in ((x0 - k, y0 - k, x1 + k, y0 + 4, 0), (x0 - k, y1 - 4, x1 + k, y1 + k, 0), (x0 - k, y0 + 4, x0 + 4, y1 - 4, 1), (x1 - 4, y0 + 4, x1 + k, y1 - 4, 1)):
        points = cuts(b if along else a, q if along else p, (110, 170), rng)
        for s0, s1 in zip(points, points[1:]):
            box_ = (a, p, s0, s1) if along else (s0, s1, b, q)
            slab(m, top, box_[0], box_[1], box_[2], box_[3], 0.3, rng, 0.6, sides=0)
    # The bridge: one flat arch, a paved deck and parapets with small pierced arches.
    m, rng = mesh("Bridge"), rng_for("bridge")
    length = y1 - y0
    points = cuts(y0 - k + 2, y1 + k - 2, (52, 74), rng)
    for s0, s1 in zip(points, points[1:]):
        mid = rng.uniform(-30, 30)
        slab(m, top, -100, mid, s0, s1, 0.7, rng, tone_of(rng, 0.1), sides=1)
        slab(m, top, mid, 100, s0, s1, 0.7, rng, tone_of(rng, 0.1), sides=1)
    arch = Arch(length / 2, length / 2 - 30, DEEP, 118, sill=DEEP, ring=18, point=0.05)
    for x, n in ((-104.0, -X), (104.0, X)):
        g = Frame((x, y0, 0), Y, n)
        courses(m, g, 0, length, DEEP, -8, rng, course=30, lengths=(50, 100), openings=[arch])
        arch_face(m, g, arch, rng, -8, out=3, stones=19)
        moulding(m, g, 0, length, [(0.5, -10), (6, -6), (6, 2), (3, 6)], rng, ends=False)
        side = n[0]
        wall = Frame((side * 90, y0, 0), Y, -n)
        outside = Frame((side * 106, y0, 0), Y, n)
        for h in (wall, outside):
            parts = cuts(0, length, (84, 118), rng)
            for p, q in zip(parts, parts[1:]):
                slab(m, h, p, q, 0.7, 50, 0, rng, tone_of(rng, 0.08), sides=0)
                for c in ((p * 0.72 + q * 0.28), (p * 0.28 + q * 0.72)):
                    ink_arch(m, h, c, 13, 12, 43)
        cap = [(0.0, 50), (3.0, 52), (3.0, 57), (0.0, 61)]
        for h in (wall, outside):
            moulding(m, h, 0, length, cap, rng, ends=False)
        slab(m, Frame((0, y0, 61), Y, Z, X), 0, length, min(side * 90, side * 106), max(side * 90, side * 106), 0, rng, sides=0)
        for y in (y0 - 10, y0 + length / 3, y0 + length * 2 / 3, y1 + 10):
            cx = side * 98
            box(m, cx - 13, y - 13, 0, cx + 13, y + 13, 70, rng)
            turned(m, cx, y, [(21, 70), (22, 74), (19, 77), (0.0, 94)], 4, rng, smooth=False, turn=math.pi / 4)
    arch_soffit(m, Frame((104, y0, 0), Y, X), arch, -208.0, 0.0, rng, stones=19, jambs=False)


# ---- Things in the rooms ----

def panels(m, f, width, z0, z1, rng, pitch=46.0, half=15.0):
    """A row of small ink arches along a face: blind arcading."""
    n = max(1, int(width / pitch))
    for i in range(n):
        ink_arch(m, f, width * (i + 0.5) / n, half, z0, z1)


def tomb(x0, y0, x1, y1, bodies, rng, effigy=True):
    """A sarcophagus: stepped base, arcaded chest, a chamfered lid and whoever lies on it."""
    m = mesh("Tombs")
    x0, x1, y0, y1 = x0 + 2, x1 - 2, y0 + 2, y1 - 2
    box(m, x0, y0, 0, x1, y1, 14, rng)
    i = 7
    for o, u, n, w in (((x0 + i, y0 + i, 0), X, -Y, x1 - x0 - 2 * i), ((x0 + i, y1 - i, 0), X, Y, x1 - x0 - 2 * i),
                       ((x0 + i, y0 + i, 0), Y, -X, y1 - y0 - 2 * i), ((x1 - i, y0 + i, 0), Y, X, y1 - y0 - 2 * i)):
        f = Frame(o, u, n)
        moulding(m, f, 0, w, [(5, 14), (1, 22)], rng, ends=False, length=(300, 400))
        slab(m, f, 0, w, 22, 84, 0, rng, 1.0, 0.7, sides=0)
        panels(m, f, w, 28, 78, rng)
        moulding(m, f, 0, w, [(0, 84), (8, 92), (8, 100), (3, 106)], rng, ends=False, length=(300, 400))
    slab(m, Frame((x0 + i - 3, y0 + i - 3, 106), X, Z, Y), 0, x1 - x0 - 2 * i + 6, 0, y1 - y0 - 2 * i + 6, 0, rng, 1.0, 0.95, sides=0)
    if effigy:
        verts, polys, normals = bodies["effigy"]
        long_x = (x1 - x0) > (y1 - y0)
        c = vec((x0 + x1) / 2, (y0 + y1) / 2, 106)
        # Laid on its back: the body's up becomes the tomb's long axis.
        v = np.asarray(verts)
        n = np.asarray(normals)
        lay = lambda a: np.stack([a[:, 0], -a[:, 2], a[:, 1]], axis=1)
        flat, flat_n = lay(v - np.array((0, 0, 0.92))), lay(n)
        flat[:, 2] -= flat[:, 2].min() + 0.02
        solid(m, flat, polys, flat_n, c, math.pi / 2 if long_x else 0.0, 1.0)
        head = (c[0] + 98, c[1]) if long_x else (c[0], c[1] - 98)
        box(m, head[0] - 20, head[1] - 20, 106, head[0] + 20, head[1] + 20, 112, rng, style=CARVED)


def low_wall(x0, y0, x1, y1, rng):
    m = mesh("Tombs")
    for o, u, n, w in (((x0, y0, 0), X, -Y, x1 - x0), ((x0, y1, 0), X, Y, x1 - x0), ((x0, y0, 0), Y, -X, y1 - y0), ((x1, y0, 0), Y, X, y1 - y0)):
        f = Frame(o, u, n)
        moulding(m, f, 0, w, [(5, 0), (5, 20), (0, 27)], rng, ends=False, length=(90, 140))
        courses(m, f, 0, w, 27, 112, rng, course=42, lengths=(55, 100), out=(-0.5, 1.0))
        moulding(m, f, 0, w, [(0, 112), (7, 116), (7, 122), (0, 130)], rng, ends=False, length=(80, 120))
    slab(m, Frame((x0, y0, 130), X, Z, Y), 0, x1 - x0, 0, y1 - y0, 0, rng, sides=0)


def font(x0, y0, x1, y1, rng):
    """The square block by the Pit: an ink-filled font."""
    m = mesh("Tombs")
    x, y, r = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2
    k = {"smooth": False, "turn": math.pi / 8}
    turned(m, x, y, [(r * 1.12, 0), (r * 1.12, 14), (r * 1.0, 18), (r * 1.0, 30), (r * 0.78, 40)], 8, rng, **k)
    turned(m, x, y, [(r * 0.78, 40), (r * 0.78, 84)], 8, rng, **k)
    turned(m, x, y, [(r * 0.78, 84), (r * 1.06, 104), (r * 1.1, 106), (r * 1.1, 128), (r * 0.94, 130)], 8, rng, **k)
    for i in range(8):
        a = math.tau * i / 8 + math.pi / 4
        n, u = vec(math.cos(a), math.sin(a), 0), vec(-math.sin(a), math.cos(a), 0)
        f = Frame(vec(x, y, 0) + n * r * 0.78 * math.cos(math.pi / 8), u, n)
        ink_arch(m, f, 0, 14, 45, 80)
    p = [vec(x + math.cos(math.tau * i / 8 + math.pi / 8) * r * 0.94, y + math.sin(math.tau * i / 8 + math.pi / 8) * r * 0.94, 129.6) for i in range(8)]
    m.face(p, Z, [(5, 5)] * 8, (FAR, FAR), 1.0, 0.5, 0, INK)


def bell():
    m, rng = mesh("Bell"), rng_for("bell")
    x, y = -1650.0, 1650.0
    outer = [(126, 236), (134, 240), (131, 250), (124, 264), (112, 292), (98, 332), (90, 372), (84, 412), (76, 446), (58, 474), (30, 488), (0, 492)]
    turned(m, x, y, outer, 28, rng, 1.0, CARVED, lined=False)
    turned(m, x, y, [(126, 236), (112, 268), (90, 340), (76, 420), (40, 470), (0, 476)], 28, rng, 0.1, CARVED, lined=False, inside=True)
    for r, z in ((126.5, 262), (99.5, 330), (83, 418)):
        turned(m, x, y, [(r - 2, z - 3), (r + 2.6, z - 1.5), (r + 2.6, z + 1.5), (r - 3, z + 4)], 28, rng, 1.0, CARVED, lined=False)
    # The crack: a jagged split up the side that faces the Court.
    profile = [(r, z) for r, z in outer]

    def radius(z):
        for (r0, z0), (r1, z1) in zip(profile[1:], profile[2:]):
            if z0 <= z <= z1:
                return r0 + (r1 - r0) * (z - z0) / max(1e-6, z1 - z0)
        return profile[1][0]
    a, spine = -math.pi / 4 + 0.12, []
    for i in range(10):
        z = 238 + i * 19.0
        spine.append((a + rng.uniform(-0.055, 0.055) * (1 if i else 0), z, 7.5 * (1 - i / 9.5) + 0.6))
    for (a0, z0, w0), (a1, z1, w1) in zip(spine, spine[1:]):
        p = []
        for t, z, w in ((a0, z0, -w0), (a0, z0, w0), (a1, z1, w1), (a1, z1, -w1)):
            r = radius(z) + 3.4
            p.append(vec(x + math.cos(t + w / r) * r, y + math.sin(t + w / r) * r, z))
        m.face(p, vec(math.cos(a), math.sin(a), 0.2), [(5, 5)] * 4, (FAR, FAR), 1.0, 0.5, 0, INK)
    turned(m, x, y, [(0, 206), (13, 212), (17, 224), (12, 237), (4, 244), (4, 470)], 10, rng, 0.8, METAL, lined=False)
    box(m, x - 13, y - 112, 494, x + 13, y + 112, 520, rng, 0.9, 0.9)
    for s in (-1, 1):
        chain(m, x, y + s * 88, 516, TOP, rng, link=24, thick=2.6)
    turned(m, x, y, [(12, 486), (12, 498)], 8, rng, 0.8, METAL, lined=False)


def stair():
    m, rng = mesh("Stair"), rng_for("stair")
    x0, y0, y1 = 1450.0, 1450.0, 1900.0
    f = Frame((0, 0, 0), Y, -X)
    for k in range(10):
        x, z0, z1 = x0 + k * 50, (0 if k == 0 else 40 + (k - 1) * 45), 40 + k * 45
        riser = Frame((x, 0, 0), Y, -X)
        points = cuts(y0, y1, (90, 160), rng)
        for a, b in zip(points, points[1:]):
            slab(m, riser, a, b, z0, z1 - 7, 0, rng, tone_of(rng, 0.15), sides=0)
        moulding(m, riser, y0, y1, [(0, z1 - 7), (4, z1 - 5), (4, z1)], rng, ends=True, length=(90, 160))
        tread = Frame((x - 4, 0, z1), X, Z, Y)
        points = cuts(y0, y1, (90, 160), rng)
        for a, b in zip(points, points[1:]):
            slab(m, tread, 0, 54, a, b, 0, rng, tone_of(rng, 0.08), sides=0)
        for y, n in ((y0, -Y), (y1, Y)):
            side = Frame((x, y, 0), X, n)
            courses(m, side, 0, 500 - k * 50, z0, z1, rng, course=45, lengths=(60, 110), out=(0, 1.0))
    landing = Frame((1950, 0, 445), X, Z, Y)
    slab(m, landing, 0, 60, y0, y1, 0, rng, sides=0)
    # A blind arch under the high end, facing the ring.
    ink_arch(m, Frame((1450, y0, 0), X, -Y), 385, 62, 4, 205, out=1.6)


def shrine():
    m, flames, rng = mesh("Shrine"), mesh("Flames"), rng_for("shrine")
    x0, y0, x1, y1 = -1850.0, -1850.0, -1450.0, -1700.0
    for o, u, n, w in (((x0, y1, 0), X, Y, 400), ((x0, y0, 0), X, -Y, 400), ((x0, y0, 0), Y, -X, 150), ((x1, y0, 0), Y, X, 150)):
        f = Frame(o, u, n)
        moulding(m, f, 0, w, [(6, 0), (6, 10), (1, 16)], rng, length=(120, 160), ends=False)
        slab(m, f, 0, w, 16, 74, 0, rng, 1.0, 0.8, sides=0)
        panels(m, f, w, 21, 69, rng, 50, 17)
        moulding(m, f, 0, w, [(0, 74), (7, 80), (7, 90)], rng, length=(120, 160), ends=False)
    slab(m, Frame((x0 - 7, y0 - 7, 90), X, Z, Y), 0, 414, 0, 164, 0, rng, 1.0, 0.9, sides=0)
    # A stepped gradine at the back, and candles everywhere: the seven tall ones stand where the
    # greybox's stood.
    box(m, x0 + 10, y0 + 6, 90, x1 - 10, y0 + 46, 108, rng)
    for i in range(7):
        x = -1820 + i * 55
        candle(m, flames, x, -1775, 90, 66 + 8 * math.sin(i * 1.9), rng, 5.2)
    candles(m, flames, (-1650, -1828), 170, 14, 14, rng, z=108, tall=(12, 44))
    candles(m, flames, (-1650, -1728), 175, 16, 13, rng, z=90, tall=(5, 20))
    candles(m, flames, (-1880, -1720), 14, 90, 8, rng, z=0, tall=(8, 40))
    candles(m, flames, (-1422, -1790), 14, 60, 6, rng, z=0, tall=(8, 36))


def statue(bodies):
    m, rng = mesh("Statue"), rng_for("statue")
    x, y = 1680.0, -1620.0
    box(m, x - 100, y - 100, 0, x + 100, y + 100, 24, rng)
    for n, u in ((Y, X), (-Y, X), (X, Y), (-X, Y)):
        f = Frame(vec(x, y, 0) + n * 84 - u * 84, u, n)
        moulding(m, f, 0, 168, [(12, 24), (3, 34), (0, 36)], rng, ends=False, length=(300, 400))
        slab(m, f, 0, 168, 36, 98, 0, rng, 1.0, 0.9, sides=0)
        panels(m, f, 168, 42, 92, rng, 56, 18)
        moulding(m, f, 0, 168, [(0, 98), (10, 106), (10, 116), (4, 120)], rng, ends=False, length=(300, 400))
    slab(m, Frame((x - 88, y - 88, 120), X, Z, Y), 0, 176, 0, 176, 0, rng, sides=0)
    verts, polys, normals = bodies["statue"]
    solid(m, verts, polys, normals, (x, y, 119), math.radians(135 - 90), 1.95)
    # What broke off lies where it fell: the forearm, still pointing.
    verts, polys, normals = bodies["hand"]
    solid(m, verts, polys, normals, (x - 135, y + 60, 9), math.radians(150), 1.95)
    rubble(m, x - 120, y + 110, 60, 9, rng)


def rubble(m, x, y, spread, count, rng, size=(5, 15)):
    for _ in range(count):
        a, d = rng.uniform(0, math.tau), spread * math.sqrt(rng.random())
        s = rng.uniform(*size)
        cx, cy = x + math.cos(a) * d, y + math.sin(a) * d
        turned(m, cx, cy, [(s * rng.uniform(0.7, 1), -1), (s * rng.uniform(0.75, 1), s * rng.uniform(0.3, 0.6)), (s * rng.uniform(0.2, 0.6), s * rng.uniform(0.7, 1.0)), (0, s * rng.uniform(0.75, 1.05))],
               rng.randint(4, 6), rng, tone_of(rng, 0.3), smooth=False, turn=rng.uniform(0, 6))


def scatter():
    """Broken stone along the feet of the walls, never where anyone runs."""
    m, rng = mesh("Rubble"), rng_for("rubble")
    for _ in range(46):
        c = rng.uniform(-1900, 1900)
        side = rng.choice((X, -X, Y, -Y))
        u = Y if abs(side[0]) > 0.5 else X
        p = side * (H - 26) + u * c
        rubble(m, p[0], p[1], 20, rng.randint(2, 5), rng, (3, 11))
    for x, y in ((-560, -1810), (560, -1190), (-565, -1185), (570, -1805)):
        g = Mesh("tmp")
        rubble(g, x, y, 34, 7, rng, (5, 14))
        g.verts = [v + Z * DEEP for v in g.verts]
        for k, face in enumerate(g.faces):
            m.faces.append([i + len(m.verts) for i in face])
        m.verts += g.verts
        m.normals += g.normals
        for i in range(4):
            m.uv[i] += g.uv[i]


def lanterns():
    m, flames, rng = mesh("Lanterns"), mesh("Flames"), rng_for("lanterns")
    spots = [(sx * 430, sy * 430, 455) for sx in (-1, 1) for sy in (-1, 1)]
    spots += [(-1420, s * 640, 440) for s in (-1, 1)] + [(s * 640, 1420, 440) for s in (-1, 1)] + [(1660, s * 640, 440) for s in (-1, 1)] + [(s * 860, -1500, 440) for s in (-1, 1)]
    for x, y, z in spots:
        r = 17.0
        turned(m, x, y, [(0, z - 6), (4, z - 4), (r, z), (r + 2, z + 2), (r, z + 4)], 6, rng, 0.8, METAL, smooth=False, lined=False)
        for k in range(6):
            t = math.tau * k / 6
            px, py = x + math.cos(t) * r, y + math.sin(t) * r
            box(m, px - 1.3, py - 1.3, z + 3, px + 1.3, py + 1.3, z + 40, rng, 1.0, 0, INK)
        turned(m, x, y, [(r, z + 38), (r + 4, z + 40), (r + 1, z + 44), (r * 0.4, z + 56), (3, z + 60), (0, z + 66)], 6, rng, 0.8, METAL, smooth=False, lined=False)
        flame(flames, x, y, z + 6, rng, 2.4)
        chain(m, x, y, z + 62, TOP - 40, rng, link=16, thick=1.5)
    # A few chains that hold nothing any more.
    for x, y, z in ((-1000, 1500, 420), (1520, -900, 430), (-1540, 820, 400), (980, -1700, 440), (300, 1840, 430), (-1850, -520, 410)):
        chain(m, x, y, z, TOP - 60, rng, link=18, thick=1.8)


def pools():
    """A ring of worn stones round each ink pool, and the ink itself."""
    rim, ink, rng = mesh("PoolRims"), mesh("Pools"), rng_for("pools")
    spots = [(-1650, 1150), (1150, 1650), (1650, -1150), (-1150, -1650), (-1650, -900), (-900, 1650), (900, -1650), (1650, 900),
             (-1100, 1100), (1100, 1100), (1100, -1100), (-1850, 650)]
    for x, y in spots:
        count = 13
        turn = rng.uniform(0, 1)
        for i in range(count):
            t0, t1 = turn + math.tau * i / count, turn + math.tau * (i + 1) / count
            r0, r1, z = 104 + rng.uniform(-2, 2), 128 + rng.uniform(-3, 4), 2.2 + rng.uniform(-0.5, 0.8)
            w, h, seed, wear, tone = (t1 - t0) * 1.16, (r1 - r0) / 100, rng.random(), rng.random(), tone_of(rng, 0.2)
            for s in range(3):
                a, b = t0 + (t1 - t0) * s / 3, t0 + (t1 - t0) * (s + 1) / 3
                p = [vec(x + math.cos(t) * r, y + math.sin(t) * r, z) for t, r in ((a, r0), (b, r0), (b, r1), (a, r1))]
                rim.face(p, Z, [(w * s / 3, 0), (w * (s + 1) / 3, 0), (w * (s + 1) / 3, h), (w * s / 3, h)], (w, h), tone, seed, wear)
                for r, sign in ((r0, -1), (r1, 1)):
                    q = [vec(x + math.cos(t) * r, y + math.sin(t) * r, zz) for t, zz in ((a, -1), (b, -1), (b, z), (a, z))]
                    rim.face(q, vec(math.cos(a), math.sin(a), 0) * sign, [(5, 5)] * 4, (FAR, FAR), 1.0, 0.5, 0, INK)
        n, seed = 24, rng.random()
        for i in range(n):
            t0, t1 = math.tau * i / n, math.tau * (i + 1) / n
            p = [vec(x, y, 0.9), vec(x + math.cos(t0) * 106, y + math.sin(t0) * 106, 0.9), vec(x + math.cos(t1) * 106, y + math.sin(t1) * 106, 0.9)]
            ink.face(p, Z, [(0.5, 0.5), (0.5 + math.cos(t0) / 2, 0.5 + math.sin(t0) / 2), (0.5 + math.cos(t1) / 2, 0.5 + math.sin(t1) / 2)], (1, 1), 1.0, seed, 0, INK)


def beams():
    """Shafts of pale light falling into the Lamp Court along the key light, all above head height."""
    m, rng = mesh("Beams"), rng_for("beams")
    pitch, yaw = math.radians(-60), math.radians(35)
    d = vec(math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))
    side = unit(np.cross(d, Z))
    top, bottom = 1150.0, 352.0
    for x, y, w in ((-520, -420, 120), (-260, 120, 80), (-120, -330, 60), (-420, 330, 100), (120, 420, 70), (260, -160, 110), (330, 330, 60)):
        seed = rng.random()
        end = vec(x, y, bottom)
        start = end - d * ((top - bottom) / -d[2])
        for s in (side, unit(np.cross(d, side))):
            p = [end - s * w / 2, end + s * w / 2, start + s * w / 2 * 0.8, start - s * w / 2 * 0.8]
            n = unit(np.cross(p[1] - p[0], p[3] - p[0]))
            m.face(p, n, [(0, 0), (1, 0), (1, 1), (0, 1)], (1, 1), 1.0, seed, 0, GLOW)


def motes():
    """Specks of dust: each is one small square the material turns to the camera and drifts."""
    m, rng = mesh("Motes"), rng_for("motes")
    spots = [(rng.uniform(-760, 760), rng.uniform(-760, 760), rng.uniform(40, 560)) for _ in range(150)]
    spots += [(-1650 + rng.uniform(-300, 300), -1700 + rng.uniform(-200, 300), rng.uniform(60, 420)) for _ in range(40)]
    spots += [(rng.uniform(-1950, 1950), rng.choice((-1, 1)) * rng.uniform(900, 1950), rng.uniform(50, 420)) for _ in range(110)]
    for x, y, z in spots:
        seed, c = rng.random(), vec(x, y, z)
        # Degenerate in shape (all four corners at the centre would be dropped): a hair-wide square.
        p = [c + X * a * 0.05 + Z * b * 0.05 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        first = len(m.verts)
        m.verts += p
        m.normals += [Y] * 4
        m.uv[0] += [(0, 0), (1, 0), (1, 1), (0, 1)]
        m.uv[1] += [(rng.uniform(0.5, 1.3), 0)] * 4
        m.uv[2] += [(1.0, seed)] * 4
        m.uv[3] += [(0.0, GLOW)] * 4
        m.faces.append([first, first + 1, first + 2, first + 3])


# ---- The stone people ----

def sculpt(rig, body, pose, keep=None, voxel=0.011, faces=5200):
    """Poses the Shadow's body and carves it: one closed skin, slightly blunted. Returns vertices (game
    axes, metres), faces and normals. keep(point) says which part to keep before carving."""
    for pb in rig.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = pose.q.get(pb.name, (1, 0, 0, 0))
    bpy.context.view_layer.update()
    deps = bpy.context.evaluated_depsgraph_get()
    posed = bpy.data.meshes.new_from_object(body.evaluated_get(deps))
    posed.transform(body.matrix_world)
    ob = bpy.data.objects.new("Sculpt", posed)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    if keep:
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(posed)
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not keep(v.co)], context="VERTS")
        bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
        bm.to_mesh(posed)
        bm.free()
    remesh = ob.modifiers.new("Carve", "REMESH")
    remesh.mode, remesh.voxel_size, remesh.use_smooth_shade = "VOXEL", voxel, True
    bpy.ops.object.modifier_apply(modifier="Carve")
    if len(ob.data.polygons) * 2 > faces:
        shrink = ob.modifiers.new("Fewer", "DECIMATE")
        shrink.ratio = faces / (len(ob.data.polygons) * 2)
        bpy.ops.object.modifier_apply(modifier="Fewer")
    mesh_ = ob.data
    flip = np.array((1, -1, 1))
    verts = np.array([v.co for v in mesh_.vertices]) * flip
    normals = np.array([v.normal for v in mesh_.vertices]) * flip
    polys = [list(p.vertices) for p in mesh_.polygons]
    bpy.data.objects.remove(ob)
    return verts, polys, normals


def stone_people():
    bpy.ops.import_scene.fbx(filepath=SHADOW)
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.data.objects if o.type == "MESH")
    A = shadow_anim
    hand = lambda side: (rig.matrix_world @ rig.data.bones["hand_" + side].matrix_local).to_translation()
    out = {}
    # The faceless man: looking up, arms a little open, as he stood on the roof.
    p = A.Pose(rig)
    p.swing("neck_01", A.BACK, 9).swing("head", A.BACK, 13).swing("spine_03", A.BACK, 6)
    for side, away in (("l", A.LEFT), ("r", A.RIGHT)):
        p.swing("upperarm_" + side, away, 14).swing("upperarm_" + side, A.FWD, 6).swing("lowerarm_" + side, A.FWD, 10).hand(side, "relaxed")
    elbow = (rig.matrix_world @ rig.data.bones["lowerarm_r"].matrix_local).to_translation()
    out["statue"] = sculpt(rig, body, p, keep=lambda v: not (v.x < elbow.x + 0.05 and v.z < elbow.z - 0.01 and v.z > 0.55), faces=9000)
    # The forearm he lost: a pointing hand, laid flat.
    p = A.Pose(rig).hand("r", "gun")
    wrist = hand("r")
    v, polys, n = sculpt(rig, body, p, keep=lambda q: q.x < elbow.x + 0.02 and q.z < elbow.z - 0.02, voxel=0.006, faces=2600)
    c = np.array((wrist.x, -wrist.y, wrist.z))
    lay = lambda a: np.stack([-a[:, 2], a[:, 1], a[:, 0]], axis=1)
    out["hand"] = (lay(v - c), polys, lay(n) * np.array((1, 1, 1)))
    # Lying in state: hands folded on the chest.
    p = A.Pose(rig)
    for side, inward in (("l", A.RIGHT), ("r", A.LEFT)):
        p.swing("upperarm_" + side, A.FWD, 20).swing("lowerarm_" + side, inward, 104).swing("lowerarm_" + side, A.FWD, 8).hand(side, "relaxed", 0.6)
    out["effigy"] = sculpt(rig, body, p, faces=4200)
    # The figures in the niches: heads bowed, hands together.
    p = A.Pose(rig)
    p.swing("neck_01", A.FWD, 20).swing("head", A.FWD, 26).swing("spine_03", A.FWD, 6)
    for side, inward in (("l", A.RIGHT), ("r", A.LEFT)):
        p.swing("upperarm_" + side, A.FWD, 16).swing("lowerarm_" + side, inward, 40).swing("lowerarm_" + side, A.FWD, 40).hand(side, "relaxed", 0.6)
    out["mourner"] = sculpt(rig, body, p, faces=3600)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    return out


def main():
    os.makedirs(OUT, exist_ok=True)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    bodies = stone_people()
    outer_walls(bodies)
    court()
    rooms()
    ribs()
    clustered(mesh("Pillars"), mesh("Fan"), 0, 0, 200, rng_for("pillar0"))
    clustered(mesh("Pillars"), mesh("Ribs"), -1050, 0, 160, rng_for("pillar1"), fan=8)
    clustered(mesh("Pillars"), mesh("Ribs"), 0, 1050, 160, rng_for("pillar2"), fan=8)
    gallery()
    floors()
    pit_and_bridge()
    rng = rng_for("tombs")
    tomb(-1650, -300, -1450, 0, bodies, rng)
    tomb(-1650, 0, -1450, 300, bodies, rng)
    tomb(-300, 1550, 0, 1700, bodies, rng)
    tomb(0, 1550, 300, 1700, bodies, rng)
    low_wall(-500, 400, -200, 470, rng)
    low_wall(250, -470, 550, -400, rng)
    font(-1100, -1100, -950, -950, rng)
    bell()
    stair()
    shrine()
    statue(bodies)
    scatter()
    lanterns()
    pools()
    beams()
    motes()
    # What each mesh is made of and whether it casts a shadow (Tools/editor/build_undercroft.py reads this).
    materials = {"Flames": "Flame", "Pools": "InkPool", "Beams": "Beam", "Motes": "Mote"}
    instances = {"Ribs": "StoneRibs", "Fan": "StoneRibs"}
    quiet = {"Ribs", "Fan", "Lanterns", "Drain", "CourtFloor", "Rubble", "PoolRims"} | {n for n in meshes if n.endswith("_High") or n.startswith("Floor")}
    report, total = {}, 0
    for name, m in sorted(meshes.items()):
        m.export(OUT)
        total += m.triangles()
        report["SM_UC_" + name] = {"material": materials.get(name) or instances.get(name, "Stone"), "shadow": name not in quiet and name not in materials, "triangles": m.triangles()}
    with open(os.path.join(OUT, "undercroft.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    print(f"build_undercroft: {len(meshes)} meshes, {total} triangles")


if __name__ == "__main__":
    main()
