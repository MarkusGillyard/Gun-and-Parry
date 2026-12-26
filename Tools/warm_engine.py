#!/usr/bin/env python3
"""Reads the start of every engine asset once, in the order they lie on the disk, so the editor's first
start after the computer boots takes seconds, not many minutes. Copyright 2026-2027 Cinqic. All rights reserved.

    python3 -I Tools/warm_engine.py <engine root>

The editor looks at the header of each of the engine's assets when it starts, one after another, in no
useful order. On a spinning disk every one is a seek. Here many are asked for at once, so the disk can take
them in passing, and they then sit in memory. It only reads the engine. The list of files is kept in
Saved/engine_assets.txt, so the search is done once; delete that file after changing the engine.
"""
import os
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HEAD = 96 * 1024
AT_ONCE = 32
LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "engine_assets.txt")


def look(folder):
    """The folders and the assets (with the order they were laid down in) in one folder."""
    folders, found = [], []
    try:
        with os.scandir(folder) as entries:
            for entry in entries:
                if entry.is_dir(follow_symlinks=False):
                    folders.append(entry.path)
                elif entry.name.endswith((".uasset", ".umap")):
                    found.append((entry.inode(), entry.path))
    except OSError:
        pass
    return folders, found


def assets(root, pool):
    if os.path.exists(LIST):
        with open(LIST, encoding="utf-8") as handle:
            lines = handle.read().splitlines()
        if lines and lines[0] == root:
            return lines[1:]
    level, found = [os.path.join(root, "Engine", part) for part in ("Content", "Plugins")], []
    while level:
        looked = list(pool.map(look, level))
        level = [f for folders, _ in looked for f in folders]
        found += [f for _, some in looked for f in some]
    paths = [path for _, path in sorted(found)]
    os.makedirs(os.path.dirname(LIST), exist_ok=True)
    with open(LIST, "w", encoding="utf-8") as handle:
        handle.write("\n".join([root] + paths))
    return paths


def head(path):
    try:
        handle = os.open(path, os.O_RDONLY)
    except OSError:
        return 0
    try:
        return 1 if os.pread(handle, HEAD, 0) else 0
    finally:
        os.close(handle)


def main():
    start = time.time()
    with ThreadPoolExecutor(AT_ONCE) as pool:
        paths = assets(sys.argv[1], pool)
        print(f"warm_engine: {len(paths)} assets listed after {time.time() - start:.0f} s", flush=True)
        count = sum(pool.map(head, paths, chunksize=1))
    print(f"warm_engine: {count} read after {time.time() - start:.0f} s", flush=True)


if __name__ == "__main__":
    main()
