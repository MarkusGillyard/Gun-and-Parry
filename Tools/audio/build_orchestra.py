#!/usr/bin/env python3
"""Packs the fetched recordings into SoundFonts that LMMS can play. Copyright 2026-2027 Cinqic.
All rights reserved.

    Tools/audio/get_orchestra.py                     (once: the recordings, about 2 GB)
    Tools/audio/numpy_python.sh Tools/audio/build_orchestra.py
        -> /media/cinqic/Cinqic Storage/GunParry/audio-libs/GunParry-{Strings,Brass,Percussion,Choir}.sf2

Every recording is measured first (its real pitch, where it starts, how loud it is), so tuning and
timing do not depend on file names: the chamber orchestra's names are an octave low. Notes are long
enough to need no loops. Then, per instrument:
  - soft and loud playing are separate recordings, chosen by velocity;
  - short notes alternate between takes as the velocity changes, so repeats never machine-gun;
  - a lone horn, trombone, trumpet, tuba or bass becomes a section: neighbouring notes shifted to
    pitch, slightly apart in time, tuning and place, which is how a section really differs.
Needs numpy (Blender's Python has it). PATCHES below is the list of programs the score uses.
"""
import json
import os
import re
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

LIBS = "/media/cinqic/Cinqic Storage/GunParry/audio-libs"
# One file per family (a SoundFont holds at most 65,535 settings): name -> its programs, up to and with.
FAMILIES = {"Strings": 13, "Brass": 23, "Percussion": 27, "Choir": 99}
RATE = 44100

VS = "vsco/Strings/"
VB = "vsco/Brass/"
# number: (name, kind, folder, options). layers: pattern in the file name -> lowest velocity.
PATCHES = {
    0: ("Violins", "sus", VS + "Violin Section/susVib", {}),
    1: ("Violins short", "short", VS + "Violin Section/Spic", {}),
    2: ("Violins tremolo", "sus", VS + "Violin Section/Trem", {}),
    3: ("Violas", "sus", VS + "Viola Section/susvib", {}),
    4: ("Violas short", "short", VS + "Viola Section/spic", {}),
    5: ("Violas tremolo", "sus", VS + "Viola Section/trem", {}),
    6: ("Cellos", "sus", VS + "Cello Section/susvib", {}),
    7: ("Cellos short", "short", VS + "Cello Section/spic", {}),
    8: ("Cellos tremolo", "sus", VS + "Cello Section/trem", {}),
    9: ("Basses", "sus", VS + "Solo Contrabass/SusVib", {"players": 3}),
    10: ("Basses short", "short", VS + "Solo Contrabass/Spic", {"players": 2}),
    12: ("Solo violin", "sus", VS + "Solo Violin/Arco Vib", {"width": 0.5}),
    13: ("Harp", "ring", VS + "Harp", {"release": 3.0}),
    14: ("Horns", "sus", VB + "F Horn/sus", {"players": 4}),
    15: ("Horns short", "short", VB + "F Horn/stac", {"players": 3}),
    16: ("Trombones", "sus", VB + "Tenor Trombone/sus", {"players": 3}),
    17: ("Trombones short", "short", VB + "Tenor Trombone/stac", {"players": 3}),
    18: ("Trumpets", "sus", VB + "Trumpet/sus", {"players": 3}),
    19: ("Trumpets short", "short", VB + "Trumpet/stac", {"players": 3}),
    20: ("Tuba", "sus", VB + "Tuba/sus", {}),
    21: ("Tuba short", "short", VB + "Tuba/stac", {}),
    22: ("Organ", "sus", "vsco/Keys/Organ/Loud", {"release": 0.6}),
    23: ("Organ soft", "sus", "vsco/Keys/Organ/Quiet", {"release": 0.6}),
    24: ("Timpani", "timpani", "vsco/Percussion/Timpani", {"release": 4.0}),
    25: ("Timpani roll", "timpani", "vsco/Percussion/Timpani/Rolls", {"release": 0.8}),
    26: ("Tubular bells", "ring", "vcsl/Idiophones/Struck Idiophones/Tubular Bells 1", {"release": 6.0}),
    27: ("War drums", "drums", "", {"release": 5.0}),
}
for _i, _part in enumerate("SATB"):
    for _j, _vowel in enumerate(("ah", "oo", "oh")):
        PATCHES[30 + 4 * _j + _i] = (f"Choir {_part} {_vowel}", "choir", f"choir/samples/{_part}", {"vowel": _vowel, "release": 1.0})

