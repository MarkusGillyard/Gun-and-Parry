# The stonework the Undercroft is made of: blocks, courses, mouldings, arches, ribs, turned shapes.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
# Used by build_undercroft.py. Everything here works in the game's own space: centimetres, X forward,
# Y right, Z up (left-handed), so numbers match Tools/editor/build_game.py. export() converts.
#
# Every stone knows its own size: each face carries where a pixel is within its block and how big the
# block is, so the stone material (Tools/editor/shaders/Surface.hlsl) can cut a joint round every block,
# wear its edges, crack some and give each its own piece of the photographed rock. Per face:
#   UV0  position in the block, metres      UV1  the block's size, metres
#   UV2  tone (share of chalk), seed        UV3  wear 0-1, style
import math
import random

import bpy
import numpy as np

DRESSED, INK, CARVED, METAL, GLOW = 0.0, 1.0, 2.0, 3.0, 4.0
X, Y, Z = np.array((1.0, 0, 0)), np.array((0, 1.0, 0)), np.array((0, 0, 1.0))
FAR = 50.0  # metres: a block edge this far away is never drawn


def vec(*p):
    return np.array(p, dtype=float)


def unit(v):
    length = float(np.linalg.norm(v))
    return v / length if length > 1e-9 else np.array((0, 0, 1.0))


class Mesh:
    """Faces with explicit normals and the four UV sets above. No shared vertices."""

    def __init__(self, name):
        self.name = name
        self.verts, self.faces, self.normals = [], [], []
        self.uv = [[], [], [], []]

    def face(self, pts, normal, uvs, size=(FAR, FAR), tone=1.0, seed=0.5, wear=0.0, style=DRESSED):
        """pts in order around the face; normal is one vector, or one per point."""
        many = isinstance(normal, (list, tuple))
        normals = list(normal) if many else [normal] * len(pts)
        mean = sum(normals)
        cross = sum(np.cross(pts[i] - pts[0], pts[i + 1] - pts[0]) for i in range(1, len(pts) - 1))
        if float(np.linalg.norm(cross)) < 1e-6:
            return
        order = range(len(pts))
        # Blender's space is right-handed (Y flipped on export), which reverses the winding.
        if float(np.dot(cross, mean)) > 0:
            order = reversed(order)
        first = len(self.verts)
        loop = []
        for k, i in enumerate(order):
            self.verts.append(pts[i])
            self.normals.append(unit(normals[i]))
            self.uv[0].append(uvs[i])
            loop.append(first + k)
        self.faces.append(loop)
        for _ in pts:
            self.uv[1].append(size)
            self.uv[2].append((tone, seed))
            self.uv[3].append((wear, style))

    def triangles(self):
        return sum(len(f) - 2 for f in self.faces)

    def arrays(self, longest=0.0):
        """Everything as arrays, in game space. longest > 0 splits four-sided faces until no edge is longer
        (cm), so the light on a wall or a floor has somewhere to change."""
        v, n = np.array(self.verts, float).reshape(-1, 3), np.array(self.normals, float).reshape(-1, 3)
        uv = np.concatenate([np.array(c, float).reshape(-1, 2) for c in self.uv], axis=1)
        if longest <= 0:
            return v, n, uv, self.faces
        data = np.concatenate([v, n, uv], axis=1)
        out, faces, count = [], [], 0
        for face in self.faces:
            c = data[face]
            if len(face) == 4:
                e = np.linalg.norm(c[[1, 2, 3, 0], :3] - c[:, :3], axis=1)
                i, j = max(1, math.ceil(max(e[0], e[2]) / longest - 0.2)), max(1, math.ceil(max(e[1], e[3]) / longest - 0.2))
                if i * j > 1:
                    s, t = np.meshgrid(np.linspace(0, 1, i + 1), np.linspace(0, 1, j + 1), indexing="ij")
                    s, t = s.ravel()[:, None], t.ravel()[:, None]
                    out.append((c[0] * (1 - s) + c[1] * s) * (1 - t) + (c[3] * (1 - s) + c[2] * s) * t)
                    for x in range(i):
                        for y in range(j):
                            o = count + x * (j + 1) + y
                            faces.append([o, o + j + 1, o + j + 2, o + 1])
                    count += (i + 1) * (j + 1)
                    continue
            # Anything else is cut into triangles, and those into four, until they are small enough.
            todo = [c] if len(c) == 3 or np.linalg.norm(c[:, None, :3] - c[None, :, :3], axis=2).max() <= longest * 1.3 else [c[[0, k, k + 1]] for k in range(1, len(c) - 1)]
            while todo:
                t = todo.pop()
                if len(t) == 3 and np.linalg.norm(t[[1, 2, 0], :3] - t[:, :3], axis=1).max() > longest * 1.3:
                    a, b, d = (t[0] + t[1]) / 2, (t[1] + t[2]) / 2, (t[2] + t[0]) / 2
                    todo += [np.stack(q) for q in ((t[0], a, d), (a, t[1], b), (d, b, t[2]), (a, b, d))]
                    continue
                out.append(t)
                faces.append(list(range(count, count + len(t))))
                count += len(t)
        data = np.concatenate(out)
        return data[:, :3], data[:, 3:6], data[:, 6:], faces


