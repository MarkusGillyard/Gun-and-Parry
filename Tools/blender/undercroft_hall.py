# What makes the Undercroft a lived-in hall: hearths, windows, torches, chandeliers, banners, bookcases,
# doors, statues and swords. Copyright 2026-2027 Cinqic. All rights reserved.
#
# Nothing here changes how the arena plays. Everything stands in a recess behind the walls' face, inside a
# block that was already solid, overhead, or within the 40 cm along a wall that no body's middle can reach.
# Everything that burns or glows adds itself to LIGHTS, which undercroft_light.py turns into light on stone.
# The scanned models are CC0 from Poly Haven (Tools/art/get_cc0.py).
import math
import os

import bpy

from undercroft_kit import *  # noqa: F401,F403
import undercroft_vault as vault

CC0 = os.path.join(os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry"), "reference", "cc0-textures", "models")
FLAME, FIRE, MOON = (1.0, 0.60, 0.29), (1.0, 0.51, 0.20), (0.34, 0.60, 1.0)
LIGHTS = []
_candles = {}


def glow(at, color, power, size=6.0):
    LIGHTS.append({"kind": "point", "at": tuple(map(float, at)), "color": color, "power": power, "size": size})


def candle_light(x, y, z, power=12.0):
    """Candles close together light the room as one: a light for every 70 cm."""
    key = (round(x / 70), round(y / 70), round(z / 70))
    _candles.setdefault(key, []).append((x, y, z, power))


def gather_candles():
    for group in _candles.values():
        n = len(group)
        c = [sum(g[i] for g in group) / n for i in range(3)]
        glow((c[0], c[1], c[2] + 7), FLAME, sum(g[3] for g in group), 5.0 + min(8, n))


def fbox(m, f, x0, x1, z0, z1, d0, d1, rng, tone=1.0, style=DRESSED, wear=0.4):
    """A squared piece standing on a frame, from depth d0 to d1."""
    slab(m, f, x0, x1, z0, z1, d1, rng, tone, wear, style, sides=0)
    w = d1 - d0
    for o, u, n, v, a, b in ((f.at(x0, z0, d0), f.n, -f.u, f.v, w, z1 - z0), (f.at(x1, z0, d0), f.n, f.u, f.v, w, z1 - z0),
                             (f.at(x0, z1, d0), f.u, f.v, f.n, x1 - x0, w), (f.at(x0, z0, d0), f.u, -f.v, f.n, x1 - x0, w)):
        slab(m, Frame(o, u, n, v), 0, a, 0, b, 0, rng, tone, wear, style, sides=0)


def rod(m, a, b, r, rng, segs=7, tone=1.0, style=METAL, r1=None):
    a, b = np.asarray(a, float), np.asarray(b, float)
    r1 = r if r1 is None else r1
    d = unit(b - a)
    s = unit(np.cross(d, X if abs(d[0]) < 0.8 else Y))
    t = np.cross(d, s)
    length = float(np.linalg.norm(b - a)) / 100
    seed = rng.random()
    ring = [s * math.cos(math.tau * i / segs) + t * math.sin(math.tau * i / segs) for i in range(segs)]
    for i in range(segs):
        p, q = ring[i], ring[(i + 1) % segs]
        w = r / 100
        m.face([a + p * r, a + q * r, b + q * r1, b + p * r1], [p, q, q, p], [(5 + i * w, 5), (5 + (i + 1) * w, 5), (5 + (i + 1) * w, 5 + length), (5 + i * w, 5 + length)], (FAR, FAR), tone, seed, 0.3, style)
    for c, n, rr in ((a, -d, r), (b, d, r1)):
        if rr > 0.6:
            m.face([c + p * rr for p in ring], n, [(5 + p[0] * rr / 100, 5 + p[1] * rr / 100) for p in ring], (FAR, FAR), tone, seed, 0.3, style)


def sprite(m, at, width, height, seed):
    """A square the material turns to the camera: a fire, or the glow round a flame."""
    c = np.asarray(at, float)
    first = len(m.verts)
    m.verts += [c + X * a * 0.05 + Z * b * 0.05 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    m.normals += [Y] * 4
    m.uv[0] += [(0, 0), (1, 0), (1, 1), (0, 1)]
    m.uv[1] += [(width / 100, height / 100)] * 4
    m.uv[2] += [(1.0, seed)] * 4
    m.uv[3] += [(0.0, GLOW)] * 4
    m.faces.append([first, first + 1, first + 2, first + 3])


# ---- Fire and light ----

def torch(iron, fires, halos, f, x, rng, z=206.0):
    cup = f.at(x, z, 19)
    fbox(iron, f, x - 5, x + 5, z - 34, z + 4, 0, 2.5, rng, style=METAL)
    rod(iron, f.at(x, z - 26, 2), f.at(x, z - 3, 18), 1.6, rng)
    rod(iron, f.at(x, z - 4, 2), f.at(x, z - 4, 18), 1.2, rng)
    turned(iron, cup[0], cup[1], [(1.5, z - 12), (3, z - 8), (4, z - 2), (7.5, z + 5), (8, z + 8), (6.5, z + 8), (0, z + 5)], 9, rng, 1.0, METAL, lined=False)
    sprite(fires, f.at(x, z + 27, 19), 30, 48, rng.random())
    sprite(halos, f.at(x, z + 24, 24), 150, 150, rng.random())
    glow(f.at(x, z + 26, 25), FIRE, 95, 9)


def hoop(iron, wax, flames, halos, candle, x, y, z, r, count, rng, chains=4, spokes=True):
    """An iron ring of candles hung from the vault."""
    segs = max(16, int(r / 6))
    turned(iron, x, y, [(r - 1.6, z), (r + 1.6, z), (r + 1.6, z + 9), (r - 1.6, z + 9)], segs, rng, 1.0, METAL, lined=False)
    turned(iron, x, y, [(r - 1.6, z), (r - 1.6, z + 9)], segs, rng, 1.0, METAL, lined=False, inside=True)
    for i in range(count):
        a = math.tau * (i + 0.5) / count
        px, py = x + math.cos(a) * r, y + math.sin(a) * r
        turned(iron, px, py, [(1.0, z - 7), (2.2, z - 3), (2.0, z + 9), (5.6, z + 11), (6.0, z + 13)], 7, rng, 1.0, METAL, lined=False)
        candle(wax, flames, px, py, z + 7, rng.uniform(13, 24), rng, 2.4)
        if i % max(1, count // 8) == 0:
            sprite(halos, (px, py, z + 34), 105, 105, rng.random())
    if spokes:
        hub = z + r * 0.95
        for i in range(chains):
            a = math.tau * i / chains
            e = vec(math.cos(a), math.sin(a), 0)
            rod(iron, vec(x, y, z + 4.5) - e * (r if chains % 2 == 0 else 0), vec(x, y, z + 4.5) + e * r, 1.7, rng) if i < max(1, chains // 2) or chains % 2 else None
            rod(iron, vec(x, y, z + 8) + e * r, vec(x, y, hub), 1.1, rng, 5)
        turned(iron, x, y, [(0, z - 12), (3, z - 8), (5, z), (3, z + 8), (2, z + 12), (2, hub - 8), (4, hub - 4), (4, hub + 4), (1, hub + 8)], 8, rng, 1.0, METAL, lined=False)
        chain(iron, x, y, hub + 4, vault.ceiling(x, y) + 4, rng, link=13, thick=1.5)
    else:
        for i in range(chains):
            a = math.tau * i / chains + math.pi / 8
            px, py = x + math.cos(a) * r, y + math.sin(a) * r
            chain(iron, px, py, z + 6, vault.ceiling(px, py) + 4, rng, link=14, thick=1.6)


def hearth(low, wood, iron, wax, flames, fires, halos, f, x, rng, niche, candle):
    """A great open fire under a stone hood. Returns the opening."""
    arch, floor = niche(low, f, x, rng, half=100, sill=1, spring=112, rise=60, depth=88, back=0.25)
    for s in (-1, 1):
        a, b = sorted((x + s * 126, x + s * 152))
        fbox(low, f, a, b, 0, 176, -2, 17, rng)
        fbox(low, f, a - 3, b + 3, 0, 16, -2, 21, rng)
        fbox(low, f, a - 2, b + 2, 176, 187, -2, 22, rng)
        fbox(low, f, a - 4, b + 4, 187, 197, -2, 27, rng)
    fbox(low, f, x - 168, x + 168, 197, 212, -2, 33, rng, 1.0, CARVED)
    rows = [(212, 134, 25), (244, 120, 21), (276, 107, 16), (304, 95, 12), (330, 84, 7)]
    for (z0, h0, d0), (z1, h1, d1) in zip(rows, rows[1:]):
        parts = cuts(-1.0, 1.0, (0.5, 0.8), rng)
        for a, b in zip(parts, parts[1:]):
            p = [f.at(x + a * h0, z0, d0), f.at(x + b * h0, z0, d0), f.at(x + b * h1, z1, d1), f.at(x + a * h1, z1, d1)]
            w, h = (b - a) * h0 / 100, (z1 - z0) / 100
            low.face(p, unit(f.n * (z1 - z0) + f.v * (d0 - d1)), [(0, 0), (w, 0), (w, h), (0, h)], (w, h), 1.0, rng.random(), rng.random() * 0.7)
        for s in (-1, 1):
            p = [f.at(x + s * h0, z0, -1), f.at(x + s * h0, z0, d0), f.at(x + s * h1, z1, d1), f.at(x + s * h1, z1, -1)]
            low.face(p, f.u * s, [(0, 0), (0.2, 0), (0.2, 0.3), (0, 0.3)], (0.2, 0.3), 1.0, rng.random(), 0.3)
    # Andirons, logs and the fire.
    for s in (-1, 1):
        rod(iron, f.at(x + s * 42, 12, -74), f.at(x + s * 42, 12, -8), 2, rng)
        rod(iron, f.at(x + s * 42, 0, -10), f.at(x + s * 42, 44, -10), 2.2, rng)
        rod(iron, f.at(x + s * 42, 0, -70), f.at(x + s * 42, 12, -70), 2, rng)
    for a, b, z, d, r in ((-62, 58, 21, -56, 9), (-55, 64, 20, -30, 8), (-58, 40, 36, -44, 8), (-30, 60, 33, -36, 6)):
        rod(wood, f.at(x + a, z, d), f.at(x + b, z + rng.uniform(-3, 5), d + rng.uniform(-6, 6)), r, rng, 8, 0.35, DRESSED, r * 0.85)
    for a, d, w, h in ((-34, -48, 62, 82), (26, -44, 70, 98), (-4, -34, 76, 74), (48, -52, 46, 60)):
        sprite(fires, f.at(x + a, 26 + h / 2, d), w, h, rng.random())
    sprite(halos, f.at(x, 66, -8), 420, 340, rng.random())
    glow(f.at(x - 30, 60, -28), FIRE, 260, 20)
    glow(f.at(x + 32, 66, -24), FIRE, 260, 20)
    for i in range(9):
        c = f.at(x - 150 + i * 37 + rng.uniform(-9, 9), 212, 15 + rng.uniform(-6, 6))
        candle(wax, flames, c[0], c[1], 212, rng.uniform(7, 26), rng, rng.uniform(2.2, 3.2))
    return arch


def window(high, iron, glass, beams, f, x, rng):
    """A tall lancet of old blue glass, high in the wall, and the light that falls from it."""
    arch = Arch(x, 42, 520, 62, sill=424, ring=14, point=0.5)
    arch_soffit(high, f, arch, -34.0, 0.0, rng, stones=7, course=40)
    sill = Frame(f.at(x - 44, 424, -34), f.u, f.v, f.n)
    slab(high, sill, 0, 88, 0, 36, 0, rng, 1.0, 0.2, sides=0)
    line = arch_points(42, 62, 14, 0.5)
    pane = [f.at(x - 42, 424, -30), f.at(x + 42, 424, -30)] + [f.at(x - a, 520 + z, -30) for a, z in line]
    glass.face(pane, f.n, [(0, 0), (0.84, 0)] + [((42 - a) / 100, (96 + z) / 100) for a, z in line], (0.84, 1.58), 1.0, rng.random(), 0.0, GLOW)
    fbox(high, f, x - 3, x + 3, 424, 570, -31, -22, rng, 1.0, CARVED)
    fbox(high, f, x - 42, x + 42, 500, 505, -31, -24, rng, 1.0, CARVED)
    way = unit(f.n * 0.72 - Z * 0.69)
    LIGHTS.append({"kind": "area", "at": tuple(f.at(x, 505, 30)), "way": tuple(way), "size": (76, 140), "color": MOON, "power": 620})
    for k in range(3):
        a = f.at(x + (k - 1) * 24, 430 + 40 * k, -20)
        b = a + way * 560
        side = unit(np.cross(way, f.u)) if k == 1 else f.u
        w0, w1 = (62, 100) if k == 1 else (30, 70)
        p = [b - side * w1, b + side * w1, a + side * w0, a - side * w0]
        beams.face(p, unit(np.cross(p[1] - p[0], p[3] - p[0])), [(0, 0), (1, 0), (1, 1), (0, 1)], (1, 1), 1.0, rng.random(), 0, GLOW)
    return arch


# ---- Cloth ----

def banner(m, iron, f, x, z1, z0, w, rng, off=15.0):
    """Wool hung from an iron rod, falling in soft folds, cut to two tails."""
    rod(iron, f.at(x - w / 2 - 9, z1 + 3, off), f.at(x + w / 2 + 9, z1 + 3, off), 1.5, rng)
    for s in (-1, 1):
        rod(iron, f.at(x + s * (w / 2 + 3), z1 + 3, 0), f.at(x + s * (w / 2 + 3), z1 + 3, off), 1.2, rng)
        rod(iron, f.at(x + s * (w / 2 + 9), z1 + 3, off), f.at(x + s * (w / 2 + 14), z1 + 3, off), 2.8, rng, 6, r1=0.3)
    nx, nz, phase = 14, 22, rng.uniform(0, 6)
    grid, uvs = [], []
    for j in range(nz + 1):
        v = j / nz
        row, uv = [], []
        for i in range(nx + 1):
            u = i / nx
            tail = 34 * (0.5 - abs(u - 0.5)) * 2
            low = z0 + tail
            z = z1 + (low - z1) * v
            deep = 0.8 + 3.4 * v
            d = off + 1 + deep * (math.sin(u * 15.0 + phase + v * 0.8) * 0.7 + math.sin(u * 6.3 + phase * 2) * 0.6)
            row.append(f.at(x + (u - 0.5) * w * (1 - 0.03 * v), z, max(4.0, d)))
            uv.append((u, 1 - (z1 - z) / (z1 - z0)))
        grid.append(row)
        uvs.append(uv)
    _sheet(m, grid, uvs, f.n)


def runner(m, a, b, width, rng, z=1.9):
    """A long carpet from a to b (x, y)."""
    a, b = vec(*a, z), vec(*b, z)
    d = unit(b - a)
    s = vec(-d[1], d[0], 0)
    length = float(np.linalg.norm(b - a))
    nz, nx = max(2, int(length / 45)), 6
    grid, uvs = [], []
    for j in range(nz + 1):
        c = a + d * length * j / nz
        sway = 2.2 * math.sin(j * 0.9 + a[0])
        grid.append([c + s * ((i / nx - 0.5) * width + sway) + Z * 0.25 * math.sin(i * 2 + j * 1.3) for i in range(nx + 1)])
        uvs.append([(i / nx, length * j / nz / width / 2) for i in range(nx + 1)])
    _sheet(m, grid, uvs, Z)


def _sheet(m, grid, uvs, facing):
    p = np.array(grid)
    n = np.cross(np.gradient(p, axis=1), np.gradient(p, axis=0))
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    if float((n @ facing).mean()) < 0:
        n = -n
    for j in range(p.shape[0] - 1):
        for i in range(p.shape[1] - 1):
            at = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
            m.face([p[q] for q in at], [n[q] for q in at], [uvs[a][b] for a, b in at], (FAR, FAR), 1.0, 0.5, 0.0, DRESSED)


# ---- Furniture ----

def bookcase(low, wood, books, f, x, rng, niche, slates):
    arch, _ = niche(low, f, x, rng, half=126, sill=1, spring=214, rise=46, depth=62, back=0.2)
    left, right, back, front = x - 122, x + 122, -60, -14
    for p in (left, x - 2.5, right - 5):
        fbox(wood, f, p, p + 5, 0, 226, back, front, rng, 0.8)
    fbox(wood, f, left - 3, right + 3, 222, 232, back, front + 5, rng, 0.9)
    fbox(wood, f, left - 3, right + 3, 0, 9, back, front + 4, rng, 0.8)
    for k in range(6):
        z = 9 + k * 36.0
        if k:
            fbox(wood, f, left, right, z - 3, z, back, front - 1, rng, 0.8)
        for a, b in ((left + 6, x - 4), (x + 4, right - 7)):
            p = a + rng.uniform(0, 4)
            while p < b - 5:
                if rng.random() < 0.06:
                    p += rng.uniform(5, 18)
                    continue
                w, h, d = rng.uniform(2.6, 6.2), rng.uniform(19, 29), rng.uniform(0, 5)
                if p + w > b:
                    break
                _book(books, f, p, p + w - 0.25, z, z + h, front - 28, front - 4 - d, rng)
                if w > 3.4 and rng.random() < 0.13:  # some of the books are not books
                    e = front - 4 - d + 0.25
                    slates.face([f.at(p + 0.7, z + 3, e), f.at(p + w - 1, z + 3, e), f.at(p + w - 1, z + h - 3, e), f.at(p + 0.7, z + h - 3, e)], f.n,
                                [(0, 0), ((w - 1.7) / 100, 0), ((w - 1.7) / 100, (h - 6) / 100), (0, (h - 6) / 100)], ((w - 1.7) / 100, (h - 6) / 100), 1.0, rng.random(), 0.0 if rng.random() < 0.7 else 1.0, GLOW)
                p += w
    return arch


def _book(m, f, x0, x1, z0, z1, d0, d1, rng):
    tone, seed, wear = rng.uniform(0.55, 1.0), rng.random(), rng.random()
    bow = (x1 - x0) * 0.22
    w, h = (x1 - x0) / 100, (z1 - z0) / 100
    p = [f.at(x0, z0, d1 - bow), f.at(x1, z0, d1 - bow), f.at(x1, z1, d1 - bow), f.at(x0, z1, d1 - bow)]
    mid = [f.at((x0 + x1) / 2, z0, d1), f.at((x0 + x1) / 2, z1, d1)]
    nl, nr = unit(f.n - f.u * 0.8), unit(f.n + f.u * 0.8)
    m.face([p[0], mid[0], mid[1], p[3]], [nl, f.n, f.n, nl], [(0, 0), (w / 2, 0), (w / 2, h), (0, h)], (w, h), tone, seed, wear)
    m.face([mid[0], p[1], p[2], mid[1]], [f.n, nr, nr, f.n], [(w / 2, 0), (w, 0), (w, h), (w / 2, h)], (w, h), tone, seed, wear)
    slab(m, Frame(f.at(x0, z1, d0), f.u, f.v, f.n), 0, x1 - x0, 0, d1 - d0 - bow, 0, rng, 0.9, 0.2, CARVED, sides=0)
    for x, n in ((x0, -f.u), (x1, f.u)):
        m.face([f.at(x, z0, d0), f.at(x, z0, d1 - bow), f.at(x, z1, d1 - bow), f.at(x, z1, d0)], n, [(0, 0), (0.2, 0), (0.2, h), (0, h)], (FAR, FAR), tone, seed, wear)


# ---- Scanned models ----

class Prop:
    """Copies of one scanned model, gathered into one mesh in the game's space."""
    cache = {}

    def __init__(self, name):
        self.name, self.parts = name, []

    @classmethod
    def load(cls, model, tris):
        """One set of arrays per material: v, n, uv (per corner) and triangles, in game centimetres."""
        if model in cls.cache:
            return cls.cache[model]
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(CC0, model, model + ".gltf"))
        bpy.context.view_layer.update()
        new = [o for o in bpy.data.objects if o not in before]
        solid_ = [o for o in new if o.type == "MESH"]
        total = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in solid_)
        out = {}
        for o in solid_:
            if total > tris:
                mod = o.modifiers.new("Fewer", "DECIMATE")
                mod.ratio = tris / total
            me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
            me.transform(o.matrix_world)
            me.calc_loop_triangles()
            tri = np.array([t.loops for t in me.loop_triangles])
            corner = np.array([lp.vertex_index for lp in me.loops])
            v = np.array([q.co for q in me.vertices])[corner] * np.array((100, -100, 100))
            n = np.array([c.vector for c in me.corner_normals]) * np.array((1, -1, 1))
            uv = np.array([q.uv for q in me.uv_layers[0].data])
            slots = np.array([t.material_index for t in me.loop_triangles])
            for slot in np.unique(slots):
                kind = me.materials[slot].name.split(".")[0]
                have = out.setdefault(kind, {"v": [], "n": [], "uv": [], "f": [], "count": 0})
                pick = tri[slots == slot].ravel()
                have["v"].append(v[pick]); have["n"].append(n[pick]); have["uv"].append(uv[pick])
                have["f"].append(np.arange(len(pick)).reshape(-1, 3) + have["count"])
                have["count"] += len(pick)
        for o in new:
            bpy.data.objects.remove(o)
        # Corners that agree are one vertex again.
        for kind, h in out.items():
            data = np.concatenate([np.concatenate(h["v"]), np.concatenate(h["n"]), np.concatenate(h["uv"])], axis=1)
            _, first, back = np.unique(np.round(data * np.array([50] * 3 + [40] * 3 + [4000] * 2)), axis=0, return_index=True, return_inverse=True)
            faces = back.ravel()[np.concatenate(h["f"])]
            faces = faces[(faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 0] != faces[:, 2])]
            out[kind] = (data[first, :3], data[first, 3:6], data[first, 6:], faces)
        cls.cache[model] = out
        return out


PROPS = {}


def put(model, at, facing=None, yaw=None, scale=1.0, tris=6000, lean=None, turn=None):
    """Stands a model at a spot. facing: the way its front looks. lean: a rotation matrix applied first."""
    if yaw is None:
        yaw = math.atan2(facing[1], facing[0]) - math.pi / 2 if facing is not None else 0.0
    c, s = math.cos(yaw), math.sin(yaw)
    rot = np.array(((c, -s, 0), (s, c, 0), (0, 0, 1.0)))
    if lean is not None:
        rot = rot @ lean
    size = np.array(scale if isinstance(scale, (tuple, list)) else (scale,) * 3, float)
    for kind, (v, n, uv, faces) in Prop.load(model, tris).items():
        nn = (n / size) @ rot.T
        nn /= np.maximum(np.linalg.norm(nn, axis=1, keepdims=True), 1e-9)
        PROPS.setdefault(kind, Prop(kind)).parts.append(((v * size) @ rot.T + np.asarray(at, float), nn, uv, faces))


def spin(axis, degrees):
    a = math.radians(degrees)
    c, s = math.cos(a), math.sin(a)
    return np.array({"x": ((1, 0, 0), (0, c, -s), (0, s, c)), "y": ((c, 0, s), (0, 1, 0), (-s, 0, c)), "z": ((c, -s, 0), (s, c, 0), (0, 0, 1))}[axis], float)


def prop_arrays():
    """(name, V, N, UV(n x 8), faces) for every kind of prop."""
    for kind, prop in sorted(PROPS.items()):
        v, n, uv, f, count = [], [], [], [], 0
        for a, b, c, d in prop.parts:
            v.append(a); n.append(b); uv.append(c); f.append(d + count)
            count += len(a)
        uv = np.concatenate(uv)
        uv[:, 1] = 1.0 - uv[:, 1]  # Blender counts V upward, the kit and Unreal downward
        yield kind, np.concatenate(v), np.concatenate(n), np.concatenate([uv, np.zeros((len(uv), 6))], axis=1), np.concatenate(f).tolist()
