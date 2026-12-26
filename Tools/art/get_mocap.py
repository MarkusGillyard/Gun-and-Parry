#!/usr/bin/env python3
"""Downloads the recorded human performances the Shadows' animation is made from, and checks every file.

Copyright 2026-2027 Cinqic. All rights reserved. (The recordings are not ours: see Docs/LICENSES.md for their
licenses and the credits they need.)

    python3 -I Tools/art/get_mocap.py            into $GP_STORAGE/downloads/mocap
    python3 -I Tools/art/get_mocap.py --check    only checks what is there

The recordings stay outside the repository; Tools/blender/shadow_mocap.py reads them from there.
"""
import hashlib
import io
import os
import sys
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.join(os.environ.get("GP_STORAGE", "/media/cinqic/Cinqic Storage/GunParry"), "downloads", "mocap")
AGENT = {"User-Agent": "Mozilla/5.0 asset-script"}
ACCAD = "https://accad.osu.edu/sites/accad.osu.edu/files/"
CMU = "https://raw.githubusercontent.com/meshula/cmu-mocap/09a07f54f3bbb58797325f009282d0b2048a2871/data/"
STYLE = "https://drive.google.com/uc?export=download&id="
# where it goes: (where it comes from, SHA-256)
FILES = {
    "accad/Male1_bvh.zip": (ACCAD + "Male1_bvh.zip", "1cd26aeac2ee7f20e3c0fe5082e633201bb136a714ae8f684a4f34c4421f4627"),
    "accad/Male2_bvh.zip": (ACCAD + "Male2_bvh.zip", "f30dc56f8557d4b9f1bd6b8b0c4218c076471de0a9c1a20f3bc4a8b776cc14b1"),
    "cmu/bvh/79_86.bvh": (CMU + "079/79_86.bvh", "fabe071c2c3fb0a636035cca5d82ff282f851d711cf1b3736e2b12d355283056"),
    "cmu/bvh/90_18.bvh": (CMU + "090/90_18.bvh", "32a6bcf85820af466fb141f7e05a7131fbb7d0b76a4f7d407379c6f9457cac10"),
    "style/Angry_ID.bvh": (STYLE + "1IkuqysWxOZiPN9nGLOXke-L-EH6uPJfv", "695db2d55a6af60e903afc9d797c92699e54b9c5cf98e74ab91bad704666f265"),
    "style/Heavyset_ID.bvh": (STYLE + "1dWSuzJitc3AyoKQbX_ifkolLUDjOrIou", "af92a3154ff35d4e287f05885e27d5aa14f541894973fe69d9405feaf0d6ad9e"),
}


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".part", "wb") as handle:
        handle.write(data)
    os.replace(path + ".part", path)


def fetch(item):
    name, (url, wanted) = item
    path = os.path.join(ROOT, name)
    data, new = b"", 0
    if os.path.exists(path):
        with open(path, "rb") as handle:
            data = handle.read()
    if hashlib.sha256(data).hexdigest() != wanted:
        if "--check" in sys.argv:
            raise RuntimeError("missing or changed: " + name)
        with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=90) as reply:
            data = reply.read()
        if hashlib.sha256(data).hexdigest() != wanted:
            raise RuntimeError("wrong checksum: " + name)
        put(path, data)
        new = len(data)
    if name.endswith(".zip"):
        folder = path[:-4]
        with zipfile.ZipFile(io.BytesIO(data)) as pack:
            for entry in pack.infolist():
                target = os.path.normpath(os.path.join(folder, entry.filename))
                if entry.is_dir() or not entry.filename.endswith(".bvh"):
                    continue
                if not target.startswith(folder + os.sep):
                    raise RuntimeError("odd path in " + name)
                if not os.path.exists(target) and "--check" not in sys.argv:
                    put(target, pack.read(entry))
    return new


def main():
    with ThreadPoolExecutor(4) as pool:
        got = sum(pool.map(fetch, FILES.items()))
    print(f"{len(FILES)} files in {ROOT}; downloaded {got / 1e6:.1f} MB; every checksum matches")


if __name__ == "__main__":
    main()
