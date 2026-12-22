"""The music of Gun & Parry, written out. Copyright 2026-2027 Cinqic. All rights reserved.

Two pieces from one idea. The motif is a strike and its parry: down a fourth, then up a semitone and
back (D, A, B flat, A). In the menu theme a lone violin sings it over a harp; in the fight the horns
have it, the low strings gallop on it, and in the Cathedral section everyone does.

    fight()   80 bars of 3/4 at 138, D minor, 1 min 44 s, ten sections of eight bars:
              Threshold, Blade, Answer, Stairs (a bass that sinks by semitones), Crypt (quiet; keys a
              major third apart), Rising, Cathedral (the theme in G minor), Circle (a canon round the
              circle of fifths), Return of the Blade, and a turn home.
              Three layers of the same bars: Base always plays, Boss adds low brass, organ, men and
              drums, Rage adds the full choir, trumpets, bells and racing violins.
    menu()    32 bars of 3/4 at 60, 1 min 36 s.

Times are in eighth notes, six to a bar. Melodies are "note:length" words, bars split by "|".
"""
import random
import re

from lmms_song import Song, Track, TICKS, eq, hall

EIGHTH = TICKS // 2
BAR = 6
STEPS = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
KINDS = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 7, 10), "m7b5": (0, 3, 6, 10), "m6": (0, 3, 7, 9), "sus": (0, 5, 7), "dim": (0, 3, 6)}

# Program numbers in the orchestra's SoundFonts (build_orchestra.py). Each part names its file and how early it
# starts; how loud each program is comes from build_orchestra.py's report (LEVELS).
VIOLINS, VIOLINS_SHORT, VIOLINS_TREM, VIOLAS, VIOLAS_SHORT, VIOLAS_TREM = 0, 1, 2, 3, 4, 5
CELLOS, CELLOS_SHORT, CELLOS_TREM, BASSES, BASSES_SHORT, SOLO_VIOLIN, HARP = 6, 7, 8, 9, 10, 12, 13
HORNS, HORNS_SHORT, TROMBONES, TROMBONES_SHORT, TRUMPETS, TRUMPETS_SHORT, TUBA, TUBA_SHORT, ORGAN, ORGAN_SOFT = range(14, 24)
TIMPANI, TIMPANI_ROLL, BELLS, DRUMS = 24, 25, 26, 27
AH, OO, OH = 30, 34, 38  # choir: + 0 soprano, 1 alto, 2 tenor, 3 bass
BASS_DRUM, THUD, WAR_DRUM, TENOR_LOW, TENOR_HIGH, CRASH, CYMBAL, GONG, CYMBAL_SWELL = 36, 38, 40, 43, 45, 49, 51, 52, 53


def pitch(name):
    m = re.fullmatch(r"([A-G])([#b]?)(\d)", name)
    return STEPS[m[1]] + {"": 0, "#": 1, "b": -1}[m[2]] + 12 * (int(m[3]) + 1)


def melody(text, bar=0):
    """[(start, length, midi)] in eighths from the first bar given; every bar must add up."""
    out = []
    for index, words in enumerate(text.split("|")):
        at = (bar + index) * BAR
        end = at + BAR
        for word in words.split():
            name, _, length = word.partition(":")
            length = float(length)
            if name != "r":
                out.append((at, length, pitch(name)))
            at += length
        if at != end:
            raise SystemExit(f"bar {bar + index + 1} of '{text[:40]}' is {at - end + BAR} eighths long")
    return out


class Chord:
    def __init__(self, text):
        name, _, bass = text.partition("/")
        m = re.fullmatch(r"([A-G][#b]?)(.*)", name)
        self.text = text
        self.root = pitch(m[1] + "4") % 12
        self.tones = [(self.root + step) % 12 for step in KINDS[m[2]]]
        self.third, self.fifth = self.tones[1], self.tones[2]
        self.bass = pitch(bass + "4") % 12 if bass else self.root


def chords(text):
    return [Chord(word) for word in text.split()]


def at_or_above(tone, low):
    return low + (tone - low) % 12


def voicings(progression, low, high, voices, span=16, top=None):
    """Chord by chord, the closest full voicing to the last one, without parallel fifths or octaves."""
    out, last = [], None
    for index, chord in enumerate(progression):
        best, best_cost = None, 1e9
        pool = [n for n in range(low, high + 1) if n % 12 in chord.tones]

        def grow(taken):
            if len(taken) == voices:
                yield taken
                return
            for n in pool:
                if not taken or (3 <= n - taken[-1] <= 12 and n - taken[0] <= span):
                    yield from grow(taken + [n])
        for option in grow([]):
            pcs = {n % 12 for n in option}
            cost = 9 * (chord.third not in pcs) + (4 * (chord.root not in pcs) if voices > 2 else 0)
            cost += 6 * sum(1 for n in option if n % 12 == chord.third and [m % 12 for m in option].count(chord.third) > 1)
            if len(chord.tones) > 3:
                cost += 4 * (chord.tones[3] not in pcs)
            if last:
                cost += sum(abs(a - b) for a, b in zip(option, last))
                if option == last and progression[index - 1].text != chord.text:
                    cost += 1
                for i in range(voices):
                    for j in range(i):
                        gap, before = (option[i] - option[j]) % 12, (last[i] - last[j]) % 12
                        if gap == before and gap in (0, 7) and option[i] != last[i]:
                            cost += 7
            else:
                cost += abs(sum(option) / voices - (low + high) / 2)
            if top is not None:
                cost += 0.4 * abs(option[-1] - top[index])
            if cost < best_cost:
                best, best_cost = option, cost
        out.append(best)
        last = best
    return out


