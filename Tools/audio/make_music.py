#!/usr/bin/env python3
"""Composes and renders Gun & Parry's music (First Direction section 15). Copyright 2026-2027 Cinqic.
All rights reserved.

    Tools/audio/get_soundfont.sh                      (once: the FluidR3 GM soundfont, MIT)
    python3 -I Tools/audio/make_music.py [out dir]    (default SourceArt/Audio/Game)
    Tools/ue.sh editor_py Tools/editor/import_audio.py

Direction (Markus, 2026-11-30): inspired by the dark gothic orchestral style of Elden Ring's score,
not a copy of it. Every melody, rhythm and progression here is our own. The style borrowed: driving
low strings in triple time, timpani and war drums, brass stabs, a full choir, pipe organ and bells,
harmonic minor with a Phrygian flat second, and a solemn harp-and-cello theme for the menus.

The score is written below as code and played through FluidSynth (the system's libfluidsynth, by
ctypes) with the FluidR3 GM soundfont, in a large reverberant hall. Each loop is rendered with a
tail, and the tail is folded back onto the start, so it loops seamlessly with its reverb intact.

The three game layers share one tempo and length, start together and stay in sync; the game fades
them in and out on the beat (Audio/GPMusic.cpp, which also holds the beat length):
  S_Music_Base  always on in a run: low strings ostinato, choir pad, timpani
  S_Music_Boss  while a Boss lives: brass stabs, horn line, war drums, tremolo strings, bells
  S_Music_Rage  during Shadow Rage: the full choir and violins on the theme, organ, timpani
  S_Music_Menu  the title and menus: harp, solo cello, soft choir and organ, slower
"""
import ctypes
import os
import random
import struct
import sys
import wave

RATE = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "SourceArt", "Audio", "Game")
SOUNDFONT = os.environ.get("GP_SOUNDFONT", os.path.expanduser(
    "~/.local/share/gunparry/audio-tools/root/usr/share/sounds/sf2/FluidR3_GM.sf2"))

# The game's tempo: 3/4 at 138 BPM, 16 bars (20.87 s). GPMusic.cpp's MusicBeat must match.
BPM = 138
BEAT = 60.0 / BPM
BEATS_PER_BAR = 3
BARS = 16
TAIL = 6.0

# General MIDI programs (0-based).
GM = {"harpsichord": 6, "bells": 14, "organ": 19, "violin": 40, "cello": 42, "contrabass": 43,
      "tremolo": 44, "pizzicato": 45, "harp": 46, "timpani": 47, "strings": 48, "choir": 52,
      "oohs": 53, "trombone": 57, "horn": 60, "brass": 61, "taiko": 116}
DRUMS = 9
CRASH, BASS_DRUM, GONG = 49, 35, 52  # GM percussion notes (52: the Chinese cymbal, used as a gong)


def midi(name):
    """'D4' or 'C#5' or 'Eb3' to a MIDI note number."""
    letters = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
    pitch = letters[name[0]]
    rest = name[1:]
    while rest and rest[0] in "#b":
        pitch += 1 if rest[0] == "#" else -1
        rest = rest[1:]
    return pitch + 12 * (int(rest) + 1)


# D minor, two bars per chord: i - VI - iv - V | i - bII (Phrygian) - iv - V7.
CHORDS = [
    ("D2", ["D3", "F3", "A3"]), ("Bb1", ["Bb2", "D3", "F3"]), ("G1", ["G2", "Bb2", "D3"]), ("A1", ["A2", "C#3", "E3"]),
    ("D2", ["D3", "F3", "A3"]), ("Eb2", ["Eb3", "G3", "Bb3"]), ("G1", ["G2", "Bb2", "D3"]), ("A1", ["A2", "C#3", "E3", "G3"]),
]


