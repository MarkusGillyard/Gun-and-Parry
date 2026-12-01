#!/usr/bin/env python3
# Checks Markus's drawn art against the five colors before it goes into the game.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/proof/check_art.py [file.png ...]
#
# With no arguments it checks SourceArt/Opening/still_1.png ... still_6.png and SourceArt/UI/logo.png
# (whichever exist). The opening and the logo are drawn over the color pass, so the game shows them
# exactly as drawn: every visible pixel should be Crimson, Azure or Emerald exactly, or a grey on the
# line from ink black to chalk white (section 14; the same rule as the color proof). Soft brush edges
# between two colors make off-line pixels; a few are fine, so this reports rather than refuses:
#   - the share of visible pixels that are off the palette, and the most common offenders;
#   - fully transparent pixels (the logo's background) are ignored.
# Standard library only.
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from check_colors import HUES, REPO, hexcode, on_ramp, palette, read_png  # noqa: E402

DEFAULT = [os.path.join("SourceArt", "Opening", f"still_{n}.png") for n in range(1, 7)] + [os.path.join("SourceArt", "UI", "logo.png")]


def check(path, pal):
    width, height, pixels = read_png(path, alpha=True)
    ink, chalk = pal["Ink"], pal["Chalk"]
    hues = {pal[n] for n in HUES}
    visible = off = 0
    bad = {}
    cache = {}
    for line in pixels:
        for p in line:
            if len(p) == 4 and p[3] == 0:
                continue
            visible += 1
            c = p[:3]
            if c in hues:
                continue
            verdict = cache.get(c)
            if verdict is None:
                verdict = cache[c] = on_ramp(c, ink, chalk)
            if not verdict:
                off += 1
                bad[c] = bad.get(c, 0) + 1
    share = off / max(1, visible)
    worst = ", ".join(f"{hexcode(c)} x{n}" for c, n in sorted(bad.items(), key=lambda kv: -kv[1])[:6])
    aspect = width / max(1, height)
    note = "" if "logo" in os.path.basename(path) or abs(aspect - 16 / 9) < 0.02 else f"  (aspect {aspect:.2f}; stills look best at 16:9)"
    print(f"{os.path.relpath(path, REPO)}: {width} x {height}, {share:.2%} of visible pixels off the palette{note}")
    if worst:
        print(f"    most common off-palette colors: {worst}")
    return share


def main(argv):
    paths = argv or [os.path.join(REPO, p) for p in DEFAULT if os.path.isfile(os.path.join(REPO, p))]
    if not paths:
        print("no art yet: put still_1.png ... still_6.png in SourceArt/Opening and logo.png in SourceArt/UI")
        return 0
    pal = palette()
    print("palette: " + ", ".join(f"{n} {hexcode(pal[n])}" for n in pal))
    for path in paths:
        check(path, pal)
    print("Under about 2% is soft brush edges; more means a color is off (pick it from the palette above).")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
