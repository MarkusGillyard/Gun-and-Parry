#!/usr/bin/env python3
"""Renders the score through LMMS into the game's music. Copyright 2026-2027 Cinqic. All rights reserved.

    python3 -I Tools/audio/get_orchestra.py                                once: the recordings
    Tools/audio/numpy_python.sh Tools/audio/build_orchestra.py             once: the instruments
    Tools/audio/numpy_python.sh Tools/audio/make_music.py [--check]        about a minute
    Tools/ue.sh editor_py Tools/editor/import_audio.py S_Music_Base S_Music_Boss S_Music_Rage S_Music_Menu

score.py holds the music. This checks it (ranges, wrong notes, clashes between held notes; --check stops
there), writes the two LMMS projects in SourceArt/Audio/Music, plays each layer through LMMS, folds the
ringing after the last bar back onto the first so the loop has no seam, and evens out the level.
The three layers of the fight have exactly the same length and start; the game fades them in and out.
"""
import functools
import json
import os
import struct
import sys
import tempfile
import threading
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import lmms_song  # noqa: E402
import score  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "SourceArt", "Audio", "Game")
PROJECTS = os.path.join(REPO, "SourceArt", "Audio", "Music")
WORK = "/media/cinqic/Cinqic Storage/GunParry/audio-work"
RATE = 44100
# Layer: how loud it is (LUFS) and its highest peak (dB). The game's mix is set around these.
MASTER = {"Base": -14.0, "Boss": -14.0, "Rage": -14.0, "Menu": -14.5}
CEILING = -1.0
NAMES = "C C# D Eb E F F# G Ab A Bb B".split()