def chord_at(bar):
    root, tones = CHORDS[(bar // 2) % len(CHORDS)]
    return midi(root), [midi(t) for t in tones]


class Score:
    """Note events in beats; rendered by FluidSynth."""

    def __init__(self, beat_seconds, bars, beats_per_bar=3, seed=0):
        self.beat = beat_seconds
        self.bars = bars
        self.bpb = beats_per_bar
        self.events = []    # (seconds, order, kind, args)
        self.programs = {}  # channel: program
        self.volumes = {}
        self.rng = random.Random(seed)

    def program(self, channel, name, volume=100):
        self.programs[channel] = GM[name]
        self.volumes[channel] = volume

    def note(self, channel, pitch, beat, length, velocity):
        velocity = max(1, min(127, int(velocity + self.rng.uniform(-5, 5))))
        start = beat * self.beat
        end = (beat + length) * self.beat
        self.events.append((start, 1, "on", (channel, pitch, velocity)))
        self.events.append((end, 0, "off", (channel, pitch)))

    def length(self):
        return self.bars * self.bpb * self.beat


def render(score, name):
    lib = ctypes.CDLL("libfluidsynth.so.3")
    lib.new_fluid_settings.restype = ctypes.c_void_p
    lib.new_fluid_synth.restype = ctypes.c_void_p
    lib.new_fluid_synth.argtypes = [ctypes.c_void_p]
    lib.fluid_settings_setnum.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_double]
    lib.fluid_settings_setint.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    lib.fluid_synth_sfload.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int]
    for fn in ("fluid_synth_noteon", "fluid_synth_cc"):
        getattr(lib, fn).argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    lib.fluid_synth_noteoff.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    lib.fluid_synth_program_change.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
    lib.fluid_synth_write_float.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
                                            ctypes.c_void_p, ctypes.c_int, ctypes.c_int]

    settings = lib.new_fluid_settings()
    lib.fluid_settings_setnum(settings, b"synth.sample-rate", float(RATE))
    lib.fluid_settings_setnum(settings, b"synth.gain", 0.4)
    lib.fluid_settings_setint(settings, b"synth.polyphony", 1024)
    # A large stone hall.
    lib.fluid_settings_setnum(settings, b"synth.reverb.room-size", 0.92)
    lib.fluid_settings_setnum(settings, b"synth.reverb.damp", 0.25)
    lib.fluid_settings_setnum(settings, b"synth.reverb.width", 1.0)
    lib.fluid_settings_setnum(settings, b"synth.reverb.level", 0.75)
    synth = lib.new_fluid_synth(settings)
    if lib.fluid_synth_sfload(synth, SOUNDFONT.encode(), 1) < 0:
        raise SystemExit(f"could not load the soundfont {SOUNDFONT}: run Tools/audio/get_soundfont.sh")
    for channel, program in score.programs.items():
        if channel != DRUMS:
            lib.fluid_synth_program_change(synth, channel, program)
        lib.fluid_synth_cc(synth, channel, 7, score.volumes[channel])  # channel volume
        lib.fluid_synth_cc(synth, channel, 91, 110)                     # reverb send

    loop = int(score.length() * RATE)
    total = loop + int(TAIL * RATE)
    left = (ctypes.c_float * total)()
    right = (ctypes.c_float * total)()
    position = 0
    for seconds, _, kind, args in sorted(score.events, key=lambda e: (e[0], e[1])) + [(total / RATE, 0, "end", ())]:
        target = min(total, int(seconds * RATE))
        if target > position:
            count = target - position
            lib.fluid_synth_write_float(synth, count, ctypes.byref(left, position * 4), 0, 1, ctypes.byref(right, position * 4), 0, 1)
            position = target
        if kind == "on":
            lib.fluid_synth_noteon(synth, *args)
        elif kind == "off":
            lib.fluid_synth_noteoff(synth, *args)
    # Fold the tail onto the start: the loop's own reverb and ringing notes continue seamlessly.
    out_l = list(left[:loop])
    out_r = list(right[:loop])
    for i in range(loop, total):
        out_l[i - loop] += left[i]
        out_r[i - loop] += right[i]
    write_stereo(name, out_l, out_r)
    lib.delete_fluid_synth(ctypes.c_void_p(synth))
    lib.delete_fluid_settings(ctypes.c_void_p(settings))