class Piece:
    """Collects notes per track, then turns them into LMMS clips of one section each."""

    def __init__(self, song, levels, sections, harmony, seed):
        self.song, self.levels, self.sections, self.harmony = song, levels, sections, harmony
        self.rng = random.Random(seed)
        self.parts = []

    def dynamic(self, at):
        """How hard the players play at a moment, 0-1: the section's start and end, joined up."""
        bar = min(max(at / BAR, 0), self.song.bars - 0.001)
        index = int(bar // 8)
        first, last = self.levels[index]
        return first + (last - first) * (bar / 8 - index)

    def part(self, layer, name, font, program, db, pan, channel, speak=0.0, loose=1.0, breath=None):
        """db: how loud the part is at full velocity. speak: seconds it starts early, so it is heard on the beat.
        breath: "line" swells inside each long note of a tune, a number swells over that many bars."""
        level = LEVELS[program]
        track = Track(layer, name, font, program, round(min(400.0, 100.0 * 10 ** ((db - level) / 20)), 2), pan, channel)
        part = {"track": track, "notes": [], "early": round(speak * self.song.bpm / 60 * TICKS), "loose": loose, "breath": breath}
        self.parts.append(part)
        self.song.tracks.append(track)

        def add(notes, touch=1.0, hold=1.0, accents=None):
            """notes: (start, length, midi) or (start, length, midi, extra touch)."""
            for note in notes:
                start, length, midi = note[:3]
                force = touch * (note[3] if len(note) > 3 else 1.0)
                if accents:
                    force *= accents[int(start % BAR * 2) % len(accents)]
                velocity = 127 * self.dynamic(start) * force * (1 + 0.04 * self.rng.uniform(-1, 1))
                part["notes"].append((start, length * hold, midi, max(8, min(127, round(velocity)))))
        return add

    def swell(self, part):
        """The volume curve of a part that breathes: (tick, share of its volume)."""
        offset = BAR * EIGHTH - part["early"]
        points = {0: 0.9}
        if part["breath"] == "line":
            for start, length, _, _ in part["notes"]:
                at, long = offset + start * EIGHTH, length * EIGHTH
                if length >= 4:
                    points.update({at: 0.84, at + long * 0.45: 1.0, at + long * 0.95: 0.8})
                else:
                    points.update({at: 0.93, at + long * 0.95: 0.93})
        else:
            half = part["breath"] * BAR * EIGHTH / 2
            for i in range(int(self.song.bars / part["breath"]) * 2 + 1):
                points[offset + i * half] = 0.82 if i % 2 == 0 else 1.0
        return sorted((round(at), share) for at, share in points.items())

    def finish(self):
        bar_ticks = BAR * EIGHTH
        for part in self.parts:
            if part["breath"]:
                part["track"].swell = self.swell(part)
            for index, name in enumerate(self.sections):
                first, last = index * 8 * BAR, (index + 1) * 8 * BAR
                notes = []
                for start, length, midi, velocity in part["notes"]:
                    if first <= start < last:
                        human = self.rng.uniform(0, 1.6) * part["loose"]
                        notes.append((max(0, round((start - first) * EIGHTH + human)), max(6, round(length * EIGHTH)), midi, velocity))
                if notes:
                    # The project has one empty bar in front, so players can start before the beat.
                    part["track"].clips.append((bar_ticks * (1 + index * 8) - part["early"], name, notes))
        return self.song


LEVELS = {}  # program: level in dB at full velocity; make_music.py fills it from build_orchestra.py's report


class Harmony:
    """A chord to a bar; in some bars the harmony turns with the tune on the third beat."""

    def __init__(self, bars, turns):
        self.bars = bars
        self.turns = {bar - 1: Chord(text) for bar, text in turns.items()}
        self.spans = []  # (bar, start in eighths, length, chord)
        for bar, chord in enumerate(bars):
            if bar in self.turns:
                self.spans += [(bar, bar * BAR, 4, chord), (bar, bar * BAR + 4, 2, self.turns[bar])]
            else:
                self.spans.append((bar, bar * BAR, BAR, chord))
        self.flat = [chord for _, _, _, chord in self.spans]

    def index(self, at):
        return next(i for i, (_, start, length, _) in enumerate(self.spans) if start <= at < start + length)

    def at(self, at):
        return self.flat[self.index(at)]


def every_bar(progression, first, last):
    return ((bar, progression[bar]) for bar in range(first - 1, last))


# ---- The fight ----

FIGHT_SECTIONS = ["Threshold", "Blade", "Answer", "Stairs", "Crypt", "Rising", "Cathedral", "Circle", "Return of the Blade", "Homeward"]
FIGHT_CHORDS = chords(
    "Dm Dm Dm Dm Bb Bb Gm A "
    "Dm Dm Bb Bb Gm Gm/Eb Asus A7 "
    "Dm F/C Bb Eb Gm Dm/A A7 Dm "
    "Dm A/C# Cm G/B Bb F/A Gm6 A7 "
    "Dm Dm F#m F#m Bbm Bbm A A7 "
    "Gm Gm Ab Ab Bb Cm D D7 "
    "Gm Gm Eb Eb Cm Cm/Ab Dsus D7 "
    "Gm Cm F Bb Eb Em7b5 A7 A7 "
    "Dm F/C Bb Eb Gm Dm/A A7 Dm "
    "Bb C Dm Dm Bb Gm6 Asus A7")
FIGHT_TURNS = {3: "Bb/D", 6: "Eb/Bb", 9: "Bb/D", 11: "C/Bb", 13: "Eb/G", 17: "Bb/D", 21: "Eb/G", 41: "Eb/G", 46: "Ab/C", 49: "Eb/G", 51: "F/Eb",
               53: "Ab/C", 65: "Bb/D", 69: "Eb/G", 75: "Bb/D", 77: "Cm/Bb"}
FIGHT_LEVELS = [(0.96, 0.92), (0.88, 0.90), (0.90, 0.93), (0.91, 0.86), (0.76, 0.76), (0.78, 0.96), (0.97, 0.97), (0.92, 0.97), (0.98, 0.98), (0.94, 0.92)]

HORN_CALL = "r:6 | r:6 | D4:3 A3:1 Bb3:2 | A3:6 | r:6 | F4:3 D4:1 Eb4:2 | D4:6 | C#4:6"
BLADE = "D4:3 A3:1 Bb3:2 | A3:6 | F4:3 D4:1 E4:2 | D4:6 | G4:3 F4:1 Eb4:2 | D4:4 Bb3:2 | A3:2 D4:4 | C#4:6"
ANSWER = "D5:3 A4:1 Bb4:2 | A4:2 F5:4 | F5:3 E5:1 D5:2 | G5:6 | G5:2 F5:2 Eb5:2 | D5:4 A4:2 | C#5:4 E5:2 | D5:6"
ANSWER_LOW = "F4:6 | A4:6 | D4:4 F4:2 | G4:4 Bb4:2 | Bb4:4 G4:2 | A4:4 F4:2 | E4:4 G4:2 | F4:6"
STAIRS = "F5:6 | E5:4 A4:2 | Eb5:6 | D5:4 G4:2 | D5:4 F5:2 | C5:4 F5:2 | Bb4:4 E5:2 | A4:2 C#5:2 E5:2"
STAIRS_LOW = "A3:3 D4:1 F4:2 | E4:6 | G3:3 C4:1 Eb4:2 | D4:6 | F3:3 Bb3:1 D4:2 | C4:6 | E4:4 D4:2 | C#4:6"
CRYPT = "A5:6 | F5:4 D5:2 | C#5:6 | F#5:4 A5:2 | Bb5:6 | Db6:4 Bb5:2 | A5:6 | G5:4 E5:2"
RISING = "G4:3 D4:1 Eb4:2 | D4:6 | Ab4:3 Eb4:1 F4:2 | Eb4:6 | Bb4:3 F4:1 G4:2 | C5:3 G4:1 Ab4:2 | A4:2 D5:2 F#5:2 | A5:4 C6:2"
CATHEDRAL = "G5:3 D5:1 Eb5:2 | D5:6 | Bb5:3 G5:1 A5:2 | G5:6 | C6:3 Bb5:1 Ab5:2 | G5:4 Eb5:2 | D5:2 G5:4 | F#5:4 A5:2"
CIRCLE = "D5:2 G5:2 Bb5:2 | Eb5:6 | C5:2 F5:2 A5:2 | D5:6 | Bb4:2 Eb5:2 G5:2 | E5:6 | A4:2 C#5:2 E5:2 | G5:6"
CIRCLE_ANSWER = "Bb3:6 | G3:2 C4:2 Eb4:2 | A3:6 | F3:2 Bb3:2 D4:2 | G3:6 | D3:2 G3:2 Bb3:2 | C#4:6 | E3:2 A3:2 C#4:2"
RETURN_LOW = "D3:2 F3:2 Bb3:2 | C4:3 Bb3:1 A3:2 | Bb3:2 D4:2 F4:2 | G4:4 Eb4:2 | D4:3 C4:1 Bb3:2 | A3:4 F3:2 | E3:2 G3:2 C#4:2 | D4:6"
HOMEWARD = "F5:4 D5:2 | G5:4 E5:2 | A5:4 Bb5:2 | A5:2 F5:2 D5:2 | D5:3 Bb4:1 C5:2 | E5:4 D5:2 | D5:6 | C#5:6"
FURY = " | ".join((
    "A4:4 A4:2 | A4:6 | A4:4 Bb4:2 | A4:6 | F4:4 F4:2 | Bb4:6 | Bb4:4 G4:2 | A4:6",
    "F5:6 | F5:4 D5:2 | D5:6 | F5:6 | G5:4 Eb5:2 | G5:6 | E5:4 D5:2 | E5:6",
    "F5:6 | C5:6 | F5:4 D5:2 | G5:6 | D5:4 Eb5:2 | F5:6 | E5:4 C#5:2 | D5:6",
    "A4:6 | A4:4 C#5:2 | G4:6 | G4:4 B4:2 | Bb4:6 | A4:4 C5:2 | D5:6 | C#5:4 E5:2",
    "D5:6 | D5:4 A4:2 | C#5:6 | C#5:4 F#5:2 | F5:6 | F5:4 Db5:2 | E5:6 | E5:4 C#5:2",
    "D5:4 Eb5:2 | D5:4 G5:2 | Eb5:6 | Eb5:4 C5:2 | F5:6 | Eb5:6 | F#5:6 | F#5:4 D5:2",
    "D5:4 G5:2 | G5:6 | G5:4 Eb5:2 | Bb4:6 | Eb5:6 | C5:4 Eb5:2 | G5:6 | F#5:6",
    "G5:6 | G5:4 Eb5:2 | F5:6 | F5:4 D5:2 | G5:6 | G5:4 D5:2 | E5:6 | E5:4 C#5:2",
    "F5:6 | F5:4 A4:2 | D5:4 F5:2 | Eb5:6 | D5:4 Eb5:2 | F5:6 | E5:6 | F5:6",
    "D5:6 | E5:6 | F5:6 | D5:4 F5:2 | F5:6 | G5:4 E5:2 | E5:6 | E5:6"))


def gallop(chord, bar, figure, low=36, upper=None):
    """A bar for the low strings: the motif in eighths (root, root, fifth, root, the note above, fifth)."""
    root = at_or_above(chord.bass, low)
    fifth = root + (chord.fifth - chord.bass) % 12
    above = fifth + (1 if (fifth + 1) % 12 in SCALE else 2)
    tones = {"r": root, "R": root + 12, "5": fifth, "n": above, "3": root + (chord.third - chord.bass) % 12}
    return [(bar * BAR + i, 0.8, tones[c]) for i, c in enumerate(figure) if c != "."]


SCALE = {2, 4, 5, 7, 9, 10, 0, 1}  # D minor with both sevenths
ACCENTS_33 = [1.0, 1, 0.72, 1, 0.8, 1, 0.95, 1, 0.72, 1, 0.8, 1]
ACCENTS_ON = [1.0, 1, 0.75, 1, 0.9, 1, 0.75, 1, 0.9, 1, 0.75, 1]


def fight():
    song = Song(138, 3, 80, 4, NOTES_FIGHT)
    song.channels = [
        ("Strings", 1, [eq(low_cut=34, peaks=[(300, -1.5, 1.2)], high_shelf=(7500, -1.5))], {0: 1, 6: 0.30}),
        ("Brass", 1, [eq(low_cut=34, peaks=[(420, -1.5, 1.0)])], {0: 1, 6: 0.34}),
        ("Choir", 1, [eq(low_cut=95, high_shelf=(6000, -3))], {0: 1, 6: 0.55}),
        ("Drums", 1, [eq(low_cut=28, peaks=[(260, -2, 1.2)])], {0: 1, 6: 0.22}),
        ("Harp, bells and organ", 1, [eq(low_cut=32)], {0: 1, 6: 0.42}),
        ("Stone hall", 1, [eq(low_cut=170), hall(0.87, 7200)], {0: 1}),
    ]
    h = Harmony(FIGHT_CHORDS, FIGHT_TURNS)
    p = Piece(song, FIGHT_LEVELS, FIGHT_SECTIONS, h, 1138)
    c = FIGHT_CHORDS

    # ---- Base ----
    cellos = p.part("Base", "Cellos, gallop", "Strings", CELLOS_SHORT, -23, 22, 1, 0.012)
    basses = p.part("Base", "Basses, gallop", "Strings", BASSES_SHORT, -22.5, 34, 1, 0.018)
    deep = p.part("Base", "Basses, held", "Strings", BASSES, -29, 34, 1, 0.05)
    figures = {0: ["rr5rn5", "rr5rn5"], 1: ["rr5rn5", "r5R5n5"], 2: ["rr5rn5", "r5R5n5"], 3: ["r5R5r5", "rr5rR5"], 4: ["r..5..", "r....."],
               5: ["rrrrrr", "rr5rn5"], 6: ["rr5rR5", "r5R5n5"], 7: ["r5R5n5", "r5R5n5"], 8: ["rr5rR5", "r5R5n5"], 9: ["rr5rn5", "r5R5n5"]}
    for bar, chord in every_bar(c, 1, 80):
        section = bar // 8
        cellos(gallop(chord, bar, figures[section][bar % 2]), 0.95 if section != 4 else 1.0, accents=ACCENTS_33 if section in (0, 1, 2, 9) else ACCENTS_ON)
        low = at_or_above(chord.bass, 28)
        beats = [(0, 1.0)] if section == 4 else [(0, 1.0), (3, 0.85), (5, 0.7)] if bar % 2 == 0 else [(0, 1.0), (2, 0.8), (4, 0.85)]
        basses([(bar * BAR + b, 0.9, low, a) for b, a in beats])
        if section not in (0,):
            deep([(bar * BAR, BAR, low)], 0.85)

    violas = p.part("Base", "Violas, pulse", "Strings", VIOLAS_SHORT, -25.5, 10, 1, 0.012)
    seconds = p.part("Base", "Second violins, pulse", "Strings", VIOLINS_SHORT, -26.5, -22, 1, 0.022)
    inner = voicings(h.flat, 52, 69, 2, 9)
    upper = voicings(h.flat, 62, 79, 2, 9)
    pulse = {0: (3, 5), 1: (1, 2, 4, 5), 2: (1, 2, 4, 5), 3: (0, 2, 3, 5), 4: (), 5: (0, 1, 2, 3, 4, 5), 6: (0, 1, 3, 4), 7: (1, 2, 4, 5), 8: (0, 1, 3, 4), 9: (1, 2, 4, 5)}
    for bar, chord in every_bar(c, 1, 80):
        section = bar // 8
        hits = pulse[section]
        violas([(bar * BAR + b, 0.7, n) for b in hits for n in inner[h.index(bar * BAR + b)]], 0.82, accents=ACCENTS_ON)
        if section in (2, 3, 5, 6, 7, 8, 9):
            seconds([(bar * BAR + b, 0.7, n) for b in hits for n in upper[h.index(bar * BAR + b)]], 0.76, accents=ACCENTS_ON)

    pads = p.part("Base", "Violas, held", "Strings", VIOLAS, -27, 12, 1, 0.055, breath=2)
    pad_voices = voicings(h.flat, 50, 67, 3, 14)
    for i, (bar, at, length, _) in enumerate(h.spans):
        if bar // 8 in (1, 2, 3, 6, 7, 8, 9):
            pads([(at, length, n) for n in pad_voices[i]], 0.78)
    shiver_low = p.part("Base", "Violas, tremolo", "Strings", VIOLAS_TREM, -28.5, 14, 1, 0.05, breath=2)
    shiver = p.part("Base", "Violins, tremolo", "Strings", VIOLINS_TREM, -29, -18, 1, 0.05, breath=2)
    shiver_voices = voicings(h.flat, 60, 77, 3, 14)
    for i, (bar, at, length, _) in enumerate(h.spans):
        if bar // 8 in (0, 4, 5) or bar in (78, 79):
            shiver_low([(at, length, n) for n in pad_voices[i]], 0.95)
            shiver([(at, length, n) for n in shiver_voices[i]], 0.95)

    horns = p.part("Base", "Horns", "Brass", HORNS, -21.5, -26, 2, 0.055, breath="line")
    horns(melody(HORN_CALL, 0), 0.82)
    horns(melody(BLADE, 8), 1.0)
    horns(melody(RISING.split("|")[0] + "|" + "|".join(RISING.split("|")[1:6]), 40), 0.95)
    horns([(s, l, m - 12) for s, l, m in melody(CATHEDRAL, 48)], 1.0)
    horns([(s, l, m - 12) for s, l, m in melody(ANSWER, 64)], 1.0)
    horns([(s, l, m) for s, l, m in melody("Bb3:6 | C4:6 | D4:3 A3:1 Bb3:2 | A3:6 | F4:3 D4:1 Eb4:2 | D4:6 | D4:6 | C#4:6", 72)], 0.88)
    celli = p.part("Base", "Cellos, singing", "Strings", CELLOS, -21.5, 20, 1, 0.055, breath="line")
    celli(melody(BLADE, 8), 0.95)
    celli(melody(ANSWER_LOW, 16), 0.85)
    celli(melody(STAIRS_LOW, 24), 0.95)
    celli(melody("A3:6 | A3:6 | C#4:6 | C#4:6 | Db4:6 | Db4:6 | C#4:6 | C#4:6", 32), 0.85)
    celli([(s, l, m - 12) for s, l, m in melody("|".join(RISING.split("|")[:6]), 40)], 0.95)
    celli([(s, l, m) for s, l, m in melody("G3:6 | Bb3:4 G3:2 | G3:4 A3:2 | Eb4:6 | Eb4:4 C4:2 | C4:6 | D4:4 A3:2 | C4:4 A3:2", 48)], 0.95)
    celli(melody(CIRCLE_ANSWER, 56), 1.0)
    celli(melody(RETURN_LOW, 64), 0.95)
    celli(melody("D4:6 | E4:6 | F4:6 | D4:6 | F3:6 | G3:6 | A3:6 | A3:6", 72), 0.85)

    firsts = p.part("Base", "First violins", "Strings", VIOLINS, -20, -30, 1, 0.06, breath="line")
    bite = p.part("Base", "First violins, bite", "Strings", VIOLINS_SHORT, -27, -30, 1, 0.022)
    for text, bar, touch in ((ANSWER, 16, 0.98), (STAIRS, 24, 1.0), (CATHEDRAL, 48, 1.0), (CIRCLE, 56, 1.0), (ANSWER, 64, 1.0), (HOMEWARD, 72, 0.95)):
        firsts(melody(text, bar), touch)
        bite([(s, 0.8, m) for s, l, m in melody(text, bar)], 0.9 * touch)
    firsts(melody("|".join(RISING.split("|")[6:]), 46), 1.0)
    alto = p.part("Base", "Violas, singing", "Strings", VIOLAS, -24, 8, 1, 0.055, breath="line")
    alto([(s, l, m - 12) for s, l, m in melody(ANSWER, 16) + melody(STAIRS, 24) + melody(CATHEDRAL, 48) + melody(ANSWER, 64)], 0.9)

    solo = p.part("Base", "Solo violin", "Strings", SOLO_VIOLIN, -18.5, -12, 1, 0.05, breath="line")
    solo(melody(CRYPT, 32), 1.25)
    harp = p.part("Base", "Harp", "Strings", HARP, -19, -36, 5, 0.0)
    harp_voices = voicings(h.flat, 57, 81, 4, 19)
    for bar, chord in every_bar(c, 33, 48):
        low = at_or_above(chord.bass, 38)
        order = (0, 0, 1, 2, 3, 2) if bar < 40 else (0, 0, 1, 2, 1, 3)
        run = [low] + [harp_voices[h.index(bar * BAR + i)][order[i]] for i in range(1, 6)]
        harp([(bar * BAR + i, 3 if i < 4 else 2, n) for i, n in enumerate(run)], 1.2)

    timpani = p.part("Base", "Timpani", "Percussion", TIMPANI, -19.5, 6, 4)
    roll = p.part("Base", "Timpani, roll", "Percussion", TIMPANI_ROLL, -19.5, 6, 4)
    drum = p.part("Base", "Bass drum", "Percussion", DRUMS, -19, 0, 4)
    for bar, chord in every_bar(c, 1, 80):
        section = bar // 8
        low = at_or_above(chord.bass, 41)
        fifth = at_or_above(chord.fifth, 41)
        if section == 4:
            if bar % 4 == 0:
                drum([(bar * BAR, 4, BASS_DRUM)], 0.75)
            continue
        timpani([(bar * BAR, 2, low)], 0.9 if bar % 2 == 0 else 0.72)
        if bar % 4 == 3:
            timpani([(bar * BAR + 3, 1, low, 0.7), (bar * BAR + 4, 1, fifth, 0.75), (bar * BAR + 5, 1, low, 0.85)])
        if bar % 8 == 0:
            drum([(bar * BAR, 5, BASS_DRUM)], 1.05)
        elif bar % 2 == 0 and section in (5, 6, 7, 8):
            drum([(bar * BAR, 4, BASS_DRUM)], 0.85)
    roll([(46 * BAR, 12, 50)], 1.0)
    roll([(78 * BAR, 12, 45)], 0.9)
    metal = p.part("Base", "Cymbals", "Percussion", DRUMS, -23, 12, 4)
    metal([(48 * BAR, 6, CRASH), (64 * BAR, 6, CRASH), (0, 6, CYMBAL, 0.9), (16 * BAR, 6, CYMBAL, 0.8)], 1.0)
    stab = p.part("Base", "Horns, short", "Brass", HORNS_SHORT, -23, -20, 2, 0.01)
    for bar in (0, 8, 24, 40, 48, 64):
        stab([(bar * BAR, 1.5, n - 0) for n in voicings([c[bar]], 50, 66, 3)[0]], 0.95)

    # ---- Boss: weight ----
    low_voices = voicings(h.flat, 41, 58, 2, 12)
    trombones = p.part("Boss", "Trombones", "Brass", TROMBONES, -21, 24, 2, 0.06)
    slam = p.part("Boss", "Trombones, short", "Brass", TROMBONES_SHORT, -21, 24, 2, 0.02)
    tuba = p.part("Boss", "Tuba", "Brass", TUBA, -21, 30, 2, 0.06)
    organ = p.part("Boss", "Organ", "Brass", ORGAN, -25, 0, 5, 0.075, breath=4)
    organ_voices = voicings(h.flat, 53, 72, 3, 14)
    tenors = p.part("Boss", "Tenors", "Choir", OH + 2, -21.5, 14, 3, 0.09, breath=2)
    monks = p.part("Boss", "Basses of the choir", "Choir", OH + 3, -20.5, 26, 3, 0.09, breath=2)
    men = voicings(h.flat, 48, 65, 2, 9)
    for bar, chord in every_bar(c, 1, 80):
        at = bar * BAR
        root = at_or_above(chord.bass, 36)
        turn = h.at(at + 4)
        if bar % 2 == 0:
            # The low brass strikes twice, then leans: on the flat second while nothing holds the root
            # under it (Threshold), otherwise on the nearest note of the chord above.
            lean = root + 1 if bar < 4 else min(n for n in range(root + 2, root + 13) if n % 12 in turn.tones)
            line = [(at, 3, root), (at + 3, 1, root), (at + 4, 2, lean)]
        else:
            fifth = next(n for n in (root + 7, root - 5) if n >= 34) if chord.fifth == (root + 7) % 12 else root
            line = [(at, 4, root), (at + 4, 2, fifth if fifth % 12 in turn.tones else root)]
        trombones([(s, l, m + 12 if m < 41 else m) for s, l, m in line], 0.95, hold=0.97)
        tuba([(s, l, m if m >= 34 else m + 12) for s, l, m in line], 0.95, hold=0.95)
        slam([(at + b, 1, n, a) for b, a in ((0, 1.0), (3, 0.8)) for n in low_voices[h.index(at + b)]], 0.9)
    for i, (bar, at, length, chord) in enumerate(h.spans):
        organ([(at, length, n) for n in organ_voices[i]], 0.9)
        if at % BAR == 0:
            organ([(at, BAR, at_or_above(chord.bass, 36))], 0.9)
        chant = [(0, 3), (3, 3)] if length == BAR and bar % 2 == 0 else [(0, length)]
        for start, long in chant:
            tenors([(at + start, long, men[i][1])], 0.95)
            monks([(at + start, long, men[i][0])], 0.95)
    war = p.part("Boss", "War drums", "Percussion", DRUMS, -16.5, -8, 4, 0.012)
    for bar in range(80):
        at = bar * BAR
        pattern = [(0, WAR_DRUM, 1.0), (3, THUD, 0.8), (4, THUD, 0.65), (5, WAR_DRUM, 0.8)] if bar % 2 == 0 else [(0, WAR_DRUM, 0.95), (2, THUD, 0.75), (4, WAR_DRUM, 0.8)]
        if bar % 8 == 7:
            pattern += [(3, TENOR_LOW, 0.7), (3.5, TENOR_LOW, 0.6), (4.5, TENOR_LOW, 0.75), (5, TENOR_LOW, 0.8), (5.5, TENOR_LOW, 0.9)]
        war([(at + b, 3, key, a) for b, key, a in pattern], 1.0)
    gong = p.part("Boss", "Gong", "Percussion", DRUMS, -21.5, 0, 4)
    gong([(bar * BAR, 12, GONG) for bar in (0, 16, 32, 48, 64)], 0.95)
    boss_roll = p.part("Boss", "Timpani, roll", "Percussion", TIMPANI_ROLL, -19.5, 6, 4)
    boss_roll([(bar * BAR, 6, at_or_above(c[bar].bass, 42)) for bar in (7, 15, 23, 31, 39, 55, 63, 71)], 0.95)

    # ---- Rage: fury ----
    # The sopranos follow a line of their own above the tune's gaps; the others fill the chord under it.
    line = melody(FURY)
    sopranos = p.part("Rage", "Sopranos", "Choir", AH + 0, -19, -22, 3, 0.075, breath="line")
    altos = p.part("Rage", "Altos", "Choir", AH + 1, -20.5, -8, 3, 0.075, breath=2)
    rage_men = p.part("Rage", "Tenors", "Choir", AH + 2, -21.5, 12, 3, 0.075, breath=2)
    rage_low = p.part("Rage", "Basses of the choir", "Choir", AH + 3, -22, 24, 3, 0.075, breath=2)
    sopranos(line, 1.0)
    tops = [next(m for s, l, m in line if s <= at < s + l) for _, at, _, _ in h.spans]
    choir = voicings(h.flat, 48, 72, 3, 19, [t - 5 for t in tops])
    for i, (bar, at, length, chord) in enumerate(h.spans):
        for part, n in zip((rage_low, rage_men, altos), choir[i]):
            low, high = {id(rage_low): (46, 64), id(rage_men): (48, 67), id(altos): (57, 76)}[id(part)]
            while n < low:
                n += 12
            while n > high:
                n -= 12
            part([(at, 4, n), (at + 4, 2, n)] if bar % 2 and length == BAR else [(at, length, n)], 0.92)
    race = p.part("Rage", "Violins, racing", "Strings", VIOLINS_SHORT, -19.5, -26, 1, 0.022)
    race_voices = voicings(h.flat, 69, 86, 3, 14)
    for bar, chord in every_bar(c, 1, 80):
        order = (0, 1, 2, 1) * 3 if bar % 2 == 0 else (2, 1, 0, 1) * 3
        race([(bar * BAR + i * 0.5, 0.45, race_voices[h.index(bar * BAR + i * 0.5)][n]) for i, n in enumerate(order)], 0.86, accents=[1.0, 0.7, 0.8, 0.7] * 3)
    trumpets = p.part("Rage", "Trumpets", "Brass", TRUMPETS, -22.5, 16, 2, 0.03, breath="line")
    for text, bar in ((BLADE, 8), (CATHEDRAL, 48)):
        trumpets([(s, l, m + (12 if bar == 8 else -12)) for s, l, m in melody(text, bar)], 0.95)
    trumpets([(s, l, m) for s, l, m in melody(ANSWER, 64)], 0.98)
    trumpets(melody("r:6 | r:6 | r:6 | A4:2 D5:2 F5:2", 0) + melody("r:4 A4:2 | D5:6", 22) + melody("r:4 D5:2 | F#5:6", 46), 0.9)
    tongue = p.part("Rage", "Trumpets, short", "Brass", TRUMPETS_SHORT, -23.5, 16, 2, 0.01)
    fanfare = voicings(h.flat, 60, 77, 2, 9)
    for bar, chord in every_bar(c, 1, 80):
        if bar // 8 in (0, 2, 3, 5, 7, 9):
            beats = [(0, 1.0), (1, 0.7), (1.5, 0.7), (2, 0.85), (4, 0.85)] if bar % 2 == 0 else [(0, 0.95), (3, 0.85)]
            tongue([(bar * BAR + b, 0.6, n, a) for b, a in beats for n in fanfare[h.index(bar * BAR + b)]], 0.85)
    stabs = p.part("Rage", "Horns, short", "Brass", HORNS_SHORT, -22, -24, 2, 0.01)
    stab_voices = voicings(h.flat, 50, 67, 3, 14)
    for bar, chord in every_bar(c, 1, 80):
        beats = [(0, 1.0), (3, 0.85)] if bar % 2 == 0 else [(0, 0.95), (2, 0.8), (4, 0.85)]
        stabs([(bar * BAR + b, 0.8, n, a) for b, a in beats for n in stab_voices[h.index(bar * BAR + b)]], 0.88)
    bells = p.part("Rage", "Tubular bells", "Percussion", BELLS, -18.5, -14, 5)
    for bar, chord in every_bar(c, 1, 80):
        if bar % 2 == 0:
            tone = at_or_above(chord.fifth if bar % 4 and bar not in h.turns else chord.root, 60)
            bells([(bar * BAR, 10, tone if tone <= 77 else tone - 12)], 0.95 if bar % 8 == 0 else 0.8)
    rush = p.part("Rage", "Tenor drums", "Percussion", DRUMS, -20.5, 10, 4)
    for bar in range(80):
        hits = [(0, TENOR_LOW, 1.0), (1, TENOR_HIGH, 0.6), (1.5, TENOR_HIGH, 0.65), (2, TENOR_LOW, 0.8), (3, TENOR_LOW, 0.95), (4, TENOR_HIGH, 0.7), (4.5, TENOR_HIGH, 0.7), (5, TENOR_LOW, 0.85)]
        if bar % 4 == 3:
            hits = [(i * 0.5, TENOR_LOW if i % 3 else TENOR_HIGH, 0.6 + 0.035 * i) for i in range(12)]
        rush([(bar * BAR + b, 1, key, a) for b, key, a in hits], 0.95)
    clash = p.part("Rage", "Clash cymbals", "Percussion", DRUMS, -22.5, 12, 4)
    clash([(bar * BAR, 6, CRASH, 1.0 if bar % 16 == 0 else 0.8) for bar in range(0, 80, 8)], 1.0)
    return p


# ---- The menu theme ----

MENU_SECTIONS = ["Lone blade", "Answer", "Light through dust", "Down the stairs"]
MENU_CHORDS = chords("Dm Dm Bb F/A Gm Gm/Eb Asus A7 "
                     "Dm F/C Bb Eb Gm Dm/A A7 Dm "
                     "F C/E Dm Am/C Bb F/A Gm A "
                     "Dm A/C# Cm G/B Bb Gm6 Asus A7")
MENU_TURNS = {1: "Bb/D", 3: "C/Bb", 5: "Eb/G", 9: "Bb/D", 13: "Eb/G", 16: "Bb/D"}
MENU_LEVELS = [(0.62, 0.66), (0.70, 0.78), (0.78, 0.86), (0.78, 0.62)]
MENU_SOLO = ("D5:3 A4:1 Bb4:2 | A4:6 | F5:3 D5:1 E5:2 | C5:6 | G5:3 F5:1 Eb5:2 | D5:4 Bb4:2 | D5:6 | C#5:6",
             "F5:6 | E5:4 A4:2 | Eb5:6 | D5:4 G4:2 | D5:4 F5:2 | E5:4 D5:2 | D5:6 | C#5:6")
MENU_LIGHT = "C5:4 A4:2 | G4:4 C5:2 | D5:6 | E5:4 C5:2 | D5:4 F5:2 | C5:6 | Bb4:4 D5:2 | C#5:6"
MENU_CELLO = ("r:6 | r:6 | D3:6 | C3:4 F3:2 | Bb3:6 | G3:6 | A3:6 | E3:6",
              "F3:4 Bb3:2 | C4:6 | D4:4 Bb3:2 | G3:6 | Bb3:4 Eb4:2 | F4:4 D4:2 | E4:4 C#4:2 | D4:6",
              "A3:6 | G3:4 E3:2 | F3:4 A3:2 | C4:6 | F3:4 Bb3:2 | A3:6 | G3:4 Bb3:2 | E3:6",
              "A3:6 | A3:6 | G3:6 | G3:6 | F3:6 | G3:6 | A3:4 D3:2 | E3:6")


def menu():
    song = Song(60, 3, 32, 3, NOTES_MENU)
    song.channels = [
        ("Strings", 1, [eq(low_cut=34, high_shelf=(7000, -2))], {0: 1, 5: 0.48}),
        ("Horns", 1, [eq(low_cut=60)], {0: 1, 5: 0.55}),
        ("Choir", 1, [eq(low_cut=110, high_shelf=(6000, -4))], {0: 0.9, 5: 0.80}),
        ("Harp, bells, organ and drums", 1, [eq(low_cut=30)], {0: 1, 5: 0.50}),
        ("Stone hall", 1, [eq(low_cut=150), hall(0.91, 6200)], {0: 1}),
    ]
    h = Harmony(MENU_CHORDS, MENU_TURNS)
    p = Piece(song, MENU_LEVELS, MENU_SECTIONS, h, 60)
    c = MENU_CHORDS
    harp = p.part("Menu", "Harp", "Strings", HARP, -17, -24, 4, 0.0, loose=1.5)
    voices = voicings(h.flat, 57, 79, 3, 16)
    for bar, chord in every_bar(c, 1, 32):
        low = at_or_above(chord.bass, 38)
        order = (0, 0, 1, 2, 1, 0) if bar % 2 == 0 else (0, 0, 1, 2, 3, 2)
        run = [low] + [(voices[h.index(bar * BAR + i)] + [voices[h.index(bar * BAR + i)][0] + 12])[order[i]] for i in range(1, 6)]
        turn = 4 if bar in h.turns else BAR
        harp([(bar * BAR + i, turn - i if i < turn else BAR - i, n, a) for i, (n, a) in enumerate(zip(run, (1.1, 0.8, 0.85, 1.0, 0.85, 0.8)))], 1.0)
    solo = p.part("Menu", "Solo violin", "Strings", SOLO_VIOLIN, -15.5, -10, 1, 0.075, breath="line")
    solo(melody(MENU_SOLO[0], 0), 1.15)
    solo(melody(MENU_SOLO[1], 24), 1.12)
    cellos = p.part("Menu", "Cellos", "Strings", CELLOS, -19, 20, 1, 0.075, breath="line")
    for index, text in enumerate(MENU_CELLO):
        cellos(melody(text, 8 * index), 0.98)
    basses = p.part("Menu", "Basses", "Strings", BASSES, -27, 30, 1, 0.05, breath=2)
    pads = p.part("Menu", "Violas, held", "Strings", VIOLAS, -25, 12, 1, 0.07, breath=2)
    pad_voices = voicings(h.flat, 50, 67, 2, 12)
    violins = p.part("Menu", "Violins", "Strings", VIOLINS, -17, -26, 1, 0.075, breath="line")
    violins(melody(ANSWER, 8), 0.98)
    light = p.part("Menu", "Violins, distant", "Strings", VIOLINS_TREM, -31, -20, 1, 0.05, breath=2)
    high_voices = voicings(h.flat, 64, 80, 2, 12)
    for bar, chord in every_bar(c, 1, 32):
        basses([(bar * BAR, BAR, at_or_above(chord.bass, 31))], 0.95 if bar >= 2 else 0.8)
    for i, (bar, at, length, _) in enumerate(h.spans):
        if bar >= 4:
            pads([(at, length, n) for n in pad_voices[i]], 0.92)
        if 16 <= bar < 24 or bar >= 28:
            light([(at, length, n) for n in high_voices[i]], 1.0)
    choir_voices = voicings(h.flat, 46, 72, 4, 24)
    names = (("Basses of the choir", OO + 3, 24, 46, 64), ("Tenors", OO + 2, 12, 48, 67), ("Altos", OO + 1, -10, 57, 76), ("Sopranos", OO + 0, -22, 60, 79))
    for index, (name, program, pan, low, high) in enumerate(names):
        part = p.part("Menu", name, "Choir", program, (-22, -23, -23, -19.5)[index], pan, 3, 0.06, breath="line" if index == 3 else 2)
        for i, (bar, at, length, _) in enumerate(h.spans):
            if bar < 8 or index == 3 and 16 <= bar < 24:
                continue
            n = choir_voices[i][index]
            while n < low:
                n += 12
            while n > high:
                n -= 12
            part([(at, length, n)], 0.95)
        if index == 3:
            part(melody(MENU_LIGHT, 16), 1.1)
    horns = p.part("Menu", "Horns", "Brass", HORNS, -23, -22, 2, 0.04, breath="line")
    horns(melody("F4:6 | E4:6 | D4:6 | C4:6 | D4:3 Bb3:1 C4:2 | A3:6 | D4:4 Bb3:2 | A3:6", 16), 0.9)
    horns(melody("D4:3 A3:1 Bb3:2", 15), 0.85)
    organ = p.part("Menu", "Organ, soft", "Brass", ORGAN_SOFT, -29, 0, 4, 0.05, breath=4)
    organ_voices = voicings(h.flat, 50, 69, 3, 16)
    for i, (bar, at, length, chord) in enumerate(h.spans):
        if bar >= 8:
            organ([(at, length, n) for n in organ_voices[i]] + ([(at, BAR, at_or_above(chord.bass, 36))] if at % BAR == 0 else []), 1.0)
    bells = p.part("Menu", "Tubular bells", "Percussion", BELLS, -24, 16, 4)
    bells([(0, 12, 62), (8 * BAR, 12, 74), (16 * BAR, 12, 65), (24 * BAR, 12, 62), (30 * BAR, 12, 69)], 0.95)
    drums = p.part("Menu", "Drums, far away", "Percussion", DRUMS, -23, 0, 4)
    drums([(bar * BAR, 6, BASS_DRUM) for bar in range(0, 32, 4)] + [(bar * BAR + 5, 4, BASS_DRUM, 0.75) for bar in range(3, 32, 4)], 0.95)
    drums([(b * BAR, 6, GONG, 0.8) for b in (16,)], 0.9)
    return p


ABOUT = ("<b>GUN &amp; PARRY</b><br>&copy; 2026-2027 Cinqic. All rights reserved.<br><br>"
         "Written by Tools/audio/score.py. Change it here by ear, or there and run Tools/audio/make_music.py: that writes this project again, so save your own version under a new name.<br><br>"
         "Players: VSCO 2 Community Edition and VCSL by Versilian Studios (CC0); choir: epic-choir by thepok, derived from VocalSet (CC BY 4.0).<br><br>"
         "Bar 1 is empty: players start a hair before the beat, so they are heard on it. The loop marks show what repeats.<br>")
NOTES_FIGHT = ABOUT + "<br>Base always plays. Boss and Rage are extra layers: mute their tracks to hear what the game plays without them. For the game each layer is rendered alone.<br>"
NOTES_MENU = ABOUT