def write_fbx(path, name, v, n, uv, faces):
    """uv is (vertices, 2 x channels). Game space in, FBX out."""
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata((v * np.array((0.01, -0.01, 0.01))).tolist(), [], faces)
    loops = np.concatenate([np.asarray(f) for f in faces])
    for index in range(uv.shape[1] // 2):
        layer = mesh.uv_layers.new(name=f"UV{index}")
        flat = uv[loops][:, index * 2:index * 2 + 2].astype(np.float32)
        flat[:, 1] = 1.0 - flat[:, 1]  # Unreal turns V over on import
        layer.data.foreach_set("uv", flat.ravel())
    mesh.update()
    mesh.normals_split_custom_set((n[loops] * np.array((1, -1, 1))).tolist())
    ob = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_NONE", global_scale=1.0, axis_forward="-Y", axis_up="Z",
                             bake_space_transform=False, use_mesh_modifiers=False, mesh_smooth_type="OFF",
                             use_tspace=False, path_mode="STRIP", embed_textures=False, colors_type="NONE", bake_anim=False)
    bpy.data.objects.remove(ob)


class Frame:
    """A flat working surface: x runs along U, z along V, d stands out along N."""

    def __init__(self, origin, u, n, v=Z):
        self.o, self.u, self.n, self.v = np.asarray(origin, float), u, n, v

    def at(self, x, z, d=0.0):
        return self.o + self.u * x + self.v * z + self.n * d


def tone_of(rng, grey=0.12, base=1.0):
    """Most stones are the base tone, a few a step darker."""
    return base * (0.5 if rng.random() < grey else 1.0)


def slab(m, f, x0, x1, z0, z1, out, rng, tone=1.0, wear=None, style=DRESSED, sides=3.0, side_style=INK):
    """One block's face standing `out` from the surface, with its edges going back `sides` cm."""
    w, h = (x1 - x0) / 100.0, (z1 - z0) / 100.0
    if w < 0.02 or h < 0.02:
        return
    seed = rng.random()
    wear = rng.random() if wear is None else wear
    p = [f.at(x0, z0, out), f.at(x1, z0, out), f.at(x1, z1, out), f.at(x0, z1, out)]
    m.face(p, f.n, [(0, 0), (w, 0), (w, h), (0, h)], (w, h), tone, seed, wear, style)
    if sides > 0:
        b = [f.at(x0, z0, out - sides), f.at(x1, z0, out - sides), f.at(x1, z1, out - sides), f.at(x0, z1, out - sides)]
        s = sides / 100.0
        for i, n, length in ((0, -f.v, w), (1, f.u, h), (2, f.v, w), (3, -f.u, h)):
            j = (i + 1) % 4
            m.face([p[i], p[j], b[j], b[i]], n, [(0, 0), (length, 0), (length, s), (0, s)], (length, s), tone, seed, 0.0, side_style)