def write_stereo(name, left, right, peak_db=-1.0):
    peak = max(1e-9, max(max(abs(s) for s in left), max(abs(s) for s in right)))
    scale = 10 ** (peak_db / 20) / peak
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, name + ".wav")
    data = bytearray()
    for l, r in zip(left, right):
        data += struct.pack("<hh", int(l * scale * 32767), int(r * scale * 32767))
    with wave.open(path, "wb") as handle:
        handle.setnchannels(2)
        handle.setsampwidth(2)
        handle.setframerate(RATE)
        handle.writeframes(bytes(data))
    print(f"{os.path.relpath(path)}: {len(left) / RATE:.2f} s, peak scaled by {scale:.2f}")


# ---- The game layers ----

def base():
    s = Score(BEAT, BARS, seed=1)
    s.program(0, "contrabass", 110)
    s.program(1, "cello", 105)
    s.program(2, "oohs", 80)
    s.program(3, "timpani", 105)
    for bar in range(BARS):
        b0 = bar * 3
        root, tones = chord_at(bar)
        # Driving low strings in eighths: root, root, fifth, root, flat sixth, fifth (a dark lean).
        for e, step in enumerate((0, 0, 7, 0, 8, 7)):
            accent = 100 if e == 0 else 82 if e == 3 else 70
            s.note(0, root + step, b0 + e * 0.5, 0.45, accent)
            s.note(1, root + 12 + step, b0 + e * 0.5, 0.45, accent - 8)
        if bar % 2 == 0:
            for t in tones[:3]:
                s.note(2, t, b0, 6, 62)
        s.note(3, root + 12 if root + 12 <= 57 else root, b0, 1, 95)
        if bar % 4 == 3:  # a timpani pickup into each phrase
            for k in range(4):
                s.note(3, root + 12 if root + 12 <= 57 else root, b0 + 2 + k * 0.25, 0.25, 60 + 10 * k)
    return s


HORN_LINE = ["D4", "A3", "Bb3", "D4", "G3", "Bb3", "A3", "C#4", "D4", "F4", "Eb4", "G4", "D4", "Bb3", "C#4", "E4"]


def boss():
    s = Score(BEAT, BARS, seed=2)
    s.program(0, "brass", 105)
    s.program(1, "horn", 100)
    s.program(2, "tremolo", 85)
    s.program(3, "taiko", 115)
    s.program(4, "bells", 85)
    s.program(DRUMS, "taiko", 100)
    for bar in range(BARS):
        b0 = bar * 3
        root, tones = chord_at(bar)
        # Brass stabs on the downbeat and the "and" of two.
        for beat, vel in ((0, 110), (1.5, 96)):
            for t in tones[:3]:
                s.note(0, t + 12, b0 + beat, 0.35, vel)
        # The horns: one long note a bar, an original line of chord tones.
        s.note(1, midi(HORN_LINE[bar]), b0, 2.9, 92)
        if bar % 2 == 0:
            for t in tones[:3]:
                s.note(2, t + 24, b0, 5.9, 70)
        # War drums: a triple-time gallop.
        for beat, vel in ((0, 120), (1, 80), (1.5, 95), (2, 105), (2.5, 80)):
            s.note(3, 48 if beat == 0 else 52, b0 + beat, 0.4, vel)
        if bar % 4 == 0:
            s.note(4, root + 36, b0, 6, 90)
            s.note(DRUMS, CRASH, b0, 2, 95)
        if bar % 8 == 7:
            for k in range(6):
                s.note(3, 52, b0 + k * 0.5, 0.25, 80 + 7 * k)
    return s


# The theme the choir sings in Rage: (note, beats), two bars per line. Our own melody.
THEME = [
    [("A4", 2), ("D5", 1), ("F5", 1.5), ("E5", 0.5), ("D5", 1)],
    [("F5", 2), ("D5", 1), ("C5", 1), ("D5", 2)],
    [("Bb4", 2), ("D5", 1), ("G5", 2), ("F5", 1)],
    [("E5", 2), ("C#5", 1), ("A4", 3)],
    [("A4", 1), ("D5", 1), ("F5", 1), ("A5", 2), ("G5", 1)],
    [("G5", 2), ("Eb5", 1), ("Bb4", 3)],
    [("D5", 1), ("Bb4", 1), ("G4", 1), ("Bb4", 1), ("D5", 1), ("G5", 1)],
    [("E5", 2), ("G5", 1), ("C#5", 2), ("A4", 1)],
]


