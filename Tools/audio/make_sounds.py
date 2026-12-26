#!/usr/bin/env python3
"""Synthesizes every sound effect in Gun & Parry (First Direction section 15) as 16-bit
mono WAV files. Copyright 2026-2027 Cinqic. All rights reserved.

    python3 -I Tools/audio/make_sounds.py [out dir]   (default SourceArt/Audio/Game)
    Tools/ue.sh editor_py Tools/editor/import_audio.py

Everything is made here from oscillators and seeded noise, so it is our own work: no third-party
license, the same files every run. Standard library only. Replaces the M1 placeholders: same asset
names, plus the reward chime, warnings, the Boss's knock and the "Pew pew" set.

The music is composed and rendered by make_music.py.
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 44100
TAU = 2 * math.pi
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "SourceArt", "Audio", "Game")


# ---- Writing ----

# Loudness by role (RMS dBFS): the wind-ups and the parry speak loudest, the bounce stays gentle
# for its 500th time (section 15's mixing order). Peaks above -1 dBFS are softly limited.
LOUDNESS = {
    "S_WindUpRed": -12, "S_WindUpGreen": -13, "S_WindUpBoss": -12, "S_KnockBoss": -13, "S_LungeBoss": -12, "S_HeldBoss": -14, "S_SweepBoss": -12, "S_GuardBoss": -14, "S_Guarded": -16,
    "S_ParryRing": -13, "S_Cannon": -12, "S_FingerShot": -15, "S_PewShot": -15, "S_PewCannon": -13,
    "S_Block": -16, "S_InkBurst": -16, "S_Reward": -19, "S_Bounce": -19, "S_Hurt": -15,
    "S_Reload": -21, "S_DryFire": -22, "S_RageOn": -12, "S_RageOff": -16, "S_EnemyShot": -17,
    "S_LowAmmo": -18, "S_LowHealth": -16, "S_RageReady": -16,
    "S_Hit": -16, "S_Kill": -14, "S_Step": -27, "S_Land": -20,
    "S_MenuMove": -34, "S_MenuConfirm": -24, "S_MenuBack": -29, "S_WaveBell": -25,
}
CEILING = 10 ** (-1 / 20)


def write(name, samples, peak_db=-1.0):
    if name in LOUDNESS:
        rms = math.sqrt(sum(s * s for s in samples) / len(samples)) or 1e-9
        scale = 10 ** (LOUDNESS[name] / 20) / rms
        # A one-shot ends at silence: a 10 ms fade so a cut tail never clicks.
        f = n(0.01)
        total = len(samples)
        samples = [s * scale * (min(1.0, (total - 1 - i) / f)) for i, s in enumerate(samples)]
        samples = [CEILING * math.tanh(s / CEILING) for s in samples]
        scale = 1.0
    else:
        peak = max(1e-9, max(abs(s) for s in samples))
        scale = 10 ** (peak_db / 20) / peak
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".wav")
    data = bytearray()
    for s in samples:
        data += struct.pack("<h", int(max(-1.0, min(1.0, s * scale)) * 32767))
    with wave.open(path, "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes(bytes(data))
    print(f"{os.path.relpath(path)}: {len(samples) / RATE:.2f} s")


# ---- Building blocks ----

def n(seconds):
    return int(seconds * RATE)


def silence(seconds):
    return [0.0] * n(seconds)


def noise(rng, count):
    return [rng.uniform(-1.0, 1.0) for _ in range(count)]


def biquad(samples, kind, freq, q=0.707, freq_end=None):
    """RBJ biquad: kind 'lp', 'hp' or 'bp'. freq may sweep (exponentially) to freq_end."""
    out = []
    x1 = x2 = y1 = y2 = 0.0
    count = len(samples)
    coeffs = None
    for i, x in enumerate(samples):
        if coeffs is None or (freq_end is not None and i % 32 == 0):
            f = freq if freq_end is None else freq * (freq_end / freq) ** (i / max(1, count - 1))
            f = min(f, RATE * 0.45)
            w = TAU * f / RATE
            alpha = math.sin(w) / (2 * q)
            c = math.cos(w)
            if kind == "lp":
                b0, b1, b2 = (1 - c) / 2, 1 - c, (1 - c) / 2
            elif kind == "hp":
                b0, b1, b2 = (1 + c) / 2, -(1 + c), (1 + c) / 2
            else:
                b0, b1, b2 = alpha, 0.0, -alpha
            a0, a1, a2 = 1 + alpha, -2 * c, 1 - alpha
            coeffs = (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)
        b0, b1, b2, a1, a2 = coeffs
        y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, x, y1, y
        out.append(y)
    return out


def env(count, attack, decay):
    """A fast linear attack, then an exponential decay (seconds)."""
    a = max(1, n(attack))
    return [(i / a if i < a else math.exp(-(i - a) / RATE / decay)) for i in range(count)]


def mul(a, b):
    return [x * y for x, y in zip(a, b)]


def mix(*parts):
    length = max(len(p) for p, _, _ in parts)
    out = [0.0] * length
    for samples, gain, offset in parts:
        start = n(offset)
        for i, s in enumerate(samples):
            if start + i < length:
                out[start + i] += gain * s
    return out


def pad(samples, seconds):
    return samples + [0.0] * max(0, n(seconds) - len(samples))


def sweep_sine(count, f0, f1, curve=1.0, shape="sine"):
    out, phase = [], 0.0
    for i in range(count):
        t = i / max(1, count - 1)
        f = f0 + (f1 - f0) * t ** curve
        phase += TAU * f / RATE
        if shape == "saw":
            out.append(2 * ((phase / TAU) % 1.0) - 1)
        else:
            out.append(math.sin(phase))
    return out


def partials(count, spec):
    """spec: (freq, amp, decay seconds). An additive bell or chime."""
    out = [0.0] * count
    for f, a, d in spec:
        k = TAU * f / RATE
        for i in range(count):
            out[i] += a * math.exp(-i / RATE / d) * math.sin(k * i)
    return out


def echo(samples, taps, length):
    """taps: (delay seconds, gain, lowpass Hz). A short room or stone echo."""
    out = pad(list(samples), length)
    for delay, gain, cutoff in taps:
        wet = biquad(samples, "lp", cutoff)
        start = n(delay)
        for i, s in enumerate(wet):
            if start + i < len(out):
                out[start + i] += gain * s
    return out


# ---- Sounds (section 15's priority order) ----

def sounds(rng):
    # 1. Wind-ups: the most important sounds in the game.

    # Red Eye: a dry scrape swelling over the 0.5 s wind-up: bone on stone, rough and rhythmic.
    c = n(0.55)
    grit = biquad(noise(rng, c), "bp", 1400, 1.2, freq_end=3200)
    rough = [0.35 + 0.65 * abs(math.sin(TAU * (18 + 30 * i / c) * i / RATE)) * (1.0 if rng.random() > 0.03 else 2.2) for i in range(c)]
    swell = [(0.12 + 0.88 * (i / c) ** 1.6) * (1.0 if i < c - n(0.04) else (c - i) / n(0.04)) for i in range(c)]
    body = biquad(noise(rng, c), "bp", 420, 2.0)
    write("S_WindUpRed", [g * r * w + 0.35 * b * w for g, r, w, b in zip(grit, rough, swell, body)])

    # Green Eye: a rising whistle with a breath under it, over the 0.6 s wind-up.
    c = n(0.62)
    out, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        f = 820 + 1500 * (t / 0.6) ** 2.2 + 18 * math.sin(TAU * 6.5 * t)
        phase += TAU * f / RATE
        out.append(math.sin(phase) * (0.15 + 0.85 * min(1.0, t / 0.6)) * (1.0 if t < 0.58 else max(0.0, (0.62 - t) / 0.04)))
    breath = biquad(noise(rng, c), "bp", 1800, 1.5, freq_end=3600)
    write("S_WindUpGreen", [o + 0.18 * b * (i / c) for i, (o, b) in enumerate(zip(out, breath))])

    # Boss: a deep bell (inharmonic partials), with a long tail.
    c = n(1.6)
    f = 98.0
    bell = partials(c, [(f * 0.5, 0.7, 1.1), (f, 1.0, 0.9), (f * 1.19, 0.45, 0.7), (f * 1.56, 0.35, 0.55),
                        (f * 2.0, 0.4, 0.5), (f * 2.66, 0.25, 0.35), (f * 3.01, 0.2, 0.3), (f * 4.1, 0.12, 0.2)])
    strike = mul(biquad(noise(rng, n(0.03)), "lp", 900), env(n(0.03), 0.001, 0.008))
    write("S_WindUpBoss", mix((bell, 1.0, 0), (strike, 0.6, 0)))

    # Boss, phase two: a two-note knock (wood on stone), for the twin Hand Cannons.
    def knock(pitch):
        k = n(0.18)
        tone = mul(partials(k, [(pitch, 1.0, 0.05), (pitch * 2.3, 0.4, 0.03)]), env(k, 0.0005, 0.06))
        thock = mul(biquad(noise(rng, k), "bp", pitch * 3, 2.5), env(k, 0.0005, 0.015))
        return [a + 0.8 * b for a, b in zip(tone, thock)]
    # Padded first: mix() is as long as its longest part, and until 0.15.0 that cut the second knock off.
    write("S_KnockBoss", mix((pad(knock(190), 0.5), 1.0, 0), (knock(142), 1.0, 0.22)))

    # An enemy bolt or slug leaves the hand: a short whoosh.
    c = n(0.28)
    whoosh = biquad(noise(rng, c), "bp", 600, 1.0, freq_end=2400)
    write("S_EnemyShot", [w * math.sin(math.pi * i / c) ** 0.7 for i, w in enumerate(whoosh)])

    # 2. Parry: a bright, bell-like ring (pitched a semitone higher per parry in game).
    c = n(1.1)
    f = 1318.5  # E6
    ring = partials(c, [(f, 1.0, 0.45), (f * 2.0, 0.35, 0.3), (f * 2.76, 0.4, 0.22), (f * 5.40, 0.2, 0.1),
                        (f * 0.5, 0.35, 0.6), (f * 1.003, 0.5, 0.5)])
    tick = mul(biquad(noise(rng, n(0.01)), "hp", 4000), env(n(0.01), 0.0002, 0.002))
    write("S_ParryRing", mix((ring, 1.0, 0), (tick, 0.7, 0)))

    # 2. Hand Cannon: a huge boom with a sub-bass drop and a crack.
    c = n(1.2)
    boom, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        freq = 34.0 + 110.0 * math.exp(-t / 0.05)
        phase += TAU * freq / RATE
        boom.append(math.tanh(1.8 * math.sin(phase)) * math.exp(-t / 0.4))
    crack = mul(biquad(noise(rng, c), "lp", 5000, 0.7, freq_end=300), env(c, 0.0005, 0.07))
    write("S_Cannon", echo(mix((boom, 1.0, 0), (crack, 0.9, 0)), [(0.09, 0.25, 900), (0.17, 0.12, 600)], 1.4))

    # 3. Finger Gun: a skin snap over a sharp slide crack, a low punch you feel in the chest, and a
    # stone echo. The punch (a fast pitch drop, softly saturated) is what makes it feel heavy.
    # Its own seed, so changing it never changes the sounds after it.
    frng = random.Random(1201)
    noise(rng, n(0.12)), noise(rng, n(0.12))  # what the first version drew, so the shared seed stays in step
    c = n(0.16)
    snap = mul(biquad(noise(frng, c), "bp", 2600, 3.0), env(c, 0.0003, 0.012))
    crack = mul(biquad(noise(frng, c), "hp", 1800), env(c, 0.0002, 0.022))
    thump = mul(sweep_sine(c, 220, 70), env(c, 0.0005, 0.03))
    punch, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        phase += TAU * (48.0 + 140.0 * math.exp(-t / 0.012)) / RATE
        punch.append(math.tanh(2.0 * math.sin(phase)) * math.exp(-t / 0.045))
    dry = mix((snap, 0.9, 0), (crack, 1.0, 0.002), (thump, 0.45, 0), (punch, 0.85, 0))
    write("S_FingerShot", echo(dry, [(0.065, 0.3, 2500), (0.11, 0.18, 1600), (0.16, 0.1, 1000), (0.24, 0.05, 700)], 0.5))

    # 4. Block: a muffled slap.
    c = n(0.16)
    slap = mul(biquad(noise(rng, c), "lp", 1100, 0.9), env(c, 0.0005, 0.03))
    low = mul(sweep_sine(c, 140, 60), env(c, 0.001, 0.05))
    write("S_Block", mix((slap, 1.0, 0), (low, 0.5, 0)))

    # 5. A Shadow dies: a wet ink splash (filtered noise and a scatter of bubbles).
    c = n(0.6)
    splash = mul(biquad(noise(rng, c), "lp", 2600, 0.8, freq_end=400), env(c, 0.002, 0.12))
    parts = [(splash, 1.0, 0)]
    for _ in range(14):
        k = n(rng.uniform(0.02, 0.05))
        f0 = rng.uniform(300, 900)
        parts.append((mul(sweep_sine(k, f0, f0 * 2.2, 0.5), env(k, 0.001, 0.012)), rng.uniform(0.15, 0.4), rng.uniform(0.0, 0.35)))
    write("S_InkBurst", mix(*parts))

    # 5. Reward: a glassy chime as the dead Shadow's light reaches the player.
    c = n(0.8)
    chime = mix((partials(c, [(1567.98, 1.0, 0.25), (1567.98 * 2.01, 0.3, 0.12), (1567.98 * 3.9, 0.15, 0.06)]), 0.8, 0),
                (partials(c, [(2093.0, 1.0, 0.3), (2093.0 * 2.01, 0.3, 0.14), (2093.0 * 3.9, 0.12, 0.06)]), 0.9, 0.07))
    write("S_Reward", chime)

    # 6. Bounce: a punchy "bwoip" that is still pleasant on the 500th jump.
    c = n(0.16)
    out, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        phase += TAU * (180.0 + 460.0 * (t / 0.16) ** 0.6) / RATE
        out.append((math.sin(phase) + 0.2 * math.sin(2 * phase)) * math.sin(math.pi * t / 0.16) ** 0.8)
    write("S_Bounce", biquad(out, "lp", 2400))

    # The player takes a hit: a low thud with a sour interval.
    c = n(0.3)
    thud = mul(biquad(noise(rng, c), "lp", 400), env(c, 0.001, 0.06))
    sour = mul([math.sin(TAU * 110 * i / RATE) + 0.7 * math.sin(TAU * 116.5 * i / RATE) for i in range(c)], env(c, 0.002, 0.1))
    write("S_Hurt", mix((thud, 1.0, 0), (sour, 0.5, 0)))

    # Reload: the Shadow blows on its fingertip (a soft breath, then a tiny click).
    c = n(0.5)
    breath = biquad(noise(rng, c), "bp", 900, 0.8, freq_end=500)
    shape = [math.sin(math.pi * min(1.0, i / n(0.4))) ** 1.5 if i < n(0.4) else 0.0 for i in range(c)]
    click = mul(biquad(noise(rng, n(0.01)), "hp", 3000), env(n(0.01), 0.0002, 0.002))
    write("S_Reload", mix((mul(breath, shape), 0.7, 0), (click, 0.5, 0.45)))

    # 7. Rage on: a knuckle-crack and a bass surge.
    c = n(1.0)
    parts = []
    for k in range(4):
        cl = n(0.012)
        parts.append((mul(biquad(noise(rng, cl), "bp", 2200 + 400 * k, 2.0), env(cl, 0.0002, 0.003)), 0.9, 0.025 * k + rng.uniform(0, 0.008)))
    surge, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        phase += TAU * (36.0 + 50.0 * min(1.0, t / 0.5)) / RATE
        surge.append(math.tanh(2.2 * math.sin(phase)) * min(1.0, max(0.0, t - 0.08) / 0.25) * math.exp(-max(0.0, t - 0.55) / 0.18))
    parts.append((biquad(surge, "lp", 300, 0.7, freq_end=1400), 1.0, 0))
    write("S_RageOn", mix(*parts))

    # 7. Rage off: a falling tone.
    c = n(0.7)
    fall = sweep_sine(c, 660, 160, 0.8, "saw")
    write("S_RageOff", mul(biquad(fall, "lp", 1800, 0.7, freq_end=400), [1.0 - i / c for i in range(c)]))

    # 8. Warnings: low ammo (two dry ticks), low health (a heartbeat), Rage ready (a rising shimmer).
    def tick_at(pitch):
        k = n(0.05)
        return mul(partials(k, [(pitch, 1.0, 0.012), (pitch * 2.7, 0.4, 0.006)]), env(k, 0.0003, 0.02))
    write("S_LowAmmo", pad(mix((tick_at(1800), 1.0, 0), (tick_at(1500), 1.0, 0.09)), 0.25))

    def beat():
        k = n(0.14)
        return mul(sweep_sine(k, 75, 45), env(k, 0.004, 0.045))
    write("S_LowHealth", pad(mix((beat(), 1.0, 0), (beat(), 0.7, 0.18)), 0.5))

    c = n(0.9)
    notes = [587.33, 880.0, 1174.66, 1760.0]  # D5 A5 D6 A6
    shimmer = mix(*[(partials(c - n(0.07 * k), [(f, 1.0, 0.25), (f * 2.0, 0.25, 0.12)]), 0.7, 0.07 * k) for k, f in enumerate(notes)])
    write("S_RageReady", shimmer)

    # "Finger gun sounds: Pew pew" (section 15): mouth sounds instead of gunshots.
    def mouth(f0, f1, seconds, formant, pop):
        k = n(seconds)
        voice = sweep_sine(k, f0, f1, 0.6, "saw")
        vowel = mix((biquad(voice, "bp", formant, 2.0), 1.0, 0), (biquad(voice, "bp", formant * 2.6, 3.0), 0.4, 0))
        shape = [min(1.0, i / n(0.012)) * (1.0 - i / k) ** 0.8 for i in range(k)]
        burst = mul(biquad(noise(rng, n(0.02)), "lp", 1500), env(n(0.02), 0.0005, 0.006))
        return mix((mul(vowel, shape), 1.0, pop), (burst, 0.8, 0))
    write("S_PewShot", mouth(1100, 380, 0.2, 900, 0.01))
    write("S_PewCannon", mouth(260, 90, 0.55, 500, 0.02))

    # Hits, kills and footing (added 2026-12-01), on their own seed so the older sounds stay the same.
    hrng = random.Random(1202)

    # A shot lands: a short thwack into ink (a low-mid thump, a bright tick, a wet slap).
    c = n(0.14)
    body = mul(sweep_sine(c, 320, 110), env(c, 0.0005, 0.035))
    tick = mul(biquad(noise(hrng, c), "hp", 3500), env(c, 0.0002, 0.004))
    wet = mul(biquad(noise(hrng, c), "bp", 1200, 1.4, freq_end=600), env(c, 0.001, 0.025))
    write("S_Hit", mix((body, 1.0, 0), (tick, 0.7, 0), (wet, 0.6, 0.004)))

    # A kill: a deeper crunch with a sub drop, and a glassy tick on top that says "done".
    c = n(0.45)
    sub, phase = [], 0.0
    for i in range(c):
        t = i / RATE
        phase += TAU * (40.0 + 90.0 * math.exp(-t / 0.03)) / RATE
        sub.append(math.tanh(2.4 * math.sin(phase)) * math.exp(-t / 0.09))
    crunch = mul(biquad(noise(hrng, c), "bp", 700, 1.1, freq_end=300), env(c, 0.001, 0.06))
    glass = partials(n(0.3), [(2637.0, 1.0, 0.08), (2637.0 * 2.7, 0.3, 0.04)])
    write("S_Kill", mix((sub, 1.0, 0), (crunch, 0.8, 0), (glass, 0.35, 0.01)))

    # A footstep on stone: a soft scuff and a small low thud. Quiet: it plays three times a second.
    c = n(0.12)
    scuff = mul(biquad(noise(hrng, c), "lp", 1300, 0.8, freq_end=500), env(c, 0.002, 0.03))
    heel = mul(sweep_sine(c, 95, 55), env(c, 0.001, 0.025))
    write("S_Step", mix((scuff, 1.0, 0), (heel, 0.8, 0)))

    # Landing: a heavier thud and a dusty scrape.
    c = n(0.3)
    thud = mul(sweep_sine(c, 120, 42), env(c, 0.001, 0.07))
    dust = mul(biquad(noise(hrng, c), "lp", 900, 0.7, freq_end=300), env(c, 0.002, 0.08))
    write("S_Land", mix((thud, 1.0, 0), (dust, 0.7, 0.003)))

    # A miss chips the stone (added 2026-12-22, its own seed): a hard dry tick, a short stony ping,
    # and two or three crumbs falling after it.
    crng = random.Random(1222)
    c = n(0.2)
    tick = mul(biquad(noise(crng, c), "hp", 2400), env(c, 0.0002, 0.006))
    stone = partials(c, [(1430.0, 1.0, 0.012), (2310.0, 0.7, 0.009), (3170.0, 0.4, 0.006)])
    grit = mul(biquad(noise(crng, c), "bp", 1700, 1.2, freq_end=900), env(c, 0.0005, 0.02))
    parts = [(tick, 1.0, 0), (stone, 0.5, 0), (grit, 0.5, 0.002)]
    for k in range(3):
        cl = n(0.012)
        parts.append((mul(biquad(noise(crng, cl), "bp", 2600 + 500 * k, 2.5), env(cl, 0.0002, 0.003)), 0.22 - 0.05 * k, 0.05 + 0.035 * k + crng.uniform(0, 0.012)))
    write("S_Chip", mix(*parts))
    menus_and_place()


def menus_and_place():
    """The menus, the wave bell and the Undercroft's air (added for 0.13.0, on their own seed)."""
    rng = random.Random(1301)

    # Moving through a menu: the tip of a dry brush touching paper.
    c = n(0.045)
    write("S_MenuMove", mix((mul(biquad(noise(rng, c), "bp", 2100, 1.1, freq_end=1300), env(c, 0.002, 0.011)), 1.0, 0)))
    # Choosing: a knuckle on wood, then the brush laid down.
    c = n(0.16)
    knock = mul(sweep_sine(c, 330, 170), env(c, 0.0006, 0.022))
    lay = mul(biquad(noise(rng, c), "bp", 1500, 0.9, freq_end=500), env(c, 0.004, 0.035))
    write("S_MenuConfirm", mix((knock, 1.0, 0), (lay, 0.7, 0.008)))
    # Going back: the same brush lifted away, lower and softer.
    c = n(0.11)
    lift = mul(biquad(noise(rng, c), "bp", 700, 1.0, freq_end=1200), env(c, 0.012, 0.03))
    write("S_MenuBack", mix((mul(sweep_sine(c, 190, 140), env(c, 0.001, 0.02)), 0.8, 0), (lift, 0.8, 0)))

    # A new wave: the cracked bell, far off. Its partials do not agree with each other (that is what a
    # cracked bell sounds like) and the crack buzzes at the start.
    c = n(2.6)
    strike = partials(c, [(98.0, 1.0, 0.95), (101.3, 0.7, 0.8), (196.5, 0.55, 0.6), (238.0, 0.5, 0.5), (307.0, 0.28, 0.32),
                          (411.0, 0.22, 0.22), (529.0, 0.14, 0.14), (742.0, 0.08, 0.08)])
    buzz = mul(biquad(noise(rng, c), "bp", 620, 5.0), env(c, 0.001, 0.12))
    write("S_WaveBell", echo(biquad(mix((strike, 1.0, 0), (buzz, 0.16, 0)), "lp", 1500), [(0.11, 0.32, 900), (0.23, 0.2, 700), (0.41, 0.12, 500)], 3.1))

    # The air down there: wind finding its way in somewhere, and water dripping far apart. It loops:
    # the wind's swell repeats exactly and its noise is crossfaded round the join.
    length, join = n(16.0), n(2.0)
    wind = [0.0] * (length + join)
    for freq, q, gain, turns, phase in ((170, 0.8, 1.0, 1, 0.0), (420, 2.2, 0.35, 2, 1.7), (760, 5.0, 0.10, 3, 4.0)):
        layer = biquad(noise(rng, length + join), "bp", freq, q)
        for i, s in enumerate(layer):
            wind[i] += s * gain * (0.62 + 0.38 * math.sin(TAU * turns * i / length + phase))
    air = [wind[i] if i >= join else wind[i] * math.sqrt(i / join) + wind[i + length] * math.sqrt(1 - i / join) for i in range(length)]
    for at, pitch, gain in ((2.3, 1180, 0.35), (6.9, 940, 0.24), (7.35, 1410, 0.12), (12.6, 1060, 0.3)):
        c = n(0.12)
        drop = mul(sweep_sine(c, pitch, pitch * 1.5), env(c, 0.001, 0.018))
        for i, s in enumerate(echo(drop, [(0.13, 0.4, 1800), (0.29, 0.26, 1300), (0.47, 0.15, 900), (0.7, 0.08, 700)], 1.4)):
            air[(n(at) + i) % length] += s * gain * 0.10
    write("S_Ambience", air, peak_db=-14.0)

    # The Boss's other two attacks. Each has its own seed, so nothing above changes.
    # The lunge: stone dragged under a great weight, rising for as long as the coil (0.5 s), over two
    # heartbeats; then the rush of the spring, which stops dead as the blow lands (0.7 s).
    lrng = random.Random(1501)
    c = n(0.7)
    coil = n(0.5)
    drag = biquad(noise(lrng, c), "bp", 260, 1.4, freq_end=900)
    teeth = [0.3 + 0.7 * abs(math.sin(TAU * (11 + 14 * i / c) * i / RATE)) for i in range(c)]
    drag = [d * r * ((0.2 + 0.8 * (i / coil) ** 1.4) if i < coil else max(0.0, 1 - (i - coil) / n(0.05))) for i, (d, r) in enumerate(zip(drag, teeth))]
    beat = mul(sweep_sine(n(0.16), 96, 44), env(n(0.16), 0.002, 0.05))
    rush = biquad(noise(lrng, n(0.2)), "bp", 500, 0.9, freq_end=3000)
    rush = [r * (i / len(rush)) ** 1.5 * min(1.0, (len(rush) - i) / n(0.008)) for i, r in enumerate(rush)]
    write("S_LungeBoss", mix((drag, 1.0, 0), (beat, 1.1, 0.0), (beat, 1.3, 0.24), (rush, 0.9, 0.5)))

    # The held shot: a hum with a beat in it that climbs a fifth and quickens for as long as it holds
    # (1.25 s), then cuts out: the silence is the shot leaving. No bell and no knock, so it cannot be
    # taken for the other two.
    hrng = random.Random(1502)
    c = n(1.25)
    hum, phase, pulse = [], 0.0, 0.0
    for i in range(c):
        x = i / c
        phase += TAU * 147.0 * 2 ** (x ** 1.5 * 7 / 12) / RATE
        pulse += TAU * (5.0 + 13.0 * x * x) / RATE
        tone = math.sin(phase) + 0.45 * math.sin(2.005 * phase) + 0.30 * math.sin(3.01 * phase) * x + 0.18 * math.sin(4.98 * phase) * x * x
        level = min(1.0, i / n(0.03)) * (0.35 + 0.65 * x) * min(1.0, (c - i) / n(0.012))
        hum.append(tone * level * (0.72 + 0.28 * math.sin(pulse)))
    air_in = biquad(noise(hrng, c), "bp", 900, 2.0, freq_end=2600)
    write("S_HeldBoss", mix((hum, 1.0, 0), ([a * (i / c) ** 2 * min(1.0, (c - i) / n(0.012)) for i, a in enumerate(air_in)], 0.35, 0)))

    # The low sweep: something heavy rolling along the floor, faster and faster (0.9 s), under a breath
    # that opens out as it swings. Low and broken up, where the held shot is a clear climbing note.
    srng = random.Random(1503)
    c = n(0.9)
    roll, phase = [], 0.0
    grind = biquad(noise(srng, c), "bp", 180, 1.1, freq_end=420)
    for i in range(c):
        x = i / c
        phase += (7.0 + 19.0 * x * x) / RATE  # knocks a second
        knock_at = phase % 1.0
        thump = math.exp(-knock_at * 7.0) * math.sin(TAU * 62.0 * knock_at / (7.0 + 19.0 * x * x))
        roll.append((0.9 * grind[i] * (0.4 + 0.6 * math.exp(-knock_at * 3.0)) + 0.8 * thump) * (0.3 + 0.7 * x) * min(1.0, i / n(0.01)) * min(1.0, (c - i) / n(0.02)))
    swing = biquad(noise(srng, n(0.3)), "bp", 420, 1.0, freq_end=2200)
    swing = [w * (i / len(swing)) ** 2 * min(1.0, (len(swing) - i) / n(0.02)) for i, w in enumerate(swing)]
    write("S_SweepBoss", mix((roll, 1.0, 0), (swing, 0.55, 0.6)))

    # The guard goes up: a slab set down. And what a shot does to it: a dry, dead clack with no ring, so
    # it is never mistaken for a hit or a parry.
    grng = random.Random(1504)
    c = n(0.3)
    slab = mul(partials(c, [(118, 1.0, 0.06), (187, 0.6, 0.045), (331, 0.3, 0.03)]), env(c, 0.001, 0.09))
    face = mul(biquad(noise(grng, c), "bp", 900, 1.2), env(c, 0.0005, 0.02))
    write("S_GuardBoss", mix((slab, 1.0, 0), (face, 0.8, 0)))
    c = n(0.12)
    clack = mul(partials(c, [(640, 1.0, 0.012), (1010, 0.7, 0.009), (1730, 0.4, 0.006)]), env(c, 0.0003, 0.02))
    dust = mul(biquad(noise(grng, c), "bp", 2400, 1.4), env(c, 0.0003, 0.012))
    write("S_Guarded", mix((clack, 1.0, 0), (dust, 0.7, 0)))


def dry_fire(rng):
    # The trigger with nothing left: the thumb's knuckle drops on nothing. Two small dry clicks close
    # together, no body and no echo, so it can never be taken for a shot.
    c = n(0.05)
    snap = mul(biquad(noise(rng, c), "bp", 2600, 1.6), env(c, 0.0005, 0.006))
    knuckle = mul(sweep_sine(c, 520, 380), env(c, 0.0005, 0.009))
    write("S_DryFire", pad(mix((snap, 1.0, 0), (knuckle, 0.6, 0), (snap, 0.45, 0.028)), 0.12))


def main():
    rng = random.Random(1130)  # seeded: the same files every time
    sounds(rng)
    dry_fire(rng)  # after the others, so theirs stay as they were


if __name__ == "__main__":
    main()