def box(m, x0, y0, z0, x1, y1, z1, rng, tone=1.0, wear=None, style=DRESSED, bottom=False):
    """A single squared stone."""
    x0, x1, y0, y1 = min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1)
    for o, u, n, w, h in (((x0, y0, z0), X, -Y, x1 - x0, z1 - z0), ((x0, y1, z0), X, Y, x1 - x0, z1 - z0),
                          ((x0, y0, z0), Y, -X, y1 - y0, z1 - z0), ((x1, y0, z0), Y, X, y1 - y0, z1 - z0)):
        slab(m, Frame(o, u, n), 0, w, 0, h, 0, rng, tone, wear, style, sides=0)
    slab(m, Frame((x0, y0, z1), X, Z, Y), 0, x1 - x0, 0, y1 - y0, 0, rng, tone, wear, style, sides=0)
    if bottom:
        slab(m, Frame((x0, y0, z0), X, -Z, Y), 0, x1 - x0, 0, y1 - y0, 0, rng, tone, wear, style, sides=0)


def cuts(a, b, sizes, rng, start=None):
    """Splits a..b into lengths drawn from sizes (min, max), with no sliver at the end."""
    points = [a]
    x = a + (start if start else rng.uniform(*sizes))
    while x < b - sizes[0] * 0.55:
        points.append(x)
        x += rng.uniform(*sizes)
    points.append(b)
    return points


def free(a, b, gaps):
    """What is left of a..b once the gaps are taken out."""
    spans, x = [], a
    for g0, g1 in sorted(gaps):
        if g1 <= a or g0 >= b:
            continue
        if g0 - x > 3:
            spans.append((x, g0))
        x = max(x, g1)
    if b - x > 3:
        spans.append((x, b))
    return spans


def courses(m, f, x0, x1, z0, z1, rng, course=46.0, lengths=(70, 135), out=(0.0, 2.2), openings=(), grey=0.12, base=1.0, proud=0.05):
    """Dressed stone in courses, leaving the openings clear."""
    n = max(1, round((z1 - z0) / course))
    rows = [z0 + (z1 - z0) * (i + (rng.uniform(-0.12, 0.12) if 0 < i < n else 0)) / n for i in range(n + 1)]
    for a, b in zip(rows, rows[1:]):
        for s0, s1 in free(x0, x1, [g for o in openings for g in o.gap(a, b)]):
            points = cuts(s0, s1, lengths, rng, rng.uniform(0.35, 1.0) * lengths[0])
            for p, q in zip(points, points[1:]):
                stand = rng.uniform(*out) + (3.5 if rng.random() < proud else 0)
                slab(m, f, p, q, a, b, stand, rng, tone_of(rng, grey, base))


def moulding(m, f, x0, x1, profile, rng, tone=1.0, openings=(), length=(110, 170), ends=True):
    """A run of moulded stone: profile is (out, z) points from bottom to top. With ends it is closed off
    square; without, it is mitred, to meet the next face's run round a corner."""
    z_low, z_high = profile[0][1], profile[-1][1]
    for s0, s1 in free(x0, x1, [g for o in openings for g in o.gap(z_low, z_high)]):
        points = cuts(s0, s1, length, rng)
        for p, q in zip(points, points[1:]):
            seed, w = rng.random(), (q - p) / 100.0
            v = 0.0
            for (d0, a), (d1, b) in zip(profile, profile[1:]):
                h = math.hypot(d1 - d0, b - a) / 100.0
                left, right = (0 if ends or p > s0 else 1), (0 if ends or q < s1 else 1)
                n = unit(f.n * (b - a) - f.v * (d1 - d0))
                m.face([f.at(p - left * d0, a, d0), f.at(q + right * d0, a, d0), f.at(q + right * d1, b, d1), f.at(p - left * d1, b, d1)], n,
                       [(0, 0), (w, 0), (w, h), (0, h)], (w, h), tone, seed, 0.2)
                v += h
        if ends:
            for x, n in ((s0, -f.u), (s1, f.u)):
                pts = [f.at(x, z, d) for d, z in profile] + [f.at(x, z_high, 0), f.at(x, z_low, 0)]
                m.face(pts, n, [(d / 100.0, z / 100.0) for d, z in profile] + [(0, z_high / 100.0), (0, z_low / 100.0)], (FAR, FAR), tone, 0.5)