VSCO1 = "vsco/VSCO 1 Percussion/"
# The war drums' keys. Each: files from the loudest layer down, with the takes that share a layer.
KIT = {
    36: ("drums/bass", [["bdrum_fff_1", "bdrum_fff_2"], ["bdrum_f_1", "bdrum_f_2"], ["bdrum_mp_1", "bdrum_mp_2"]]),
    38: ("drums/bass", [["bdrum_muted_fff_1", "bdrum_muted_fff_2"], ["bdrum_muted_mf_1", "bdrum_muted_mp_1"]]),
    40: ("drums/bass", [["bdrum3_fff_1"], ["bdrum3_mp_1"], ["bdrum3_p_1"]]),
}


# ---- Reading and measuring ----

def read(path):
    data = open(path, "rb").read()
    at, fmt, body = 12, None, b""
    while at < len(data) - 8:
        kind, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[at + 8:at + 24])
        elif kind == b"data":
            body = data[at + 8:at + 8 + size]
            break
        at += 8 + size + (size & 1)
    channels, bits = fmt[1], fmt[5]
    if fmt[2] != RATE:
        raise SystemExit(f"{path}: {fmt[2]} Hz, not {RATE}")
    if bits == 24:
        raw = np.frombuffer(body[:len(body) // 3 * 3], np.uint8).reshape(-1, 3).astype(np.int32)
        x = raw[:, 0] | (raw[:, 1] << 8) | (raw[:, 2] << 16)
        x = np.where(x >= 1 << 23, x - (1 << 24), x) / float(1 << 23)
    else:
        x = np.frombuffer(body[:len(body) // 2 * 2], "<i2") / 32768.0
    x = x[:len(x) // channels * channels].reshape(-1, channels)
    return np.repeat(x, 2, 1) if channels == 1 else x[:, :2]


def envelope(mono, step=0.005):
    hop = int(RATE * step)
    n = len(mono) // hop
    return np.sqrt((mono[:n * hop].reshape(n, hop) ** 2).mean(1) + 1e-14)


def pitch_near(mono, expected, bell=False):
    """The pitch (as a MIDI number) close to the expected one. Measured in short frames and averaged,
    because vibrato swings a spectrum's peaks to its edges, not its middle."""
    f0 = 440.0 * 2 ** ((expected - 69) / 12)
    if bell:  # a tubular bell's note is heard an octave under its fourth partial
        n = min(len(mono), 3 * RATE)
        s = np.abs(np.fft.rfft(mono[:n] * np.hanning(n), 8 * RATE))
        lo, hi = int(2 * f0 * 0.966 * 8), int(2 * f0 * 1.035 * 8)
        return 69 + 12 * np.log2((lo + int(np.argmax(s[lo:hi]))) / 16 / 440.0)
    periods = 3  # compare the sound with itself three periods later: finer than one
    short, long = periods * RATE / f0 * 2 ** (-1.4 / 12), periods * RATE / f0 * 2 ** (1.4 / 12)
    lags = np.arange(int(short) - 1, int(long) + 2)
    size = int(max(0.05 * RATE, 2 * lags[-1]))
    found = []
    for at in range(0, min(len(mono), int(3.5 * RATE)) - size - lags[-1], int(0.04 * RATE)):
        a = mono[at:at + size]
        whole = mono[at:at + size + lags[-1]]
        cross = np.correlate(whole[lags[0]:], a, "valid")
        energy = np.cumsum(np.concatenate(([0.0], whole ** 2)))
        score = 2 * cross / (energy[size] + energy[lags + size] - energy[lags] + 1e-12)
        i = int(np.argmax(score[1:-1])) + 1
        if score[i] > 0.6 and score[i] >= score[i - 1] and score[i] >= score[i + 1]:
            p, q, r = score[i - 1], score[i], score[i + 1]
            lag = lags[i] + 0.5 * (p - r) / (p - 2 * q + r - 1e-12)
            found.append((69 + 12 * np.log2(periods * RATE / lag / 440.0), energy[size]))
    if len(found) < 3:
        # Too short or rough for that: the pitch whose overtones fit the spectrum best.
        part = mono[:int(0.3 * RATE)]
        s = np.abs(np.fft.rfft(part * np.hanning(len(part)), 8 * RATE))
        tries = np.arange(-1.5, 1.51, 0.05)
        at = [np.round(f0 * 2 ** (t / 12) * np.arange(2, 9) * 8).astype(int) for t in tries]
        return float(expected + tries[int(np.argmax([sum(s[i - 2:i + 3].max() for i in row) for row in at]))])
    notes, power = np.array(found).T
    order = np.argsort(notes)  # the median, each moment counting as much as it is loud
    share = np.cumsum(power[order])
    return float(notes[order][int(np.searchsorted(share, share[-1] / 2))])


def loudness(mono):
    """Rough loudness: the RMS after a gentle low cut and presence lift, like the ear at a distance."""
    n = len(mono)
    f = np.fft.rfftfreq(n, 1 / RATE)
    weight = (f / 90.0) ** 2 / (1 + (f / 90.0) ** 2) * (1 + 0.6 * (f / 2000.0) ** 2 / (1 + (f / 2000.0) ** 2))
    return float(np.sqrt(np.mean(np.fft.irfft(np.fft.rfft(mono) * weight, n) ** 2) + 1e-14))


NOTE = re.compile(r"(?:^|_)([A-G])([#s]?)(-?\d)(?=[_.])")


def named_note(name):
    m = NOTE.search(name)
    return None if not m else {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}[m[1]] + bool(m[2]) + 12 * (int(m[3]) + 1)


def prepare(job):
    """One recording: trimmed to its start, given its true pitch, faded at the end; as float32 stereo."""
    path, kind, expected, longest, bell = job
    x = read(path)
    mono = x.mean(1)
    env = envelope(mono)
    peak_at = int(np.argmax(env > env.max() * (0.05 if kind in ("sus", "choir") else 0.12)))
    start = max(0, int(peak_at * 0.005 * RATE) - int(0.012 * RATE if kind in ("sus", "choir") else 0.003 * RATE))
    lead = 0.0015
    if kind in ("sus", "choir"):
        # A slow bow or breath would drag behind the beat: come in no more than 0.1 s before it speaks.
        lead = 0.015
        first = env[int(start / (0.005 * RATE)):][:240]
        speaks = float(np.argmax(first > 0.5 * np.percentile(first, 95))) * 0.005
        if speaks > 0.1:
            start += int((speaks - 0.1) * RATE)
            lead = 0.05
    x = x[start:start + int(longest * RATE)].astype(np.float32)
    lead = min(len(x), int(lead * RATE))
    x[:lead] *= np.linspace(0, 1, lead, dtype=np.float32)[:, None]
    tail = min(len(x) // 2, int((1.2 if longest > 4 else 0.12) * RATE))
    x[-tail:] *= (np.cos(np.linspace(0, np.pi / 2, tail, dtype=np.float32)) ** 2)[:, None]
    mono = x.mean(1)
    body = mono[int(0.15 * RATE):] if kind in ("sus", "choir") else mono[int(0.02 * RATE):]
    # The choir is tuned already, and short frames mislead on so many voices at once: trust its names.
    known = expected is None or kind == "choir" or len(body) <= 4000
    pitch = expected if known else pitch_near(body[:int(0.4 * RATE)] if kind == "short" else body, expected, bell)
    env = envelope(mono)
    rise = float(np.argmax(env > 0.5 * np.percentile(env[:max(4, int(1.2 / 0.005))], 95)) * 0.005)
    window = mono[:int((1.5 if kind in ("sus", "choir") else 0.25) * RATE)]
    return x, pitch, loudness(window), rise, float(np.abs(x).max() + 1e-9)


# ---- Which recordings make up each program ----

def strike_pitch(path):
    """A timpani's note: the frequency f whose overtone pattern (f, 1.5 f, 2 f) fits just after the
    stroke. The loudest partial alone is often the 1.5, a fifth too high."""
    mono = read(path).mean(1)[int(0.06 * RATE):int(1.1 * RATE)]
    s = np.abs(np.fft.rfft(mono * np.hanning(len(mono)), 8 * RATE))
    smooth = np.maximum.reduce([np.roll(s, k) for k in range(-6, 7)]) / s.max()
    f = np.arange(80 * 8, 205 * 8)
    score = np.sqrt(smooth[f]) + 0.8 * np.sqrt(smooth[(f * 1.5).astype(int)]) + 0.6 * np.sqrt(smooth[2 * f]) - 0.7 * np.sqrt(smooth[(f / 1.5).astype(int)])
    near = f[int(np.argmax(score))]
    at = near - 40 + int(np.argmax(s[near - 40:near + 41]))
    return 69 + 12 * np.log2(at / 8 / 440.0)


def recordings(number):
    """[(path, expected note, layer rank from soft to loud, take)] for one program."""
    name, kind, folder, opts = PATCHES[number]
    root = os.path.join(LIBS, folder)
    out = []
    files = sorted(f for f in os.listdir(root) if f.lower().endswith(".wav")) if folder else []
    if kind == "choir":
        for f in files:
            _, vowel, dyn, _ = f[:-4].split("_")
            # The softest and loudest takes swing a semitone either way with vibrato, which blurs every
            # chord. The middle ones are steady; the player's velocity makes them softer or louder.
            if vowel == opts["vowel"] and dyn == "mf":
                out.append((os.path.join(root, f), named_note(f), 0, 0))
    elif number in (22, 23):
        # Numbered by pipe, a minor third apart. The loud pedal pipes carry the notes below the manual.
        for f in files:
            m = re.search(r"(Man3Open|Pedal|Man3Quiet)_(\d+)", f)
            if m and "PedalQuiet" not in f:
                note = int(m[2]) + {"Man3Open": 35, "Pedal": 23, "Man3Quiet": -86}[m[1]]
                if m[1] != "Pedal" or note < 36:
                    out.append((os.path.join(root, f), note, 0, 0))
    elif kind == "timpani":
        for f in files:
            m = re.match(r"Timpani(\d)_(?:Hit|Roll)_v(\d)_rr(\d)", f)
            if m and int(m[2]) > 1:
                out.append((os.path.join(root, f), ("drum", int(m[1])), int(m[2]), int(m[3])))
    elif number == 26:
        ranks = {"pp": 0, "p": 0, "f": 1, "ff": 1, "fff": 1}
        for f in files:
            out.append((os.path.join(root, f), named_note(f) + 12, ranks[f.split("_")[2]], 0))
    else:
        octave = 0 if number in (12, 13) else 12
        for f in files:
            note = named_note(f)
            if note is None:
                continue
            v = re.search(r"_v(\d)", f)
            take = re.search(r"_rr?(\d)|_v\d_(\d)", f)
            out.append((os.path.join(root, f), note + octave, int(v[1]) if v else 0, int(next((g for g in take.groups() if g), 1)) if take else 1))
    return out


LAYER_FROM = {1: [1], 2: [1, 78], 3: [1, 58, 98], 4: [1, 50, 80, 105]}


def zones_for(number, prepared):
    """[(key lo, key hi, vel lo, vel hi, sample, root, pan centre, width, delay s, cents)]"""
    name, kind, folder, opts = PATCHES[number]
    zones = []
    layers = sorted({r["layer"] for r in prepared})
    if len(layers) > 4:
        layers = layers[-4:]
    starts = LAYER_FROM[len(layers)]
    players = opts.get("players", 1)
    by_layer = {layer: {} for layer in layers}
    for r in prepared:
        if r["layer"] in by_layer:
            by_layer[r["layer"]].setdefault(int(round(r["pitch"])), []).append(r)
    lowest = min(min(notes) for notes in by_layer.values()) - 4
    highest = max(max(notes) for notes in by_layer.values()) + 4
    for index, layer in enumerate(layers):
        vel_lo = starts[index]
        vel_hi = starts[index + 1] - 1 if index + 1 < len(layers) else 127
        # Not every note was recorded at every loudness. A key takes the nearest note of this layer; if
        # that is more than a major third away, the nearest of any layer, so no key is ever silent.
        chosen = {}
        for key in range(lowest, highest + 1):
            own = min(by_layer[layer], key=lambda n: abs(n - key))
            if abs(own - key) <= 4:
                chosen[key] = (layer, own)
            else:
                chosen[key] = min(((other, n) for other in layers for n in by_layer[other]), key=lambda c: (abs(c[1] - key), abs(layers.index(c[0]) - index)))
        for source_layer, note in sorted(set(chosen.values())):
            notes = by_layer[source_layer]
            keys = sorted(notes)
            k = keys.index(note)
            mine = [key for key, c in chosen.items() if c == (source_layer, note)]
            lo, hi = min(mine), max(mine)
            takes = sorted(notes[note], key=lambda r: r["take"])
            for player in range(players):
                # Each further player borrows the recording of a neighbouring note.
                source = takes
                if player:
                    step = (1, -1, 2)[player - 1]
                    other = k + step if 0 <= k + step < len(keys) else k - step
                    if 0 <= other < len(keys) and abs(keys[other] - note) <= 7:
                        source = sorted(notes[keys[other]], key=lambda r: r["take"])
                place = (0.0, -0.55, 0.5, -0.2)[player] if players > 1 else 0.0
                width = 0.45 if players > 1 else opts.get("width", 1.0)
                delay = (0.0, 0.011, 0.018, 0.026)[player]
                cents = (0, 5, -6, 3)[player]
                if len(source) == 1:
                    runs = [(vel_lo, vel_hi, source[0])]
                else:
                    runs = [(v, min(v + 3, vel_hi), source[((v - vel_lo) // 4) % len(source)]) for v in range(vel_lo, vel_hi + 1, 4)]
                for a, b, r in runs:
                    zones.append((max(0, lo), min(127, hi), a, b, r["index"], r["pitch"], place, width, delay, cents))
    return zones


def build():
    jobs, owners = [], []
    drums = {}
    for number, (name, kind, folder, opts) in PATCHES.items():
        if kind == "drums":
            continue
        for path, expected, layer, take in recordings(number):
            if kind == "timpani":
                drums.setdefault(expected[1], []).append(path)
            longest = {"sus": 9.0, "choir": 7.2, "short": 1.3, "ring": 9.0, "timpani": 5.0}[kind]
            if number == 25:
                longest = 8.0
            jobs.append((path, kind, expected if not isinstance(expected, tuple) else None, longest, number == 26))
            owners.append((number, layer, take, expected))
    kit = []
    tenor = os.path.join(LIBS, VSCO1, "drums/tenor")
    for key, (folder, layers) in KIT.items():
        for rank, names in enumerate(reversed(layers)):
            for take, stem in enumerate(names):
                kit.append((key, rank, take, os.path.join(LIBS, VSCO1, folder, stem + ".wav"), 5.0))
    for key, sub in ((43, "tenor_lower"), (45, "tenor_higher")):
        files = sorted(f for f in os.listdir(os.path.join(tenor, sub)) if f.endswith(".wav"))
        ranked = sorted(files, key=lambda f: float(np.abs(read(os.path.join(tenor, sub, f))).max()))
        for rank, group in enumerate((ranked[len(ranked) // 3:2 * len(ranked) // 3], ranked[-max(3, len(ranked) // 4):])):
            for take, f in enumerate(group[-4:]):
                kit.append((key, rank, take, os.path.join(tenor, sub, f), 1.5))
    cymbals = os.path.join(LIBS, VSCO1, "varMetal/Cymbals")
    clash = sorted(os.listdir(os.path.join(cymbals, "clash")), key=lambda f: float(np.abs(read(os.path.join(cymbals, "clash", f))).max()))
    kit.append((49, 0, 0, os.path.join(cymbals, "clash", clash[-1]), 6.0))
    swells = []
    for d, _, names in os.walk(os.path.join(cymbals, "susp")):
        for f in names:
            if f.endswith(".wav"):
                env = envelope(read(os.path.join(d, f)).mean(1))
                swells.append((float(np.argmax(env)) * 0.005, float(env.max()), os.path.join(d, f)))
    strikes = sorted((s for s in swells if s[0] < 0.3), key=lambda s: s[1])
    rolls = sorted((s for s in swells if s[0] > 1.0), key=lambda s: s[1])
    kit.append((51, 0, 0, strikes[-1][2], 7.0))
    if rolls:
        kit.append((53, 0, 0, rolls[-1][2], 9.0))
        print(f"cymbal swell: {os.path.basename(rolls[-1][2])}, loudest after {rolls[-1][0]:.2f} s")
    kit.append((52, 0, 0, os.path.join(LIBS, "vcsl/Idiophones/Struck Idiophones/Gong 1/gong_f.wav"), 12.0))
    for key, rank, take, path, longest in kit:
        jobs.append((path, "swell" if key == 53 else "timpani", None, longest, False))
        owners.append((27, rank, take, key))
    # A drum's note comes from its clearest strokes, not one take.
    drum_note = {n: float(np.median([strike_pitch(p) for p in paths])) for n, paths in drums.items()}
    print("timpani notes:", {n: round(v, 2) for n, v in sorted(drum_note.items())})

    with ProcessPoolExecutor(10) as pool:
        done = list(pool.map(prepare, jobs, chunksize=4))

    entries = []
    for index, ((number, layer, take, expected), (x, pitch, loud, rise, peak)) in enumerate(zip(owners, done)):
        if isinstance(expected, tuple):
            pitch = drum_note[expected[1]]
        entries.append({"index": index, "number": number, "layer": layer, "take": take, "pitch": pitch if number != 27 else float(expected),
                        "loud": loud, "rise": rise, "peak": peak, "key": expected, "x": x})
    report = {}
    gains = [1.0] * len(entries)
    for number, (name, kind, folder, opts) in PATCHES.items():
        mine = [e for e in entries if e["number"] == number]
        # Even out the loudness from note to note and layer to layer; velocity then shapes the dynamics.
        for e in mine:
            gains[e["index"]] = (1.0 / e["loud"]) ** (1.0 if number != 27 else 0.0)
        if not mine:
            raise SystemExit(f"no recordings found for program {number}, {name}")
        top = max(e["peak"] * gains[e["index"]] for e in mine)
        for e in mine:
            gains[e["index"]] *= 0.89 / top if number != 27 else 0.89 / e["peak"]
        level = np.median([e["loud"] * gains[e["index"]] for e in mine])
        off = [100 * (e["pitch"] - round(e["pitch"])) for e in mine]
        report[number] = {"name": name, "rise": round(float(np.median([e["rise"] for e in mine])), 3), "level_db": round(20 * float(np.log10(level)), 1),
                          "low": int(round(min(e["pitch"] for e in mine))), "high": int(round(max(e["pitch"] for e in mine))),
                          "recordings": len(mine), "worst_cents": round(float(max(abs(o) for o in off)), 0)}
        for e in mine:
            e["pitch_true"] = e["pitch"]
    first = 0
    for family, last in FAMILIES.items():
        write_sf2(family, [e for e in entries if first <= e["number"] <= last], gains)
        first = last + 1
    with open(os.path.join(LIBS, "GunParry-orchestra.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    for number, r in sorted(report.items()):
        print(f"{number:3d} {r['name']:18s} {r['recordings']:4d} recordings  notes {r['low']}-{r['high']}  rise {r['rise']:.3f} s  level {r['level_db']:.1f} dB  furthest from pitch {r['worst_cents']:.0f} cents (corrected)")


# ---- SoundFont 2.01 ----

GEN = {"filter": 8, "pan": 17, "delay": 33, "attack": 34, "release": 38, "keys": 43, "vels": 44, "coarse": 51, "fine": 52, "sample": 53, "modes": 54, "root": 58}


def timecents(seconds):
    return int(round(1200 * np.log2(max(0.001, seconds))))


def write_sf2(family, entries, gains):
    place_in_file = {e["index"]: i for i, e in enumerate(entries)}
    out = os.path.join(LIBS, f"GunParry-{family}.sf2")

    def chunk(kind, body):
        return kind + struct.pack("<I", len(body)) + body + (b"\0" if len(body) & 1 else b"")

    def text(value):
        raw = value.encode()[:19]
        return raw + b"\0" * (20 - len(raw))

    pcm, headers, at = [], [], 0
    for e in entries:
        x = np.clip(e["x"] * gains[e["index"]], -1, 1)
        root = int(round(e["pitch"]))
        for side in (0, 1):
            data = np.round(x[:, side] * 32767).astype("<i2")
            pcm.append(data.tobytes() + b"\0\0" * 46)
            link = 2 * place_in_file[e["index"]] + 1 - side
            headers.append(text(f"{e['number']:02d} {e['index']} {'LR'[side]}") + struct.pack("<IIIIIBbHH", at, at + len(data), at, at + len(data), RATE, min(127, root), 0, link, 4 if side == 0 else 2))
            at += len(data) + 46
        e["x"] = None
    phdr, pbag, pgen, inst, ibag, igen = b"", b"", b"", b"", b"", b""
    n_pbag = n_pgen = n_ibag = n_igen = 0

    def signed(gen, value):
        return struct.pack("<Hh", GEN[gen], max(-32768, min(32767, int(value))))

    def span(gen, lo, hi):
        return struct.pack("<HBB", GEN[gen], lo, hi)

    for order, number in enumerate(sorted({e["number"] for e in entries})):
        name, kind, folder, opts = PATCHES[number]
        mine = [e for e in entries if e["number"] == number]
        phdr += text(name) + struct.pack("<HHHIII", number, 0, n_pbag, 0, 0, 0)
        pbag += struct.pack("<HH", n_pgen, 0)
        pgen += struct.pack("<HH", 41, order)
        n_pbag += 1
        n_pgen += 1
        inst += text(name) + struct.pack("<H", n_ibag)
        # The global zone: the envelope every note shares.
        release = opts.get("release", 0.9 if kind == "sus" else 0.5)
        attack = {"sus": 0.03, "choir": 0.05}.get(kind, 0.001)
        common = [signed("attack", timecents(attack)), signed("release", timecents(release)), signed("filter", 13500)]
        ibag += struct.pack("<HH", n_igen, 0)
        igen += b"".join(common)
        n_ibag += 1
        n_igen += len(common)
        if kind == "drums":
            zones = []
            for key in sorted({e["key"] for e in mine}):
                of_key = [e for e in mine if e["key"] == key]
                ranks = sorted({e["layer"] for e in of_key})
                starts = LAYER_FROM[len(ranks)]
                for i, rank in enumerate(ranks):
                    takes = [e for e in of_key if e["layer"] == rank]
                    lo, hi = starts[i], starts[i + 1] - 1 if i + 1 < len(ranks) else 127
                    for v in range(lo, hi + 1, 4):
                        zones.append((key, key, v, min(v + 3, hi), takes[((v - lo) // 4) % len(takes)]["index"], float(key), 0.0, 1.0, 0.0, 0))
        elif kind == "timpani":
            # Each key takes the drum nearest to it.
            zones = []
            tuned = sorted({e["pitch"] for e in mine})
            for key in range(int(min(tuned)) - 4, int(max(tuned)) + 6):
                near = min(tuned, key=lambda p: abs(p - key))
                of_key = [e for e in mine if e["pitch"] == near]
                ranks = sorted({e["layer"] for e in of_key})
                starts = LAYER_FROM[len(ranks)]
                for i, rank in enumerate(ranks):
                    takes = [e for e in of_key if e["layer"] == rank]
                    lo, hi = starts[i], starts[i + 1] - 1 if i + 1 < len(ranks) else 127
                    runs = [(lo, hi, takes[0])] if len(takes) == 1 else [(v, min(v + 3, hi), takes[((v - lo) // 4) % len(takes)]) for v in range(lo, hi + 1, 4)]
                    zones += [(key, key, a, b, e["index"], e["pitch"], 0.0, 1.0, 0.0, 0) for a, b, e in runs]
        else:
            zones = zones_for(number, mine)
        for klo, khi, vlo, vhi, sample, pitch, place, width, delay, cents in zones:
            root = int(round(pitch))
            fine = int(round(100 * (root - pitch))) + cents
            for side in (0, 1):
                pan = max(-500, min(500, 500 * (place + width * (-1 if side == 0 else 1))))
                gens = [span("keys", klo, khi), span("vels", vlo, vhi), signed("pan", pan)]
                if delay:
                    gens.append(signed("delay", timecents(delay)))
                if fine:
                    gens.append(signed("fine", fine))
                gens.append(struct.pack("<HH", GEN["sample"], 2 * place_in_file[sample] + side))
                ibag += struct.pack("<HH", n_igen, 0)
                igen += b"".join(gens)
                n_ibag += 1
                n_igen += len(gens)
    if n_igen > 65535 or n_ibag > 65535:
        raise SystemExit(f"too many zones for one SoundFont: {n_ibag} zones, {n_igen} settings")
    phdr += text("EOP") + struct.pack("<HHHIII", 0, 0, n_pbag, 0, 0, 0)
    pbag += struct.pack("<HH", n_pgen, 0)
    pgen += struct.pack("<HH", 0, 0)
    inst += text("EOI") + struct.pack("<H", n_ibag)
    ibag += struct.pack("<HH", n_igen, 0)
    igen += struct.pack("<HH", 0, 0)
    headers.append(text("EOS") + struct.pack("<IIIIIBbHH", 0, 0, 0, 0, 0, 0, 0, 0, 0))
    info = b"INFO" + chunk(b"ifil", struct.pack("<HH", 2, 1)) + chunk(b"isng", b"EMU8000\0") + chunk(b"INAM", f"Gun & Parry {family}\0".encode().ljust(2 * ((len(family) + 14) // 2), b"\0")) + chunk(
        b"ICMT", b"VSCO 2 CE and VCSL by Versilian Studios (CC0). Choir: epic-choir by thepok, derived from VocalSet (CC BY 4.0).\0\0")
    sound = b"".join(pcm)
    sdta = b"sdta" + b"smpl" + struct.pack("<I", len(sound)) + sound
    pdta = b"pdta" + chunk(b"phdr", phdr) + chunk(b"pbag", pbag) + chunk(b"pmod", b"\0" * 10) + chunk(b"pgen", pgen) + chunk(b"inst", inst) + chunk(
        b"ibag", ibag) + chunk(b"imod", b"\0" * 10) + chunk(b"igen", igen) + chunk(b"shdr", b"".join(headers))
    body = b"sfbk" + chunk(b"LIST", info) + chunk(b"LIST", sdta) + chunk(b"LIST", pdta)
    with open(out + ".part", "wb") as handle:
        handle.write(b"RIFF" + struct.pack("<I", len(body)) + body)
    os.replace(out + ".part", out)
    print(f"{out}: {os.path.getsize(out) / 1e6:.0f} MB, {len(entries)} recordings, {n_ibag} zones, {n_igen} settings")


if __name__ == "__main__":
    build()