def harmony_below(pitch, tones):
    """The nearest chord tone below a melody note (for the altos)."""
    candidates = [t + 12 * k for t in tones for k in range(-2, 4) if t + 12 * k < pitch - 2]
    return max(candidates) if candidates else pitch - 4


def rage():
    s = Score(BEAT, BARS, seed=3)
    s.program(0, "choir", 115)
    s.program(1, "violin", 95)
    s.program(2, "organ", 70)
    s.program(3, "timpani", 110)
    s.program(4, "strings", 90)
    s.program(DRUMS, "taiko", 100)
    for line_index, line in enumerate(THEME):
        beat = line_index * 6
        root, tones = chord_at(line_index * 2)
        for name, length in line:
            pitch = midi(name)
            s.note(0, pitch, beat, length * 0.95, 105)                     # sopranos
            s.note(0, harmony_below(pitch, tones), beat, length * 0.95, 92)  # altos
            s.note(1, pitch + 12, beat, length * 0.95, 85)                 # violins, an octave up
            beat += length
        b0 = line_index * 6
        for t in tones[:3]:
            s.note(0, t, b0, 5.9, 88)        # tenors and basses hold the chord
            s.note(2, t, b0, 5.9, 85)        # the organ under them
        s.note(2, root, b0, 5.9, 90)
        for k in range(12):                  # low strings in driving eighths
            s.note(4, root + 12 + (7 if k % 3 == 2 else 0), b0 + k * 0.5, 0.45, 95 if k % 6 == 0 else 75)
        for k in range(6):                   # timpani on every beat
            s.note(3, root + 12 if root + 12 <= 57 else root, b0 + k, 0.9, 110 if k % 3 == 0 else 85)
        s.note(DRUMS, CRASH if line_index % 2 == 0 else GONG, b0, 3, 100)
    return s


# ---- The menus ----

MENU_BPM = 66
MENU_CELLO = [
    [("A3", 3), ("D4", 3)], [("F4", 4), ("D4", 2)], [("D4", 3), ("Bb3", 3)], [("C#4", 4), ("E4", 2)],
    [("F4", 3), ("A4", 3)], [("G4", 4), ("Bb3", 2)], [("Bb3", 3), ("D4", 3)], [("C#4", 6)],
]


def menu():
    s = Score(60.0 / MENU_BPM, BARS, seed=4)
    s.program(0, "harp", 95)
    s.program(1, "cello", 100)
    s.program(2, "oohs", 70)
    s.program(3, "organ", 50)
    for bar in range(BARS):
        b0 = bar * 3
        root, tones = chord_at(bar)
        arp = [tones[0] + 12, tones[1] + 12, tones[2] + 12, tones[0] + 24, tones[2] + 12, tones[1] + 12]
        for e, pitch in enumerate(arp):
            s.note(0, pitch, b0 + e * 0.5, 2.0, 70 if e else 82)
        if bar % 2 == 0:
            s.note(3, root + 12, b0, 6, 60)
            if bar % 4 == 0:
                for t in tones[:3]:
                    s.note(2, t + 12, b0, 6, 50)
    beat = 0.0
    for line in MENU_CELLO:
        for name, length in line:
            s.note(1, midi(name), beat, length * 0.97, 78)
            beat += length
    return s


def main():
    if not os.path.exists(SOUNDFONT):
        raise SystemExit(f"missing {SOUNDFONT}: run Tools/audio/get_soundfont.sh")
    render(base(), "S_Music_Base")
    render(boss(), "S_Music_Boss")
    render(rage(), "S_Music_Rage")
    render(menu(), "S_Music_Menu")


if __name__ == "__main__":
    main()