# ---- Arches ----

def arch_height(t, rise, point=0.3):
    """Height of a softly pointed arch at t = |x| / half span."""
    t = min(1.0, max(0.0, t))
    return rise * ((1 - point) * math.sqrt(1 - t * t) + point * (1 - t))


def arch_points(half, rise, n, point=0.3):
    """(x, z) from the left spring over the crown to the right spring, evenly spread by angle."""
    out = []
    for i in range(n + 1):
        x = -half * math.cos(math.pi * i / n)
        out.append((x, arch_height(abs(x) / half, rise, point)))
    return out


class Arch:
    """An arched opening in a wall: centre x, half width, sill, spring line and rise."""

    def __init__(self, c, half, spring, rise, sill=0.0, ring=30.0, point=0.3):
        self.c, self.half, self.spring, self.rise, self.sill, self.ring, self.point = c, half, spring, rise, sill, ring, point

    def width_at(self, z):
        """Half the opening's width at a height (0 above the crown)."""
        if z <= self.spring:
            return self.half
        lo, hi = 0.0, 1.0
        if z - self.spring >= self.rise:
            return 0.0
        for _ in range(24):
            mid = (lo + hi) / 2
            if arch_height(mid, self.rise, self.point) > z - self.spring:
                lo = mid
            else:
                hi = mid
        return self.half * lo

    def gap(self, z0, z1):
        if z1 <= self.sill + 1 or z0 >= self.spring + self.rise:
            return []
        w = self.width_at(max(z0, self.sill)) + 1.0
        return [(self.c - w, self.c + w)]

    def curve(self, n, grow=0.0):
        """Points along the opening's edge (grown outward by `grow`), and their outward directions."""
        base = arch_points(self.half, self.rise, n, self.point)
        pts = []
        for i, (x, z) in enumerate(base):
            a, b = base[max(0, i - 1)], base[min(n, i + 1)]
            tx, tz = b[0] - a[0], b[1] - a[1]
            length = math.hypot(tx, tz) or 1.0
            nx, nz = -tz / length, tx / length
            if i in (0, n):
                nx, nz = (-1.0 if i == 0 else 1.0), 0.0
            pts.append((self.c + x + nx * grow, self.spring + z + nz * grow, nx, nz))
        return pts


def arch_face(m, f, arch, rng, top, out=5.0, tone=1.0, stones=11, back=-0.6, back_tone=0.8):
    """The voussoirs around an arch on one face, and plain stone behind them up to `top`."""
    n = stones * 3
    inner, outer = arch.curve(n), arch.curve(n, arch.ring)
    # Plain backing: fills the slivers between the courses and the ring.
    for i in range(n):
        (x0, z0, _, _), (x1, z1, _, _) = inner[i], inner[i + 1]
        if z0 < top and z1 < top:
            m.face([f.at(x0, z0, back), f.at(x1, z1, back), f.at(x1, top, back), f.at(x0, top, back)], f.n,
                   [(x0 / 100 + FAR / 2, z0 / 100 + 5), (x1 / 100 + FAR / 2, z1 / 100 + 5), (x1 / 100 + FAR / 2, top / 100 + 5), (x0 / 100 + FAR / 2, top / 100 + 5)],
                   (FAR, FAR), back_tone, 0.2)
    lengths = [0.0]
    for i in range(n):
        lengths.append(lengths[-1] + math.hypot(outer[i + 1][0] - outer[i][0], outer[i + 1][1] - outer[i][1]) / 100.0)
    h = arch.ring / 100.0
    for s in range(stones):
        a, b = s * 3, s * 3 + 3
        w = lengths[b] - lengths[a]
        seed, t, wear = rng.random(), tone_of(rng, 0.1, tone), rng.random()
        stand = out + rng.uniform(-0.6, 0.8)
        for i in range(a, b):
            p = [f.at(inner[i][0], inner[i][1], stand), f.at(inner[i + 1][0], inner[i + 1][1], stand),
                 f.at(outer[i + 1][0], outer[i + 1][1], stand), f.at(outer[i][0], outer[i][1], stand)]
            u0, u1 = lengths[i] - lengths[a], lengths[i + 1] - lengths[a]
            m.face(p, f.n, [(u0, 0), (u1, 0), (u1, h), (u0, h)], (w, h), t, seed, wear)
            # The ring's outer edge, back to the wall.
            q = [p[3], p[2], f.at(outer[i + 1][0], outer[i + 1][1], back), f.at(outer[i][0], outer[i][1], back)]
            m.face(q, f.u * outer[i][2] + f.v * outer[i][3], [(u0, 0), (u1, 0), (u1, 0.06), (u0, 0.06)], (FAR, FAR), t, seed, 0)


