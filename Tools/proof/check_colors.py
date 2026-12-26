#!/usr/bin/env python3
# Checks a capture of L_ColorProof against the five colors (First Direction section 14).
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   python3 -I Tools/proof/check_colors.py <capture.png> [--raw | --signals] [--json out.json]
#
# The capture comes from the game's -GPShot=<file.png>, which also writes <file>.json with the
# screen position of every swatch. Without --raw (color pass on) it requires:
#   1. every Crimson, Azure and Emerald swatch, at every brightness, is exactly its hex value;
#   2. every Ink swatch is exactly #0A0A0C, and Chalk swatches at full brightness are #F3F0EA up to
#      the paper grain: on the grey line and no more than GRAIN of the way from chalk toward ink
#      (Tools/editor/shaders/ColorSnap.hlsl darkens the top band by |grain| * 0.03, |grain| <= 0.5);
#   3. every pixel of the whole frame is one of the three hues exactly, or a grey on the line from
#      ink black to chalk white (greys are allowed for shading), within 1/255 per channel.
# With --signals (the game run with -GPNatural, the look the hall has) it requires only what a fight needs:
# every Crimson, Azure and Emerald swatch that gives its own light is exactly its hex value, however bright.
# With --raw (the game run with -GPRawTonemap) it only measures how far the default filmic
# tonemapper moves each swatch from its hex value, and never fails.
# Standard library only: FLOWBOX has no numpy.
import json
import math
import os
import struct
import sys
import zlib

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
NAMES = ["Ink", "Chalk", "Crimson", "Azure", "Emerald"]
HUES = ["Crimson", "Azure", "Emerald"]
GRAIN = 0.015  # the deepest the paper grain darkens full chalk, as a share of the ink-to-chalk line
ROUND = 0.75    # 8-bit steps the picture may lose on the way out: a quarter in the 10-bit image, a half in the 8-bit one


def read_png(path, alpha=False):
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG: " + path)
    pos, idat, width, height, ctype = 8, b"", 0, 0, 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or ctype not in (2, 6) or interlace:
                raise ValueError(f"unsupported PNG (depth {depth}, color type {ctype}, interlace {interlace})")
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
        pos += 12 + length
    channels = 4 if ctype == 6 else 3
    raw = zlib.decompress(idat)
    stride = width * channels
    rows, prev = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = prev[i]
            upleft = prev[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + left) & 255
            elif kind == 2:
                line[i] = (line[i] + up) & 255
            elif kind == 3:
                line[i] = (line[i] + ((left + up) >> 1)) & 255
            elif kind == 4:
                p = left + up - upleft
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - upleft)
                line[i] = (line[i] + (left if pa <= pb and pa <= pc else up if pb <= pc else upleft)) & 255
        rows.append(bytes(line))
        prev = line
    keep = 4 if alpha and channels == 4 else 3
    pixels = [[tuple(row[x * channels:x * channels + keep]) for x in range(width)] for row in rows]
    return width, height, pixels


def palette():
    with open(os.path.join(REPO, "Data", "Palette.json"), encoding="utf-8") as handle:
        data = json.load(handle)
    return {n: tuple(int(data[n][i:i + 2], 16) for i in (1, 3, 5)) for n in NAMES}


def hexcode(c):
    return "#%02X%02X%02X" % c


def hue_degrees(c):
    r, g, b = (v / 255.0 for v in c)
    return math.degrees(math.atan2(math.sqrt(3) * (g - b), 2 * r - g - b)) % 360


def on_ramp(c, ink, chalk):
    """True if c is a grey between ink and chalk (within 1/255 per channel)."""
    best = None
    for channel in range(3):
        span = chalk[channel] - ink[channel]
        if span:
            t = (c[channel] - ink[channel]) / span
            best = t if best is None else best
            break
    t = min(1.0, max(0.0, best))
    for tt in (t - 0.004, t, t + 0.004):
        if all(abs(c[k] - (ink[k] + tt * (chalk[k] - ink[k]))) <= 1.0 + 1e-6 for k in range(3)):
            return True
    return False


def ramp_depth(c, ink, chalk):
    """How far c sits from chalk toward ink, 0 (chalk) to 1 (ink), from the widest channel."""
    k = max(range(3), key=lambda i: abs(chalk[i] - ink[i]))
    return (chalk[k] - c[k]) / (chalk[k] - ink[k])


def block(pixels, width, height, x, y, radius):
    out = []
    for yy in range(int(round(y)) - radius, int(round(y)) + radius + 1):
        for xx in range(int(round(x)) - radius, int(round(x)) + radius + 1):
            if 0 <= xx < width and 0 <= yy < height:
                out.append(pixels[yy][xx])
    return out


