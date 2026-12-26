#!/usr/bin/env python3
"""Downloads the CC0 textures and models the Undercroft uses, from Poly Haven, and checks every file.

Copyright 2026-2027 Cinqic. All rights reserved. (The downloads are CC0: see Docs/LICENSES.md.)

    python3 -I Tools/art/get_cc0.py            into $GP_STORAGE/reference/cc0-textures
    python3 -I Tools/art/get_cc0.py --list     only names and sizes

The sources stay outside the repository; Tools/blender/build_undercroft.py and
Tools/editor/build_undercroft.py read them from there.
"""
import hashlib
import json
import os
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.join(os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry"), "reference", "cc0-textures")
AGENT = {"User-Agent": "Mozilla/5.0 asset-script"}
TEXTURES = {"rock_08": "2k", "rock_01": "2k", "medieval_wood": "2k", "quatrefoil_jacquard_fabric": "1k", "dirty_carpet": "1k", "metal_plate_02": "1k"}
MODELS = {"gothic_statue": "2k", "antique_estoc": "1k", "kite_shield": "1k", "large_castle_door": "2k", "GothicCabinet_01": "1k",
          "GothicCommode_01": "1k", "WoodenChair_01": "1k", "treasure_chest": "1k"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=90) as reply:
        return reply.read()


def wanted():
    """(url, md5, size, path) for every file."""
    out = []

    def one(item):
        name, size, model = item
        files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
        rows = []
        if model:
            entry = files["gltf"][size]["gltf"]
            rows.append((entry["url"], entry["md5"], entry["size"], f"models/{name}/{name}.gltf"))
            for path, inc in entry["include"].items():
                if ".." in path or path.startswith("/"):
                    raise RuntimeError("odd path in " + name)
                rows.append((inc["url"], inc["md5"], inc["size"], f"models/{name}/{path}"))
        else:
            for kind in ("Diffuse", "nor_dx", "arm"):
                entry = files[kind][size]["jpg"]
                rows.append((entry["url"], entry["md5"], entry["size"], f"textures/{name}_{kind.lower()}.jpg"))
        return rows
    with ThreadPoolExecutor(8) as pool:
        for rows in pool.map(one, [(n, s, False) for n, s in TEXTURES.items()] + [(n, s, True) for n, s in MODELS.items()]):
            out += rows
    return out


def fetch(row):
    url, md5, _, path = row
    full = os.path.join(ROOT, path)
    if os.path.exists(full) and hashlib.md5(open(full, "rb").read()).hexdigest() == md5:
        return 0
    data = get(url)
    if hashlib.md5(data).hexdigest() != md5:
        raise RuntimeError("wrong checksum: " + path)
    os.makedirs(os.path.dirname(full), exist_ok=True)
    with open(full + ".part", "wb") as handle:
        handle.write(data)
    os.replace(full + ".part", full)
    return len(data)


def main():
    rows = wanted()
    print(f"{len(rows)} files, {sum(r[2] for r in rows) / 1e6:.1f} MB")
    if "--list" in sys.argv:
        return
    with ThreadPoolExecutor(8) as pool:
        print(f"downloaded {sum(pool.map(fetch, rows)) / 1e6:.1f} MB; every checksum matches")


if __name__ == "__main__":
    main()
