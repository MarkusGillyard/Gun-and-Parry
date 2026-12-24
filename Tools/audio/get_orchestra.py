#!/usr/bin/env python3
"""Fetches the recordings the music is played with. Copyright 2026-2027 Cinqic. All rights reserved.

    python3 -I Tools/audio/get_orchestra.py [folder]

Only the instruments the score uses, about 2 GB, into Cinqic Storage by default (never the repository):
  vsco/   VS Chamber Orchestra: Community Edition, Versilian Studios (CC0)
  vcsl/   Versilian Community Sample Library: tubular bells and a gong (CC0)
  choir/  epic-choir v1.0 by thepok, made from VocalSet (CC BY 4.0: credit needed, Docs/LICENSES.md)
Every file is checked: the CC0 files against the Git object ids of a pinned commit, the choir against
its published size and SHA-256. Files already there and right are kept. Standard library only.
"""
import concurrent.futures
import hashlib
import json
import os
import sys
import urllib.parse
import urllib.request
import zipfile

OUT = sys.argv[1] if len(sys.argv) > 1 else "/media/cinqic/Cinqic Storage/GunParry/audio-libs"
AGENT = {"User-Agent": "sample-fetch"}
SETS = {
    "vsco": ("sgossner/VSCO-2-CE", "master", [
        "LICENSE",
        "Strings/Violin Section/susVib", "Strings/Violin Section/Spic", "Strings/Violin Section/Trem",
        "Strings/Viola Section/susvib", "Strings/Viola Section/spic", "Strings/Viola Section/trem",
        "Strings/Cello Section/susvib", "Strings/Cello Section/spic", "Strings/Cello Section/trem",
        "Strings/Solo Contrabass/SusVib", "Strings/Solo Contrabass/Spic", "Strings/Solo Contrabass/Trem",
        "Strings/Solo Violin/Arco Vib", "Strings/Harp",
        "Brass/F Horn/sus", "Brass/F Horn/stac", "Brass/Tenor Trombone/sus", "Brass/Tenor Trombone/stac",
        "Brass/Trumpet/sus", "Brass/Trumpet/stac", "Brass/Tuba/sus", "Brass/Tuba/stac", "Keys/Organ",
        "Percussion/Timpani", "VSCO 1 Percussion/drums/bass", "VSCO 1 Percussion/drums/tenor",
        "VSCO 1 Percussion/varMetal/Cymbals"]),
    "vcsl": ("sgossner/VCSL", "master", [
        "LICENSE", "Idiophones/Struck Idiophones/Tubular Bells 1", "Idiophones/Struck Idiophones/Gong 1"]),
}
CHOIR = "thepok/epic-choir"


def get(url, tries=4):
    for attempt in range(tries):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as reply:
                return reply.read()
        except OSError:
            if attempt == tries - 1:
                raise


def api(path):
    return json.loads(get("https://api.github.com/" + path))


def blob_id(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def fetch(url, path, good):
    if os.path.exists(path):
        with open(path, "rb") as handle:
            if good(handle.read()):
                return 0
    data = get(url)
    if not good(data):
        raise SystemExit(f"{url}: not the file that was published")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".part", "wb") as handle:
        handle.write(data)
    os.replace(path + ".part", path)
    return len(data)


def main():
    pins_path = os.path.join(OUT, "pins.json")
    pins = json.load(open(pins_path)) if os.path.exists(pins_path) else {}
    jobs = []
    for name, (repo, branch, wanted) in SETS.items():
        commit = pins.setdefault(name, api(f"repos/{repo}/commits/{branch}")["sha"])
        for item in api(f"repos/{repo}/git/trees/{commit}?recursive=1")["tree"]:
            path = item["path"]
            if item["type"] != "blob" or not any(path == w or path.startswith(w + "/") for w in wanted):
                continue
            if not (path == "LICENSE" or path.lower().endswith((".wav", ".txt"))):
                continue
            url = f"https://raw.githubusercontent.com/{repo}/{commit}/{urllib.parse.quote(path)}"
            jobs.append((url, os.path.join(OUT, name, path), lambda data, sha=item["sha"]: blob_id(data) == sha))
    release = api(f"repos/{CHOIR}/releases/tags/v1.0")
    zips = []
    for asset in release["assets"]:
        digest = asset.get("digest") or ""
        path = os.path.join(OUT, "choir", asset["name"])
        zips.append(path)
        jobs.append((asset["browser_download_url"], path, lambda data, size=asset["size"], digest=digest:
                     len(data) == size and (not digest or digest == "sha256:" + hashlib.sha256(data).hexdigest())))
    os.makedirs(OUT, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        sizes = list(pool.map(lambda job: fetch(*job), jobs))
    for path in zips:
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                target = os.path.normpath(os.path.join(OUT, "choir", info.filename))
                if not target.startswith(os.path.join(OUT, "choir") + os.sep):
                    raise SystemExit(f"{path}: {info.filename} would land outside its folder")
                if not info.is_dir() and not (os.path.exists(target) and os.path.getsize(target) == info.file_size):
                    archive.extract(info, os.path.join(OUT, "choir"))
    json.dump(pins, open(pins_path, "w"), indent=1)
    print(f"{len(jobs)} files checked, {sum(sizes) / 1e6:.0f} MB fetched, in {OUT}")


if __name__ == "__main__":
    main()