def main(argv):
    if not argv or argv[0].startswith("-"):
        print(__doc__ or "usage: check_colors.py <capture.png> [--raw | --signals] [--json out.json]")
        return 2
    png, raw, signals = argv[0], "--raw" in argv, "--signals" in argv
    out_json = argv[argv.index("--json") + 1] if "--json" in argv else None
    width, height, pixels = read_png(png)
    with open(os.path.splitext(png)[0] + ".json", encoding="utf-8") as handle:
        meta = json.load(handle)
    pal = palette()
    ink, chalk = pal["Ink"], pal["Chalk"]
    hue_set = {pal[n] for n in HUES}

    results, failures = [], []
    for swatch in sorted(meta["swatches"], key=lambda s: s["tag"]):
        _, color, kind, level = swatch["tag"].split("|")
        if signals and not (kind == "Unlit" and color in HUES and float(level) >= 1.0):
            continue
        sample = block(pixels, width, height, swatch["x"], swatch["y"], 4)
        counts = {}
        for c in sample:
            counts[c] = counts.get(c, 0) + 1
        mode, mode_count = max(counts.items(), key=lambda kv: kv[1])
        target = pal[color]
        exact = sum(1 for c in sample if c == target) / max(1, len(sample))
        row = {"color": color, "kind": kind, "level": level, "x": swatch["x"], "y": swatch["y"],
               "measured": hexcode(mode), "target": hexcode(target), "exact_share": round(exact, 3),
               "max_channel_error": max(abs(mode[k] - target[k]) for k in range(3))}
        if color in HUES:
            row["hue_shift_deg"] = round(((hue_degrees(mode) - hue_degrees(target) + 180) % 360) - 180, 1)
        if not raw:
            if color in HUES or color == "Ink":
                need = "exact"
                ok = exact == 1.0
            elif kind == "Unlit" and float(level) >= 1.0:
                need = "chalk + grain"
                ok = all(on_ramp(c, ink, chalk) and ramp_depth(c, ink, chalk) <= GRAIN + ROUND / (chalk[0] - ink[0]) for c in sample)
            else:
                need = "grey ramp"
                ok = all(on_ramp(c, ink, chalk) for c in sample)
            row["requirement"], row["pass"] = need, ok
            if not ok:
                failures.append(f"{color} {kind} {level}: measured {hexcode(mode)}, needs {need} {hexcode(target)}")
        results.append(row)

    frame = {"pixels": width * height}
    if not raw and not signals:
        bad = {}
        hues = greys = 0
        cache = {}
        for line in pixels:
            for c in line:
                if c in hue_set:
                    hues += 1
                    continue
                verdict = cache.get(c)
                if verdict is None:
                    verdict = cache[c] = on_ramp(c, ink, chalk)
                if verdict:
                    greys += 1
                else:
                    bad[c] = bad.get(c, 0) + 1
        frame.update({"exact_hue_pixels": hues, "grey_ramp_pixels": greys, "off_palette_pixels": sum(bad.values()),
                      "worst_off_palette": [[hexcode(c), n] for c, n in sorted(bad.items(), key=lambda kv: -kv[1])[:10]]})
        if bad:
            failures.append(f"{sum(bad.values())} pixels are neither a palette hue nor on the ink-chalk grey line")

    print(f"capture: {png} ({width}x{height}), mode: {'raw tonemapper (color pass off)' if raw else 'color pass on'}")
    print("| Swatch | Kind | Level | Measured | Target | Exact share | Max error" + (" |" if raw else " | Requirement | Result |"))
    print("|---|---|---|---|---|---|---" + ("|" if raw else "|---|---|"))
    for r in results:
        extra = f" (hue {r['hue_shift_deg']:+.1f} deg)" if "hue_shift_deg" in r and raw else ""
        tail = " |" if raw else f" | {r['requirement']} | {'pass' if r['pass'] else 'FAIL'} |"
        print(f"| {r['color']} | {r['kind']} | {r['level']} | {r['measured']}{extra} | {r['target']} | {r['exact_share']:.3f} | {r['max_channel_error']}{tail}")
    print("frame: " + json.dumps(frame))
    if out_json:
        with open(out_json, "w", encoding="utf-8") as handle:
            json.dump({"capture": png, "raw": raw, "swatches": results, "frame": frame, "failures": failures}, handle, indent=2)
    if raw:
        return 0
    if failures:
        print("FAIL")
        for f in failures:
            print("  " + f)
        return 1
    print(f"PASS: {len(results)} swatches" + ("" if signals else "; every pixel of the frame is on the palette"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