def name(n):
    return NAMES[n % 12] + str(n // 12 - 1)


# ---- Proofreading ----

def proofread(piece, ranges):
    """Problems a listener would hear: notes no player has, notes foreign to their chord, clashes."""
    found = []
    held = []
    for part in piece.parts:
        t = part["track"]
        if t.program == score.DRUMS:
            continue
        low, high = ranges[t.program]
        for start, length, midi, _ in part["notes"]:
            if not low - 4 <= midi <= high + 4:
                found.append(f"{t.name}, bar {int(start // 6) + 1}: {name(midi)} is outside {name(low)}-{name(high)}")
            if length > 1.5:
                held.append((start, start + min(length, 6 - start % 6), midi, f"{t.layer} {t.name}"))
    foreign = {}
    for start, end, midi, who in held:
        chord = piece.harmony.at(start)
        if midi % 12 not in chord.tones and midi % 12 != chord.bass and end - start >= 2 and "Timpani" not in who and "bells" not in who:
            foreign.setdefault((int(start // 6) + 1, chord.text), set()).add(f"{who} {name(midi)}")
    for (bar, chord), who in sorted(foreign.items()):
        found.append(f"bar {bar} ({chord}): held notes outside the chord: {', '.join(sorted(who))}")
    clashes = {}
    held.sort()
    for i, (s1, e1, m1, w1) in enumerate(held):
        for s2, e2, m2, w2 in held[i + 1:]:
            if s2 >= e1:
                break
            both = min(e1, e2) - max(s1, s2)
            if both >= 2 and abs(m1 - m2) in (1, 11, 13) and w1 != w2:
                chord = piece.harmony.at(max(s1, s2))
                clashes.setdefault((int(max(s1, s2) // 6) + 1, chord.text), set()).add(f"{w1} {name(m1)} / {w2} {name(m2)}")
    for (bar, chord), pairs in sorted(clashes.items()):
        found.append(f"bar {bar} ({chord}): semitone clash: {'; '.join(sorted(pairs)[:4])}{' and more' if len(pairs) > 4 else ''}")
    return found


# ---- Sound ----

def read_float(path):
    data = open(path, "rb").read()
    at, fmt = 12, None
    while at < len(data) - 8:
        kind, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[at + 8:at + 24])
        elif kind == b"data":
            if fmt[1] != 2 or fmt[2] != RATE or fmt[5] != 32:
                raise SystemExit(f"{path}: unexpected format {fmt}")
            body = data[at + 8:at + 8 + size]
            return np.frombuffer(body[:len(body) // 8 * 8], "<f4").reshape(-1, 2).astype(np.float64)
        at += 8 + size + (size & 1)
    raise SystemExit(f"{path}: no sound in it")


def biquad_response(b, a, f):
    z = np.exp(-2j * np.pi * f / RATE)
    return (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)


def quick_length(n):
    """The next length made of twos, threes and fives: a Fourier transform is many times faster there."""
    best, fives = 1 << n.bit_length(), 1
    while fives < best:
        threes = fives
        while threes < best:
            q = threes
            while q < n:
                q *= 2
            best = min(best, q)
            threes *= 3
        fives *= 5
    return best


@functools.lru_cache(maxsize=4)
def k_response(n):
    """ITU-R BS.1770 weighting, as heard by a transform of n samples."""
    f = np.fft.rfftfreq(n, 1 / RATE)
    g, q, fc = 10 ** (3.999843853973347 / 20), 0.7071752369554196, 1681.974450955533
    k = np.tan(np.pi * fc / RATE)
    vb = g ** 0.4996667741545416
    shelf = biquad_response(((g + vb * k / q + k * k), 2 * (k * k - g), (g - vb * k / q + k * k)), (1 + k / q + k * k, 2 * (k * k - 1), 1 - k / q + k * k), f)
    q, fc = 0.5003270373238773, 38.13547087602444
    k = np.tan(np.pi * fc / RATE)
    cut = biquad_response((1, -2, 1), (1 + k / q + k * k, 2 * (k * k - 1), 1 - k / q + k * k), f)
    return (shelf * cut)[:, None]


def k_weighted(x):
    n = quick_length(len(x) + RATE)
    return np.fft.irfft(np.fft.rfft(x, n, axis=0) * k_response(n), n, axis=0)[:len(x)]


def loudness(x):
    """Integrated loudness in LUFS with both gates."""
    y = k_weighted(x)
    block, hop = int(0.4 * RATE), int(0.1 * RATE)
    total = np.concatenate(([0.0], np.cumsum((y ** 2).sum(1))))
    starts = np.arange(0, max(1, len(y) - block), hop)
    power = (total[np.minimum(starts + block, len(y))] - total[starts]) / block
    level = -0.691 + 10 * np.log10(power + 1e-12)
    kept = power[level > -70]
    gate = -0.691 + 10 * np.log10(kept.mean()) - 10
    return float(-0.691 + 10 * np.log10(power[(level > -70) & (level > gate)].mean()))


def loudness_by_section(x, sections):
    y = (k_weighted(x) ** 2).sum(1)
    size = len(y) // sections
    return [float(-0.691 + 10 * np.log10(y[i * size:(i + 1) * size].mean() + 1e-12)) for i in range(sections)]


def limit(x, ceiling_db):
    """A look-ahead limiter that runs round the loop: only the tallest peaks are turned down, smoothly."""
    ceiling = 10 ** (ceiling_db / 20)
    step = 32
    pad = (-len(x)) % step
    peaks = np.abs(np.concatenate((x, np.zeros((pad, 2))))).max(1).reshape(-1, step).max(1)
    need = np.minimum(1.0, ceiling / np.maximum(peaks, 1e-9))
    ahead, release = int(0.004 * RATE / step), 0.12 * RATE / step
    low = np.minimum.reduce([np.roll(need, k) for k in range(-ahead, ahead + 1)])
    db = -20 * np.log10(low)
    held = np.concatenate((db, db))  # twice round, so the start knows the end
    fall = np.exp(-1 / release)
    level = 0.0
    for i, value in enumerate(held):
        level = max(value, level * fall)
        held[i] = level
    db = held[len(db):]
    kernel = np.hanning(2 * ahead + 3)[1:-1]
    kernel /= kernel.sum()
    ring = np.concatenate((db[-len(kernel):], db, db[:len(kernel)]))
    smooth = np.convolve(ring, kernel, "same")[len(kernel):-len(kernel)]
    centres = (np.arange(len(smooth)) + 0.5) * step
    gain = 10 ** (-np.interp(np.arange(len(x)), centres, smooth) / 20)
    y = x * gain[:, None]
    return np.clip(y, -ceiling, ceiling), float(smooth.max()), float((smooth > 1).mean())


def loop(x, song):
    """The loop out of a render that has one empty bar in front and the last echo behind."""
    bar = RATE * 60 * song.beats / song.bpm
    first, length = int(round(bar)), int(round(bar * song.bars))
    y = np.zeros((length, 2))
    body = x[first:first + length]
    y[:len(body)] += body
    y[length - first:] += x[:first]  # what sounded before the first beat belongs to the loop's end
    tail = x[first + length:first + 2 * length]
    y[:len(tail)] += tail
    return y, float(20 * np.log10(np.abs(x[-2000:]).max() + 1e-12))


def write_wav(path, x):
    rng = np.random.default_rng(1)
    dither = (rng.random(x.shape) - rng.random(x.shape)) / 32768
    data = np.clip(np.round((x + dither) * 32767), -32768, 32767).astype("<i2")
    with wave.open(path + ".part", "wb") as handle:
        handle.setnchannels(2)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes(data.tobytes())
    os.replace(path + ".part", path)


def main():
    with open(os.path.join(lmms_song.LIBS, "GunParry-orchestra.json"), encoding="utf-8") as handle:
        report = {int(k): v for k, v in json.load(handle).items()}
    score.LEVELS.update({k: v["level_db"] for k, v in report.items()})
    ranges = {k: (v["low"], v["high"]) for k, v in report.items()}
    pieces = {"Fight": score.fight(), "Menu": score.menu()}
    for title, piece in pieces.items():
        notes = sum(len(part["notes"]) for part in piece.parts)
        print(f"{title}: {len(piece.parts)} parts, {notes} notes, {piece.song.bars * piece.song.beats * 60 / piece.song.bpm:.2f} s")
        for problem in proofread(piece, ranges):
            print("  " + problem)
    if "--check" in sys.argv:
        return
    os.makedirs(PROJECTS, exist_ok=True)
    os.makedirs(WORK, exist_ok=True)
    run = lmms_song.unpack(WORK)
    layers, table = {}, {}
    with tempfile.TemporaryDirectory(prefix="gunparry-music-") as temp:
        jobs = []
        for title, piece in pieces.items():
            song = piece.finish()
            song.save(os.path.join(PROJECTS, f"GunParry-{title}.mmp"))
            jobs += [(piece, track, os.path.join(temp, f"{title}{number}")) for number, track in enumerate(song.tracks)]

        def play(job):
            """One part alone. The mix is a plain sum (no compressor), so the parts add up to the whole."""
            number, (piece, track, path) = job
            piece.song.save(path + ".mmp", track)
            lmms_song.render(run, path + ".mmp", path + ".wav", WORK, number)
            with heavy:  # reading and measuring takes most memory: two at a time
                y, left = loop(read_float(path + ".wav"), piece.song)
                levels = loudness_by_section(y, len(piece.sections))
            os.remove(path + ".wav")
            with adding:  # added up at once: fifty-odd parts would not fit in memory together
                if track.layer in layers:
                    layers[track.layer][0] += y
                    layers[track.layer][1] = max(left, layers[track.layer][1])
                else:
                    layers[track.layer] = [y, left]
                table.setdefault(track.layer, {})[track.name] = levels
        adding, heavy = threading.Lock(), threading.Semaphore(2)
        with ThreadPoolExecutor(6) as pool:
            list(pool.map(play, enumerate(jobs)))
    for layer, (x, left) in layers.items():
        before = loudness(x)
        gain = MASTER[layer] - before
        for _ in range(3):  # limiting takes a little loudness away: put it back
            y, most, share = limit(x * 10 ** (gain / 20), CEILING)
            gain += MASTER[layer] - loudness(y)
        write_wav(os.path.join(OUT, f"S_Music_{layer}.wav"), y)
        print(f"S_Music_{layer}: {len(y) / RATE:.3f} s, {before:.1f} LUFS from LMMS, now {loudness(y):.1f}, peak {20 * np.log10(np.abs(y).max()):.1f} dB, "
              f"limiter at most {most:.1f} dB and over 1 dB {100 * share:.1f}% of the time, echo left at the very end {left:.0f} dB")
        whole = loudness_by_section(x, len(next(iter(table[layer].values()))))
        print(f"  {'level in LUFS, by section':34s}" + "".join(f"{v:7.1f}" for v in whole))
        for name_, levels in table[layer].items():
            print(f"  {name_:34s}" + "".join(f"{v - w:7.1f}" if v > -60 else "      ." for v, w in zip(levels, whole)))


if __name__ == "__main__":
    main()
