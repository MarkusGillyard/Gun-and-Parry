#!/usr/bin/env python3
"""Measures the finished music, since a script cannot listen. Copyright 2026-2027 Cinqic. All rights reserved.

    Tools/audio/numpy_python.sh Tools/audio/check_music.py [picture folder]

For each loop in SourceArt/Audio/Game: does it land on the beat, is it in tune, do the chords that sound
match the score, is there a click or a jump in level where it repeats, are the three fight layers equally
long. With a folder it also draws each loop as a picture: time across, pitch up, one stripe per second.
Exits 1 if anything is out of bounds.
"""
import json
import os
import struct
import sys
import wave
import zlib

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lmms_song  # noqa: E402
import make_music as mm  # noqa: E402
import score  # noqa: E402

RATE = mm.RATE


def read(path):
    with wave.open(path) as handle:
        if (handle.getnchannels(), handle.getsampwidth(), handle.getframerate()) != (2, 2, RATE):
            raise SystemExit(f"{path}: unexpected format")
        return np.frombuffer(handle.readframes(handle.getnframes()), "<i2").reshape(-1, 2) / 32768.0


def frames(mono, size, hop):
    ring = np.concatenate((mono[-size // 2:], mono, mono[:size]))
    return np.lib.stride_tricks.sliding_window_view(ring, size)[:len(mono):hop]


def beat_lag(mono, beat):
    """How late the attacks are, in ms: where a comb of beats fits the rises in the sound best."""
    size, hop = 1024, 88  # 2 ms
    window = np.hanning(size)
    last, flux = None, []
    all_frames = frames(mono, size, hop)
    for at in range(0, len(all_frames), 4000):
        s = np.log1p(200 * np.abs(np.fft.rfft(all_frames[at:at + 4000] * window)))
        whole = s if last is None else np.concatenate((last, s))
        flux.append(np.maximum(0, np.diff(whole, axis=0)).sum(1))
        last = s[-1:]
    flux = np.concatenate(flux)
    step = beat * RATE / hop
    beats = np.arange(0, len(flux) - step, step)
    lags = np.arange(-60, 61)
    fit = [flux[np.round(beats + lag).astype(int) % len(flux)].mean() for lag in lags]
    return float(lags[int(np.argmax(fit))] * hop / RATE * 1000), float(max(fit) / np.mean(fit))


def spectrum_of(x):
    n = mm.quick_length(max(len(x), RATE * 2))
    s = np.abs(np.fft.rfft(x.mean(1) * np.hanning(len(x)), n))
    return s, RATE / n


def tuning(x):
    """Cents away from concert pitch: the mean of the strongest partials between A2 and A5."""
    offsets, weights = [], []
    for at in range(0, len(x) - RATE * 2, RATE * 2):
        s, width = spectrum_of(x[at:at + RATE * 2])
        lo, hi = int(110 / width), int(880 / width)
        part = s[lo:hi]
        peaks = np.where((part[1:-1] > part[:-2]) & (part[1:-1] >= part[2:]))[0] + 1
        for i in sorted(peaks, key=lambda i: -part[i])[:8]:
            a, b, c = np.log(part[i - 1:i + 2] + 1e-12)
            hz = (lo + i + 0.5 * (a - c) / (a - 2 * b + c - 1e-12)) * width
            cents = 1200 * np.log2(hz / 440)
            offsets.append(cents - 100 * round(cents / 100))
            weights.append(part[i])
    angle = np.angle(np.average(np.exp(2j * np.pi * np.array(offsets) / 100), weights=weights))
    return float(angle / (2 * np.pi) * 100)


def chord_offset(x, chord):
    """Which transposition of the written chord fits what sounds best, 0 being the chord itself. Compared
    with overtones included: a low D also sounds A and F sharp, so single notes cannot be judged."""
    s, width = spectrum_of(x)
    f = np.arange(int(70 / width), int(1500 / width))
    semis = np.round(69 + 12 * np.log2(f * width / 440)).astype(int) % 12
    heard = np.bincount(semis, s[f] ** 2 / (f * width), 12) ** 0.5
    want = np.zeros(12)
    for tone, share in [(t, 1.0) for t in chord.tones] + [(chord.bass, 1.0)]:
        for harmonic, strength in ((1, 1.0), (3, 0.5), (5, 0.3), (7, 0.15)):
            want[(tone + round(12 * np.log2(harmonic))) % 12] += share * strength
    fits = [np.corrcoef(heard, np.roll(want, k))[0, 1] for k in range(12)]
    return int(np.argmax(fits)), float(fits[0])


def seam(x):
    """The step from the last sample to the first against the steps around it, and the level across it."""
    ring = np.concatenate((x[-RATE:], x[:RATE])).mean(1)
    steps = np.abs(np.diff(ring))
    jump = steps[RATE - 1] / np.percentile(steps[RATE - 2000:RATE + 2000], 99)
    level = lambda part: 10 * np.log10((part ** 2).mean() + 1e-12)
    return float(jump), float(level(ring[RATE - 2205:RATE]) - level(ring[RATE - 4410:RATE - 2205]))


def picture(path, x):
    """A small PNG: a constant-pitch spectrogram, 28 to 100 in MIDI numbers, 8 pixels to a second."""
    mono, hop, size = x.mean(1), RATE // 8, 8192
    s = np.abs(np.fft.rfft(frames(mono, size, hop) * np.hanning(size)))
    midi = np.arange(28, 101, 0.25)
    bins = 440 * 2 ** ((midi - 69) / 12) * size / RATE
    rows = np.array([np.interp(bins, np.arange(s.shape[1]), row) for row in s]).T[::-1]
    db = 20 * np.log10(rows + 1e-6)
    grey = np.clip((db - db.max() + 60) / 60 * 255, 0, 255).astype(np.uint8)
    grey[:, ::8 * 10] = np.maximum(grey[:, ::8 * 10], 90)
    raw = b"".join(b"\0" + row.tobytes() for row in grey)
    chunk = lambda kind, body: struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", grey.shape[1], grey.shape[0], 8, 0, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main():
    with open(os.path.join(lmms_song.LIBS, "GunParry-orchestra.json"), encoding="utf-8") as handle:
        score.LEVELS.update({int(k): v["level_db"] for k, v in json.load(handle).items()})
    fight, menu = score.fight(), score.menu()
    bad, lengths = [], set()
    for layer, piece in (("Base", fight), ("Boss", fight), ("Rage", fight), ("Menu", menu)):
        x = read(os.path.join(mm.OUT, f"S_Music_{layer}.wav"))
        beat = 60 / piece.song.bpm
        if piece is fight:
            lengths.add(len(x))
        lag, clear = beat_lag(x.mean(1), beat)
        cents = tuning(x)
        jump, step = seam(x)
        fits, wrong_chords = [], []
        for bar, start, length, chord in piece.harmony.spans:
            if length < score.BAR - 2:
                continue  # a turn on the last beat still has the echo of the chord before it
            offset, fit = chord_offset(x[int((start / 2 * beat + 0.12) * RATE):int((start + length) / 2 * beat * RATE)], chord)
            fits.append(fit)
            if offset:
                wrong_chords.append(f"bar {bar + 1} {chord.text}")
        print(f"{layer}: attacks {lag:+.0f} ms from the beat (beats stand out {clear:.1f} times), {cents:+.1f} cents from concert pitch, "
              f"the written chord fits best in {len(fits) - len(wrong_chords)} of {len(fits)} bars (typical fit {np.median(fits):.2f}{'; not in ' + ', '.join(wrong_chords[:6]) if wrong_chords else ''}), "
              f"seam: step {jump:.2f} of its neighbours, level {step:+.1f} dB")
        for wrong, text in ((abs(lag) > 25, "off the beat"), (abs(cents) > 8, "out of tune"), (len(wrong_chords) > 0.1 * len(fits), "chords do not match the score"),
                            (jump > 1.5, "a click at the seam")):
            if wrong:
                bad.append(f"{layer}: {text}")
        if len(sys.argv) > 1:
            picture(os.path.join(sys.argv[1], f"music_{layer}.png"), x)
    if len(lengths) != 1:
        bad.append(f"the fight's layers differ in length: {sorted(lengths)}")
    print("OK" if not bad else "PROBLEMS: " + "; ".join(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