def arch_soffit(m, f, arch, d0, d1, rng, stones=11, tone=1.0, jambs=True, course=46.0):
    """The underside of an arch from depth d0 to d1, and its jambs down to the sill."""
    n = stones * 3
    inner = arch.curve(n)
    depth = abs(d1 - d0) / 100.0
    lengths = [0.0]
    for i in range(n):
        lengths.append(lengths[-1] + math.hypot(inner[i + 1][0] - inner[i][0], inner[i + 1][1] - inner[i][1]) / 100.0)
    for s in range(stones):
        a, b = s * 3, s * 3 + 3
        w, seed, t = lengths[b] - lengths[a], rng.random(), tone_of(rng, 0.1, tone)
        for i in range(a, b):
            n0 = -(f.u * inner[i][2] + f.v * inner[i][3])
            n1 = -(f.u * inner[i + 1][2] + f.v * inner[i + 1][3])
            u0, u1 = lengths[i] - lengths[a], lengths[i + 1] - lengths[a]
            m.face([f.at(inner[i][0], inner[i][1], d0), f.at(inner[i + 1][0], inner[i + 1][1], d0),
                    f.at(inner[i + 1][0], inner[i + 1][1], d1), f.at(inner[i][0], inner[i][1], d1)],
                   [n0, n1, n1, n0], [(u0, 0), (u1, 0), (u1, depth), (u0, depth)], (w, depth), t, seed, 0.3)
    if jambs and arch.spring - arch.sill > 5:
        for side in (-1, 1):
            g = Frame(f.at(arch.c + side * arch.half, 0, min(d0, d1)), f.n, f.u * -side, f.v)
            courses(m, g, 0, abs(d1 - d0), arch.sill, arch.spring, rng, course, (abs(d1 - d0), abs(d1 - d0) + 1), (0.0, 0.8), grey=0.1, base=tone, proud=0)


# ---- Turned and swept shapes ----

def turned(m, x, y, profile, segs, rng, tone=1.0, style=DRESSED, smooth=True, lined=True, arc=(0.0, math.tau), inside=False, turn=0.0):
    """A shape turned on a vertical axis. profile is (radius, z) from bottom to top; each band is its own
    stone, ringed by a line when lined. smooth=False keeps the sides flat (an octagon)."""
    a0, a1 = arc
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        h = math.hypot(r1 - r0, z1 - z0) / 100.0
        if h < 1e-4:
            continue
        seed = rng.random()
        nr, nz = (z1 - z0), -(r1 - r0)
        length = math.hypot(nr, nz)
        nr, nz = nr / length, nz / length
        if inside:
            nr, nz = -nr, -nz
        for i in range(segs):
            t0, t1 = turn + a0 + (a1 - a0) * i / segs, turn + a0 + (a1 - a0) * (i + 1) / segs
            d0, d1 = vec(math.cos(t0), math.sin(t0), 0), vec(math.cos(t1), math.sin(t1), 0)
            mid = unit(d0 + d1)
            c = vec(x, y, 0)
            w = max(r0, r1) * (t1 - t0) / 100.0
            pts = [c + d0 * r0 + Z * z0, c + d1 * r0 + Z * z0, c + d1 * r1 + Z * z1, c + d0 * r1 + Z * z1]
            normals = [d0 * nr + Z * nz, d1 * nr + Z * nz, d1 * nr + Z * nz, d0 * nr + Z * nz] if smooth else mid * nr + Z * nz
            if smooth:
                u0, u1, size = 5 + i * w, 5 + (i + 1) * w, FAR
            else:
                u0, u1, size = 0, w, w
            v0 = 0 if lined else 5
            if r0 < 0.01:
                pts, uv = [pts[0], pts[2], pts[3]], [(u0, v0), (u1, v0 + h), (u0, v0 + h)]
                normals = [normals[0], normals[2], normals[3]] if smooth else normals
            elif r1 < 0.01:
                pts, uv = pts[:3], [(u0, v0), (u1, v0), (u1, v0 + h)]
                normals = normals[:3] if smooth else normals
            else:
                uv = [(u0, v0), (u1, v0), (u1, v0 + h), (u0, v0 + h)]
            m.face(pts, normals, uv, (size, h if lined else FAR), tone, seed, 0.2, style)


