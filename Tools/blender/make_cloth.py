# Weaves the hall's banners and carpets: our own designs, drawn as numbers. Copyright 2026-2027 Cinqic. All rights reserved.
#
#   Tools/blender/run_blender.sh Tools/blender/make_cloth.py     writes SourceArt/Undercroft/Cloth/{banner_sun,banner_night,carpet}.png
#
# Kept muted on purpose: vivid red, blue and green belong to the fight (Docs/DECISIONS.md, 2026-12-25).
import os

import bpy
import numpy as np

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Undercroft", "Cloth")
rng = np.random.default_rng(7)


def noise(h, w, cells):
    grid = rng.random((cells * h // max(h, w) + 2, cells * w // max(h, w) + 2))
    y, x = np.linspace(0, grid.shape[0] - 1.001, h), np.linspace(0, grid.shape[1] - 1.001, w)
    i, j = y.astype(int), x.astype(int)
    a, b = (y - i)[:, None], (x - j)[None, :]
    a, b = a * a * (3 - 2 * a), b * b * (3 - 2 * b)
    g = lambda p, q: grid[np.ix_(p, q)]
    return (g(i, j) * (1 - b) + g(i, j + 1) * b) * (1 - a) + (g(i + 1, j) * (1 - b) + g(i + 1, j + 1) * b) * a


def soft(d, edge=0.004):
    """1 inside (d < 0), 0 outside, with a soft edge."""
    return np.clip(0.5 - d / edge, 0, 1)


def finish(name, layers, base, h, w):
    c = np.ones((h, w, 3)) * np.array(base)
    for mask, colour in layers:
        c = c * (1 - mask[..., None]) + np.array(colour) * mask[..., None]
    y, x = np.mgrid[0:h, 0:w]
    weave = 0.90 + 0.06 * np.sin(x * np.pi / 2) * np.sin(y * np.pi / 2) + 0.06 * rng.random((h, w))
    age = 0.72 + 0.42 * noise(h, w, 7) + 0.14 * (noise(h, w, 40) - 0.5)
    c = np.clip(c * (weave * age)[..., None], 0, 1)
    os.makedirs(OUT, exist_ok=True)
    image = bpy.data.images.new(name, w, h)
    image.pixels.foreach_set(np.concatenate([c, np.ones((h, w, 1))], axis=2)[::-1].astype(np.float32).ravel())
    image.filepath_raw, image.file_format = os.path.abspath(os.path.join(OUT, name + ".png")), "PNG"
    image.save()
    print(name, w, h)


def banner(name, base, thread, dark, sun):
    w, h = 512, 1536
    v, u = np.mgrid[0:h, 0:w]
    u, v = (u + 0.5) / w - 0.5, (v + 0.5) / w  # both in banner widths; v runs down
    tall = h / w
    layers = []
    edge = 0.5 - np.abs(u)
    layers += [(soft(np.abs(edge - 0.055) - 0.014), thread), (soft(np.abs(edge - 0.095) - 0.004), thread)]
    # A lattice of small lozenges over the field.
    a, b = (u + v) * 5.0, (u - v) * 5.0
    cell = np.maximum(np.abs(a - np.round(a)), np.abs(b - np.round(b)))
    layers.append((soft(np.abs(cell - 0.46) - 0.016, 0.02) * (edge > 0.12) * 0.5, dark))
    layers.append((soft(np.hypot(a - np.round(a), b - np.round(b)) - 0.09, 0.03) * (edge > 0.12) * 0.55, thread))
    # The device: a ring with a blade through it.
    cy = 0.95
    r, t = np.hypot(u, v - cy), np.arctan2(u, v - cy)
    layers.append((soft(r - 0.36), base))
    layers += [(soft(np.abs(r - 0.265) - 0.022), thread), (soft(np.abs(r - 0.315) - 0.005), thread)]
    if sun:
        ray = np.abs(((t / (2 * np.pi) * 16) % 1) - 0.5) * 2
        layers.append((soft(r - (0.335 + 0.075 * ray), 0.006) * (r > 0.33), thread))
    else:
        # Two blades crossed behind a five-petalled blossom.
        for s in (-1, 1):
            across = np.abs(u * np.cos(0.62) + s * (v - cy) * np.sin(0.62))
            along = s * u * np.sin(0.62) - (v - cy) * np.cos(0.62)
            layers.append((soft(np.where(np.abs(along) < 0.255, across - 0.013, 1)), thread))
        petal = np.abs(np.cos(t * 2.5 + np.pi / 2))
        notch = 0.030 * np.clip(petal * 12 - 11, 0, 1)
        blossom = (0.60, 0.43, 0.45)
        layers += [(soft(r - (0.050 + 0.128 * petal ** 0.55 - notch) - 0.010), base), (soft(r - (0.050 + 0.128 * petal ** 0.55 - notch)), blossom)]
        layers += [(soft(np.abs(r - 0.062) - 0.012 * (petal > 0.8), 0.006) * (petal > 0.8), thread), (soft(r - 0.030), base), (soft(r - 0.018), thread)]
        beads = np.abs(((t / (2 * np.pi) * 28) % 1) - 0.5) * 2
        layers.append((soft(np.abs(r - 0.35) - 0.010 * np.clip(beads * 2 - 0.6, 0, 1)), thread))
    if sun:
        layers.append((soft(np.where((v > 0.42) & (v < 1.40), np.abs(u) - np.minimum(0.026, (1.40 - v) * 0.22), 1)), thread))
        layers.append((soft(np.where((v > 0.50) & (v < 1.30), np.abs(u) - 0.004, 1)), dark))
        layers.append((soft(np.where(np.abs(v - 0.44) < 0.014, np.abs(u) - 0.125, 1)), thread))
        layers.append((soft(np.where((v > 0.29) & (v < 0.44), np.abs(u) - 0.012, 1)), thread))
        layers.append((soft(np.hypot(u, v - 0.275) - 0.026), thread))
    # Bands toward the tails.
    for y, half in ((1.98, 0.016), (2.05, 0.006), (2.44, 0.016)):
        layers.append((soft(np.abs(v - y) - half) * (edge > 0.07), thread))
    zig = np.abs(((u * 8) % 1) - 0.5) * 0.12
    layers.append((soft(np.abs(v - 2.21 - zig) - 0.014) * (edge > 0.12), thread))
    finish(name, layers, base, h, w)


def carpet():
    # Repeats along its length: one picture is two widths long, mirrored in both directions.
    w, h = 512, 1024
    v, u = np.mgrid[0:h, 0:w]
    u, v = (u + 0.5) / w - 0.5, (v + 0.5) / w - 1.0
    base, field, gold, cream, slate = (0.24, 0.135, 0.095), (0.30, 0.175, 0.115), (0.55, 0.42, 0.23), (0.62, 0.55, 0.42), (0.17, 0.21, 0.23)
    edge = 0.5 - np.abs(u)
    layers = [(soft(0.17 - edge), field)]
    layers.append((soft(np.abs(edge - 0.105) - 0.052), slate))
    k = np.abs(((v * 8) % 1) - 0.5) * 2
    layers.append((soft(np.abs(edge - 0.105) - 0.040 * k, 0.006), gold))
    layers.append((soft(np.abs(edge - 0.105) - 0.018 * k, 0.006), base))
    for at, half in ((0.040, 0.005), (0.165, 0.007), (0.185, 0.003)):
        layers.append((soft(np.abs(edge - at) - half), cream))
    for cy, big in ((0.0, 1.0), (-0.5, 0.62), (0.5, 0.62), (-1.0, 1.0), (1.0, 1.0)):
        x, y = np.abs(u), np.abs(v - cy)
        d = x * 1.0 + y * 0.72
        inside = edge > 0.20
        for size, colour in ((0.27, gold), (0.255, base), (0.20, cream), (0.19, slate), (0.115, gold), (0.10, base), (0.045, cream)):
            step = np.round((x - y) * 34) / 34 * 0.0
            layers.append((soft(d - size * big + step) * inside, colour))
        t = np.arctan2(u, v - cy)
        r = np.hypot(u, v - cy)
        layers.append((soft(np.abs(r - 0.145 * big) - 0.013 * big * np.abs(np.cos(t * 4))) * inside, gold))
    finish("carpet", layers, base, h, w)


if __name__ == "__main__":
    banner("banner_sun", (0.34, 0.215, 0.10), (0.74, 0.60, 0.33), (0.20, 0.12, 0.06), True)
    banner("banner_night", (0.125, 0.165, 0.185), (0.62, 0.58, 0.47), (0.07, 0.09, 0.105), False)
    carpet()