def shaft(m, x, y, r, z0, z1, rng, segs=8, tone=1.0, base=True, capital=True, drum=(85, 125)):
    """A slim column in drums, with a rolled base and a flared capital."""
    lo, hi = z0, z1
    if base:
        turned(m, x, y, [(r * 1.7, z0), (r * 1.75, z0 + r * 0.5), (r * 1.35, z0 + r * 0.75), (r * 1.4, z0 + r * 1.05), (r, z0 + r * 1.4)], segs, rng, tone)
        lo = z0 + r * 1.4
    if capital:
        hi = z1 - r * 2.2
        turned(m, x, y, [(r, hi), (r * 1.25, hi + r * 0.15), (r * 1.05, hi + r * 0.35), (r * 1.7, hi + r * 1.6), (r * 1.9, hi + r * 1.7), (r * 1.9, z1)], segs, rng, tone)
    points = cuts(lo, hi, drum, rng)
    turned(m, x, y, [(r, z) for z in points], segs, rng, tone)


def rib(m, path, side, width, depth, rng, tone=1.0, stone=58.0):
    """A moulded rib swept along a path; `side` is the horizontal direction across it."""
    shape = [(-0.5, 0.0), (-0.5, 0.45), (-0.2, 1.0), (0.2, 1.0), (0.5, 0.45), (0.5, 0.0)]
    path = [np.asarray(p, float) for p in path]
    steps = [float(np.linalg.norm(b - a)) for a, b in zip(path, path[1:])]
    # Whole stones: each is as many steps as come closest to the wanted length.
    which, lengths, total = [], [0.0], 0.0
    for s in steps:
        if lengths[-1] > 0 and lengths[-1] + s / 2 > stone:
            lengths.append(0.0)
        which.append(len(lengths) - 1)
        lengths[-1] += s
    seed, run = rng.random(), 0.0
    for i in range(len(path) - 1):
        a, b, step = path[i], path[i + 1], steps[i]
        if step < 1e-3:
            continue
        ta = unit(path[min(i + 1, len(path) - 1)] - path[max(0, i - 1)])
        tb = unit(path[min(i + 2, len(path) - 1)] - path[i])
        da, db = unit(np.cross(ta, side)), unit(np.cross(tb, side))
        da, db = (da if da[2] <= 0 else -da), (db if db[2] <= 0 else -db)
        if abs(ta[2]) > 0.999:
            da = db
        if i and which[i] != which[i - 1]:
            seed, run = rng.random(), 0.0
        length = lengths[which[i]] / 100.0
        for (s0, d0), (s1, d1) in zip(shape, shape[1:]):
            p = [a + side * s0 * width + da * d0 * depth, b + side * s0 * width + db * d0 * depth,
                 b + side * s1 * width + db * d1 * depth, a + side * s1 * width + da * d1 * depth]
            e = math.hypot((s1 - s0) * width, (d1 - d0) * depth) / 100.0
            centre = (a + b) / 2 + (da + db) / 2 * depth * 0.4
            n = unit(np.cross(p[1] - p[0], p[3] - p[0]))
            n = n if float(np.dot(n, sum(p) / 4 - centre)) > 0 else -n
            v0 = run / 100.0
            m.face(p, n, [(v0, 0), (v0 + step / 100.0, 0), (v0 + step / 100.0, e), (v0, e)], (length, e), tone, seed, 0.1)
        run += step


def arch_path(a, b, rise, n=20, point=0.3):
    """A pointed arch through space from a to b."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    return [a + (b - a) * (0.5 - 0.5 * math.cos(math.pi * i / n)) + Z * arch_height(abs(math.cos(math.pi * i / n)), rise, point) for i in range(n + 1)]


def chain(m, x, y, z0, z1, rng, link=15.0, tone=0.8, thick=1.5):
    """Oval links, turned a quarter each, from z0 up to z1."""
    count = int((z1 - z0) / (link * 0.72))
    for i in range(count):
        zc = z1 - link / 2 - i * link * 0.72
        side = X if i % 2 else Y
        rounds, tube = 8, 4
        rings = []
        for k in range(rounds):
            t = math.tau * k / rounds
            centre = vec(x, y, zc) + side * math.sin(t) * link * 0.27 + Z * math.cos(t) * link * 0.5
            outward = unit(side * math.sin(t) + Z * math.cos(t))
            across = np.cross(side, Z)
            rings.append([(centre + (outward * math.cos(q) + across * math.sin(q)) * thick, outward * math.cos(q) + across * math.sin(q))
                          for q in (math.tau * j / tube + 0.785 for j in range(tube))])
        for k in range(rounds):
            r0, r1 = rings[k], rings[(k + 1) % rounds]
            for j in range(tube):
                q = [r0[j], r1[j], r1[(j + 1) % tube], r0[(j + 1) % tube]]
                m.face([p for p, _ in q], [n for _, n in q], [(5, 5)] * 4, (FAR, FAR), tone, 0.5, 0, METAL)


def ink_arch(m, f, c, half, z0, z1, out=0.5, tone=1.0):
    """A small blind arch: a moulded surround standing proud of the face, with darker stone inside it."""
    rise = 0.45 * (z1 - z0)
    line = [(c - half, z0)] + [(c + x, z1 - rise + z) for x, z in arch_points(half, rise, 10, 0.6)] + [(c + half, z0)]
    edge = min(4.0, half * 0.24)
    inner = [(c + (x - c) * (half - edge) / half, z0 + (z - z0) * (z1 - z0 - edge) / (z1 - z0)) for x, z in line]
    face, back = out + 2.4, out
    m.face([f.at(x, z, back) for x, z in inner], f.n, [(x / 100 + 5, z / 100 + 5) for x, z in inner], (FAR, FAR), 0.3 * tone, 0.4, 0.2)
    for i in range(len(line) - 1):
        a, b, p, q = line[i], line[i + 1], inner[i + 1], inner[i]
        mid = f.u * ((a[0] + b[0]) / 2 - c) + f.v * ((a[1] + b[1]) / 2 - (z0 + z1) / 2)
        uv = [(5, 5), (5.1, 5), (5.1, 5.04), (5, 5.04)]
        m.face([f.at(*a, face), f.at(*b, face), f.at(*p, face), f.at(*q, face)], f.n, uv, (FAR, FAR), tone, 0.5, 0.2)
        m.face([f.at(*q, face), f.at(*p, face), f.at(*p, back), f.at(*q, back)], -unit(mid), uv, (FAR, FAR), tone, 0.5, 0.2)
        m.face([f.at(*a, face), f.at(*b, face), f.at(*b, back - 1), f.at(*a, back - 1)], unit(mid), uv, (FAR, FAR), tone, 0.5, 0.2)


def solid(m, verts, polys, normals, place, turn, scale, tone=1.0, style=CARVED):
    """A sculpted mesh (the statue, an effigy): vertices in metres, placed in the game's space."""
    c, s = math.cos(turn), math.sin(turn)
    rot = np.array(((c, -s, 0), (s, c, 0), (0, 0, 1)))
    v = (np.asarray(verts) * 100.0 * scale) @ rot.T + np.asarray(place, float)
    n = np.asarray(normals) @ rot.T
    for p in polys:
        m.face([v[i] for i in p], [n[i] for i in p], [(5, 5)] * len(p), (FAR, FAR), tone, 0.5, 0.5, style)
