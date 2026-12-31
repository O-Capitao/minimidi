#!/usr/bin/env python3
"""Original gothic MiniMIDI score; regenerate YAML/MIDI with Python's stdlib.

Run from any directory. Only gothic_test.yaml and this score's named MIDI inputs
are replaced. No external music, MIDI, libraries, or previous score are required.
"""

import json
from pathlib import Path
import re
import struct


ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "gothic_test"
PPQN = 960
STEP = PPQN // 4
WRITTEN = {}


def note(text):
    letter, accidental, octave = re.fullmatch(r"([A-G])([#b]?)(-?\d+)", text).groups()
    return (int(octave) + 1) * 12 + "C D EF G A B".index(letter) + {
        "": 0, "#": 1, "b": -1
    }[accidental]


def primitive(kind, amplitude, harmonic=1, phase=0, **shape):
    return dict(type=kind, amplitude=amplitude, freq_multiplier=harmonic,
                phase=phase, **shape)


def sum_wave(**children):
    return {"sum": children}


def product(**children):
    return {"multiply": children}


def bass_wave(flavor):
    return sum_wave(
        crypt_foundation=primitive("SIN", 0.39),
        bowed_wire=primitive("TRIANGLE", 0.25, tilt=[-0.42, 0.32, -0.65][flavor]),
        cold_pick=product(
            opposite_pulses=sum_wave(
                forward=primitive("SQUARE", 0.10, split=0.28, lean=0.055),
                inverted=primitive("SQUARE", -0.10, phase=180, split=0.28, lean=0.055)),
            notched_mid=sum_wave(
                second=primitive("SIN", 0.8, 2, 90),
                fourth=primitive("SIN", 0.16, 4, 90))),
        rust=product(
            third=primitive("SIN", [0.07, 0.11, 0.045][flavor], 3),
            shadow=sum_wave(
                low=primitive("SIN", 0.72, 2, 90),
                high=product(a=primitive("SIN", 0.18, 4, 90),
                             b=primitive("SIN", 0.7, 2, 90)))))


def lead_wave(flavor):
    return sum_wave(
        velvet_reed=primitive("TRIANGLE", [0.40, 0.31, 0.35][flavor],
                              tilt=[-0.50, 0.55, -0.28][flavor]),
        candle_flame=primitive("SIN", 0.13),
        frost=product(
            pulse_pair=sum_wave(
                edge=primitive("SQUARE", 0.105, split=0.19, lean=0.04),
                reflection=primitive("SQUARE", -0.105, phase=180,
                                      split=0.19, lean=0.04)),
            comb=sum_wave(
                second=primitive("SIN", 0.74, 2, 90),
                sixth=primitive("SIN", 0.14, 6, 90))),
        distant_bell=product(
            third=primitive("SIN", [0.08, 0.14, 0.10][flavor], 3),
            even_partials=sum_wave(
                body=primitive("SIN", 0.8, 2, 90),
                brittle=product(a=primitive("SIN", 0.12, 4, 90),
                                 b=primitive("SIN", 0.65, 6, 90)))),
        breath=primitive("SIN", 0.018, [5, 9, 7][flavor]))


def organ_wave(flavor):
    # Drawbar-style partials share the same note: one oscillator, no fake chords.
    return sum_wave(
        eight_foot=primitive("SIN", 0.32),
        four_foot=primitive("SIN", [0.12, 0.07, 0.15][flavor], 2),
        mutation=primitive("SIN", 0.07, 3),
        two_foot=primitive("SIN", 0.055, 4),
        dark_triangle=primitive("TRIANGLE", 0.14, tilt=[0.35, -0.20, 0.65][flavor]),
        iron_overtones=product(
            carrier=primitive("SIN", 0.10, 1),
            lattice=sum_wave(
                second=primitive("SIN", 0.75, 2, 90),
                fourth=primitive("SIN", 0.20, 4, 90),
                nested=product(
                    a=primitive("SIN", 0.14, 6, 90),
                    b=sum_wave(c=primitive("SIN", 0.7, 2, 90),
                               d=primitive("SIN", 0.15, 4, 90))))))


SAMPLE_PATHS = {
    "KICK": "samples/KICK 02 1.WAV",
    "SNARE": "samples/SNARE 09.WAV",
    "CH": "samples/CLOSEDHH 05 2.WAV",
    "OH": "samples/OPENHH 05.WAV",
}
# Name, recording, semitones, start/end trims, in/out fades (ms), curve.
SAMPLE_SETTINGS = [
    ("KICK", "KICK", -2, 0, 360, 0.15, 24, "EXP"),
    ("SNARE", "SNARE", -3, 0, 0, 0.15, 18, "LINEAR"),
    ("CH", "CH", -2, 0, 0, 0.1, 7, "LOG"),
    ("OH", "OH", -4, 0, 0, 0.2, 50, "EXP"),
    ("KICK_PUNCH", "KICK", 1, 0, 730, 0.1, 22, "LINEAR"),
    ("SNARE_GHOST", "SNARE", -5, 0, 40, 0.3, 24, "LOG"),
    ("CH_DUST", "CH", -5, 0, 4, 0.8, 12, "EXP"),
    ("OH_CUT", "OH", 2, 0, 120, 0.1, 22, "LINEAR"),
    ("KICK_SUB", "KICK", -7, 0, 420, 0.4, 45, "LOG"),
    ("SNARE_METAL", "SNARE", 7, 0, 15, 0.1, 20, "EXP"),
    ("CH_TICK", "CH", 5, 0, 4, 0.1, 5, "LINEAR"),
    ("OH_LOW", "OH", -8, 0, 10, 0.8, 70, "LOG"),
    ("FLOOR_TOM", "KICK", 5, 0, 600, 0.2, 35, "EXP"),
    ("SNARE_TAIL", "SNARE", -7, 18, 0, 5, 45, "LINEAR"),
    ("CH_CLICK", "CH", 10, 2, 18, 0.1, 4, "LOG"),
    ("OH_WASH", "OH", -12, 8, 0, 18, 120, "EXP"),
]
PAD_NOTES = [36, 38, 42, 46, 35, 40, 44, 49, 33, 39, 45, 51, 41, 43, 47, 53]
PAD_NAMES = ["C2", "D2", "F#2", "Bb2", "B1", "E2", "Ab2", "C#3",
             "A1", "Eb2", "A2", "Eb3", "F2", "G2", "B2", "F3"]
PAD_KEYS = list("ksho1234567890zx")
PAD_GAINS = [0.79, 0.62, 0.22, 0.24, 0.64, 0.16, 0.13, 0.18,
             0.62, 0.29, 0.12, 0.18, 0.48, 0.22, 0.10, 0.15]


# Newly authored melodies. Token duration is measured in sixteenth-note cells.
# Long notes and descending answers keep these hooks in a lower, mournful range.
VELVET_HOOK = [
    "B4/3 G4/1 E4/4 F#4/2 G4/2 B4/4",
    "B4/2 C5/2 B4/2 G4/2 F#4/4 E4/2 ./2",
    "G4/4 E4/2 G4/2 B4/3 A4/1 G4/4",
    "A4/3 F#4/1 D4/4 E4/2 F#4/2 A4/4",
    "B4/3 G4/1 E5/4 D5/2 B4/2 G4/4",
    "B4/2 D5/2 B4/2 A4/2 G4/4 F#4/2 E4/2",
    "G4/4 E4/2 G4/2 B4/2 A4/2 G4/2 E4/2",
    "F#4/2 D#4/2 F#4/4 E4/2 D#4/2 B3/2 ./2",
]
VELVET_VERSE = [
    "./2 E4/2 G4/2 F#4/2 E4/4 B3/2 D4/2",
    "E4/4 B3/2 D4/2 G4/3 F#4/1 E4/2 ./2",
    "E4/3 G4/1 B4/2 G4/2 E4/4 D4/2 C4/2",
    "F#4/4 E4/2 D4/2 A3/4 D4/2 F#4/2",
    "B3/2 E4/2 G4/4 F#4/3 E4/1 D4/2 B3/2",
    "D4/3 G4/1 B4/4 A4/2 G4/2 F#4/4",
    "E4/4 G4/2 E4/2 D4/4 C4/2 E4/2",
    "D#4/3 F#4/1 B4/4 A4/2 F#4/2 D#4/2 ./2",
]
PROCESSION_HOOK = [
    "A4/2 F4/2 Eb4/2 D4/2 ./2 Eb4/2 F4/4",
    "G4/4 Bb4/2 G4/2 F4/3 Eb4/1 D4/4",
    "A4/2 F4/2 Eb4/2 D4/2 F4/4 A4/2 G4/2",
    "G4/3 Eb4/1 C4/4 Eb4/2 F4/2 G4/4",
    "F4/2 D4/2 F4/2 Bb4/2 A4/4 G4/2 F4/2",
    "G4/4 Bb4/2 G4/2 F4/2 Eb4/2 D4/4",
    "Eb4/2 C4/2 A3/4 C4/2 Eb4/2 G4/4",
    "F4/2 Eb4/2 D4/6 A3/2 D4/2 ./2",
]
PROCESSION_VERSE = [
    "D4/4 Eb4/2 D4/2 A3/4 C4/2 D4/2",
    "Eb4/4 G4/2 F4/2 Eb4/4 D4/2 ./2",
    "./2 D4/2 F4/4 Eb4/2 D4/2 C4/2 A3/2",
    "C4/4 Eb4/2 G4/2 F4/4 Eb4/2 C4/2",
    "D4/4 F4/2 Bb4/2 A4/3 G4/1 F4/4",
    "G4/4 F4/2 Eb4/2 D4/4 Eb4/2 G4/2",
    "C4/4 Eb4/2 C4/2 A3/4 G3/2 A3/2",
    "D4/4 F4/2 Eb4/2 D4/6 ./2",
]
CATHEDRAL_HOOK = [
    "G#4/3 E4/1 D#4/2 C#4/4 ./2",
    "D#4/2 G#4/2 B#4/3 G#4/1 F#4/4",
    "E4/2 C#4/2 E4/2 A4/2 G#4/4",
    "A4/3 G#4/1 F#4/2 E4/2 D#4/2 C#4/2",
    "G#4/2 C#5/2 B#4/2 G#4/2 E4/4",
    "E4/2 G#4/2 B#4/3 G#4/1 E4/4",
    "C#5/2 B#4/2 A4/2 E4/2 D#4/2 C#4/2",
    "D#4/2 B#3/2 G#3/2 B#3/2 C#4/2 ./2",
]
CATHEDRAL_VERSE = [
    "C#4/4 E4/2 D#4/2 C#4/2 G#3/2",
    "B#3/4 D#4/2 F#4/2 D#4/2 G#3/2",
    "C#4/3 E4/1 A4/2 G#4/2 E4/4",
    "F#4/4 A4/2 G#4/2 F#4/2 E4/2",
    "G#4/3 E4/1 C#4/4 D#4/2 E4/2",
    "E4/2 G#4/2 B#4/2 G#4/2 E4/4",
    "A4/4 G#4/2 E4/2 D#4/2 C#4/2",
    "D#4/2 B#3/2 G#3/4 ./2 B#3/2",
]


def section(name, role, bars, repeats=1, variant=0):
    return dict(name=name, role=role, bars=bars, repeats=repeats, variant=variant)


SONGS = [
    dict(id="velvet_circuit", name="01 - Velvet Circuit", tempo=132, beats=4,
         ppqn=480, flavor=0, prefix="VELVET", tonic="E2", hook=VELVET_HOOK,
         verse=VELVET_VERSE,
         roots=["E2", "E2", "C2", "D2", "E2", "G2", "C2", "B1"],
         chords=[(0, 3, 7, 10), (0, 3, 7, 9), (0, 4, 7, 11), (0, 4, 7, 9),
                 (0, 3, 7, 10), (0, 4, 7, 11), (0, 4, 7, 11), (0, 4, 7, 10)],
         bridge_roots=["A1", "C2", "F#1", "B1"],
         bridge_chords=[(0, 3, 7, 10), (0, 4, 7, 11), (0, 3, 6, 10), (0, 4, 7, 10)],
         sections=[section("01 The Club Beneath", "boot", 2),
                   section("02 Cold Neon Bass", "intro", 4),
                   section("03 Velvet Corridor", "verse", 8),
                   section("04 Hands Like Winter", "lift", 4),
                   section("05 Velvet Circuit", "hook", 8, 2),
                   section("06 Broken Mirror", "turn", 2),
                   section("07 Corridor Reply", "verse", 8, variant=1),
                   section("08 Black Staircase", "lift", 4, variant=1),
                   section("09 The Floor Returns", "hook", 8, variant=1),
                   section("10 Empty Cloakroom", "break", 4),
                   section("11 Behind The Curtain", "bridge", 8),
                   section("12 Strobe And Smoke", "build", 4),
                   section("13 Iron String Solo", "solo", 4),
                   section("14 Until The Lights Die", "final", 8, 2),
                   section("15 Last Footsteps", "coda", 2),
                   section("16 Leave The Door Open", "outro", 4)]),
    dict(id="black_glass_procession", name="02 - Black Glass Procession",
         tempo=108, beats=4, ppqn=960, flavor=1, prefix="GLASS", tonic="D2",
         hook=PROCESSION_HOOK, verse=PROCESSION_VERSE,
         roots=["D2", "Eb2", "D2", "C2", "Bb1", "Eb2", "A1", "D2"],
         chords=[(0, 3, 7, 10), (0, 4, 7, 11), (0, 3, 7, 10), (0, 3, 7, 10),
                 (0, 4, 7, 9), (0, 4, 7, 11), (0, 3, 6, 10), (0, 3, 7, 10)],
         bridge_roots=["G1", "Bb1", "Eb2", "A1"],
         bridge_chords=[(0, 3, 7, 10), (0, 4, 7, 9), (0, 4, 7, 11), (0, 3, 6, 10)],
         sections=[section("01 Gates In The Rain", "boot", 2),
                   section("02 Iron March", "intro", 4),
                   section("03 Black Glass Street", "verse", 8),
                   section("04 The Narrow Door", "lift", 4),
                   section("05 Procession Hook", "hook", 8),
                   section("06 Chain Reaction", "turn", 2),
                   section("07 Street Of Statues", "verse", 8, variant=1),
                   section("08 Under The Arch", "lift", 4, variant=1),
                   section("09 Procession Reply", "hook", 8, variant=1),
                   section("10 Ash On The Steps", "break", 4),
                   section("11 The Sunless Hall", "bridge", 8),
                   section("12 Floor Tom Ritual", "build", 4),
                   section("13 Shattered Glass Solo", "solo", 4),
                   section("14 The Last Procession", "final", 8),
                   section("15 Closing Gates", "coda", 2),
                   section("16 No Morning Bells", "outro", 4)]),
    dict(id="cathedral_static", name="03 - Cathedral Static", tempo=138,
         beats=3, ppqn=240, flavor=2, prefix="CATHEDRAL", tonic="C#2",
         hook=CATHEDRAL_HOOK, verse=CATHEDRAL_VERSE,
         roots=["C#2", "G#1", "A1", "F#1", "C#2", "E2", "A1", "G#1"],
         chords=[(0, 3, 7, 11), (0, 4, 7, 10), (0, 4, 7, 11), (0, 3, 7, 9),
                 (0, 3, 7, 11), (0, 4, 8, 11), (0, 4, 7, 11), (0, 4, 7, 10)],
         bridge_roots=["F#1", "D#2", "A1", "G#1"],
         bridge_chords=[(0, 3, 7, 9), (0, 3, 6, 9), (0, 4, 7, 11), (0, 4, 7, 10)],
         sections=[section("01 Dust In The Nave", "boot", 2),
                   section("02 A Clock With No Hands", "intro", 4),
                   section("03 Waltz Of The Wires", "verse", 8),
                   section("04 The Spiral Stair", "lift", 4),
                   section("05 Cathedral Static", "hook", 8, 2),
                   section("06 Bells In Reverse", "turn", 2),
                   section("07 Wire Waltz Reply", "verse", 8, variant=1),
                   section("08 Choir Of Sparks", "lift", 4, variant=1),
                   section("09 Stained Glass Hook", "hook", 8, variant=1),
                   section("10 The Organ Breathes", "break", 4),
                   section("11 Beneath The Rose Window", "bridge", 8),
                   section("12 Pendulum Build", "build", 4),
                   section("13 Black Candle Solo", "solo", 4),
                   section("14 Cathedral Afterimage", "final", 8, 2),
                   section("15 The Clock Stops", "coda", 2),
                   section("16 Dust Returns", "outro", 4)]),
]


def harmony(song, part, bar):
    bridge = part["role"] in ("lift", "bridge", "build", "solo", "turn")
    roots = song["bridge_roots"] if bridge else song["roots"]
    chords = song["bridge_chords"] if bridge else song["chords"]
    if part["role"] in ("boot", "break", "coda", "outro"):
        return note(song["tonic"]), song["chords"][0]
    return note(roots[bar % len(roots)]), chords[bar % len(chords)]


def melody_bar(score, cells):
    result, step = [], 0
    for token in score.split():
        pitch, duration = token.split("/")
        duration = int(duration)
        if pitch != ".":
            result.append((step * STEP, note(pitch), round(duration * STEP * 0.94)))
        step += duration
    assert step == cells, (score, step, cells)
    return result


def pitched_bar(song, part, track, bar):
    role, flavor = part["role"], song["flavor"]
    cells, root = song["beats"] * 4, harmony(song, part, bar)[0]
    chord = harmony(song, part, bar)[1]
    last = bar == part["bars"] - 1
    if track == "lead":
        if role in ("boot", "break", "coda") or (role == "intro" and bar < 2):
            return []
        if role in ("lift", "bridge"):
            steps = [0, 4, 6, 8] if cells == 12 else [0, 4, 7, 8, 12]
            degrees = [2, 1, 0, 1, 2] if bar % 2 == 0 else [1, 2, 3, 2, 0]
            return [(s * STEP, root + 24 + chord[degrees[i]],
                     min(3 * STEP, (cells - s) * STEP - 24))
                    for i, s in enumerate(steps)]
        if role in ("build", "turn", "solo"):
            stride = 1 if role == "solo" else 2
            descending = [3, 2, 1, 2, 0, 1, 2, 1, 3, 2, 1, 0, 2, 1, 0, 1]
            return [(s * STEP, root + 24 + chord[descending[s % 16]]
                     + (12 if role == "solo" and s < 4 else 0), round(STEP * 0.83))
                    for s in range(0, cells, stride)]
        if role == "outro":
            pitch = note(song["tonic"]) + 24
            if last:
                return [(0, pitch, (cells - 2) * STEP)]
            return [(0, pitch + 7, 6 * STEP), (8 * STEP, pitch + 3,
                                             (cells - 9) * STEP)]
        score = song["verse"] if role in ("verse", "intro") else song["hook"]
        # Harmony stays aligned with all eight authored bars in the reply.
        notes = melody_bar(score[bar % 8], cells)
        if part["variant"] and role == "verse":
            notes = [(t, p - 12 if i % 3 == 2 else p, round(d * 0.88))
                     for i, (t, p, d) in enumerate(notes)]
        if role == "final" and bar >= 4:
            notes = [(t, p - 12, d) for t, p, d in notes]
        return notes
    if track == "bass":
        if role in ("boot", "break", "coda"):
            return [(0, root, 6 * STEP), ((cells - 4) * STEP, root + 7, 3 * STEP)]
        if role == "outro":
            return [(0, root, (cells - 2) * STEP)]
        if flavor == 0:
            # Low repeated-note motor, with a fifth/flat seventh pickup.
            intervals = [0, 0, 7, 0, 0, 0, chord[1], 7]
            steps = list(range(0, cells, 2))
            duration = 1.7
        elif flavor == 1:
            steps = [0, 3, 6, 8, 10, 14]
            intervals = [0, 0, 7, 0, chord[1], 7]
            duration = 1.8
        else:
            steps = [0, 3, 4, 6, 8, 10]
            intervals = [0, 0, 7, 0, 12, 7]
            duration = 1.6
        if role == "build":
            steps = list(range(0, cells, 2))
            intervals = [0, 0, 7, 0] * 2
        return [(s * STEP, root + intervals[i % len(intervals)], round(duration * STEP))
                for i, s in enumerate(steps)]
    # Organ lane: pedal-like held notes in the breakdown, two-part phrases in
    # verses, and increasingly close arpeggios through the lift/build/solo.
    if role in ("boot", "break", "coda", "outro"):
        if role == "outro" and last:
            return [(0, root + 24, (cells - 2) * STEP)]
        return [(0, root + 24, (cells // 2 - 1) * STEP),
                (cells // 2 * STEP, root + 24 + chord[1], (cells // 2 - 1) * STEP)]
    stride = 1 if role in ("solo", "build") else 2 if role in ("hook", "final", "lift", "turn") else 4
    order = [2, 1, 0, 2, 3, 2, 1, 0] if part["variant"] else [0, 2, 1, 2, 3, 2, 1, 0]
    return [(s * STEP, root + 24 + chord[order[i % 8]], round(STEP * stride * 0.86))
            for i, s in enumerate(range(0, cells, stride))]


def drum_bar(song, part, bar, fill=False):
    role, flavor = part["role"], song["flavor"]
    cells = song["beats"] * 4
    hits = []

    def hit(step, pad):
        if 0 <= step < cells:
            hits.append((step * STEP, PAD_NOTES[pad], 60))

    if role in ("boot", "break", "coda"):
        hit(0, 8 if role == "break" else 0)
        hit(cells // 2, 12 if role != "boot" else 5)
        hit(cells - 2, 15)
        return hits
    if role == "outro" and bar == part["bars"] - 1:
        hit(0, 0)
        hit(0, 11)
        return hits
    strong = role in ("hook", "final", "solo", "build")
    if flavor == 0:
        kicks = [0, 6, 8, 14] if strong else [0, 6, 8]
        snares = [4, 12]
    elif flavor == 1:
        # Half-time verses open into a four-on-the-floor industrial hook.
        kicks = [0, 4, 8, 12] if strong else [0, 6, 11]
        snares = [4, 12] if strong else [8]
    else:
        kicks, snares = [0, 6], [4, 10]
    if role == "intro":
        kicks = [0, cells // 2]
    for step in kicks:
        hit(step, 0)
    for step in snares:
        hit(step, 1)
    for step in range(0, cells, 2):
        open_hat = strong and (step % 8 == 6 or step == cells - 2)
        hit(step, 3 if open_hat else 2)
    if bar % 2:
        hit(cells - 3, 5)
        hit(3, 6)
    if strong:
        hit(cells // 2 - 1, 4)
        hit(cells - 1, 6)
    if role == "bridge":
        hit(2, 7)
        hit(cells - 2, 11)
        hit(cells // 2 + 1, 12)
    if role == "build":
        for step in range(cells // 2, cells, 2 if bar < 2 else 1):
            hit(step, 12 if step % 4 == 0 else 5)
    if fill:
        hits = [event for event in hits if event[0] < (cells - 4) * STEP]
        for offset, pad in enumerate([12, 9, 13, 9]):
            hit(cells - 4 + offset, pad)
        hit(cells - 2, 10)
        hit(cells - 1, 14)
        hit(cells - 1, 11)
    return sorted(set(hits))


def render_bars(song, part, track, first, count, fill=False):
    bar_ticks = song["beats"] * PPQN
    notes = []
    for offset in range(count):
        bar = first + offset
        if track == "drums":
            events = drum_bar(song, part, bar, fill and offset == count - 1)
        else:
            events = pitched_bar(song, part, track, bar)
        notes.extend((t + offset * bar_ticks, pitch, min(duration, bar_ticks - t))
                     for t, pitch, duration in events)
    notes.sort()
    if track != "drums":
        notes = [(t, p, min(d, notes[i + 1][0] - t - 12)
                           if i + 1 < len(notes) else d)
                 for i, (t, p, d) in enumerate(notes)]
    assert all(0 <= p <= 127 and d > 0 for t, p, d in notes)
    return notes


def vlq(value):
    result = [value & 127]
    value >>= 7
    while value:
        result.insert(0, (value & 127) | 128)
        value >>= 7
    return bytes(result)


def midi_asset(name, notes, length, source_ppqn, drums):
    key = (tuple(notes), length, source_ppqn, drums)
    if key in WRITTEN:
        return WRITTEN[key]
    path = ASSETS / (name + ".mid")
    relative = path.relative_to(ROOT).as_posix()
    assert relative not in WRITTEN.values(), f"Different scores share a path: {relative}"
    channel, events = (9 if drums else 0), []
    for start, pitch, duration in notes:
        end = min(start + duration, length)
        assert 0 <= start < end <= length
        on, off = (round(t * source_ppqn / PPQN) for t in (start, end))
        assert on < off
        events.extend([(on, 1, bytes([0x90 | channel, pitch, 100])),
                       (off, 0, bytes([0x80 | channel, pitch, 0]))])
    events.sort()
    data, last = bytearray(), 0
    for tick, _, message in events:
        data.extend(vlq(tick - last) + message)
        last = tick
    data.extend(vlq(round(length * source_ppqn / PPQN) - last) + b"\xff\x2f\x00")
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, source_ppqn)
                     + b"MTrk" + struct.pack(">I", len(data)) + data)
    WRITTEN[key] = relative
    return relative


def time_string(ticks, beats):
    if not ticks:
        return "0"
    bars, ticks = divmod(ticks, beats * PPQN)
    quarter, ticks = divmod(ticks, PPQN)
    return (f"{bars}B" if bars else "") + (f"{quarter}b" if quarter else "") + (
        f"{ticks}t" if ticks else "")


def clips(song, part, track):
    bars, role = part["bars"], part["role"]
    bar_ticks = song["beats"] * PPQN
    if track == "lead" and role in ("boot", "break", "coda"):
        return []
    if track == "drums" and bars >= 4 and role not in ("break", "outro", "build"):
        chunks = [(0, 2, bars - 1, True), (bars - 1, 1, 1, False)]
    else:
        chunks = [(first, min(4, bars - first), min(4, bars - first), False)
                  for first in range(0, bars, 4)]
    result = []
    for first, source_bars, window_bars, loop in chunks:
        notes = render_bars(song, part, track, first, source_bars,
                            fill=track == "drums" and first + window_bars == bars
                            and role not in ("boot", "break", "coda", "outro"))
        start, window = first * bar_ticks, window_bars * bar_ticks
        length = source_bars * bar_ticks
        if track == "organ" and role == "intro" and first == 0:
            offset = PPQN + 120
            start, window = start + offset, window - offset
            length = window
            notes = [(t, p, min(d, length - t)) for t, p, d in notes if t < length]
        path = midi_asset(f"{song['id']}_{role}{part['variant']}_{track}_{first:02}",
                          notes, length, song["ppqn"], track == "drums")
        result.append(dict(midi=path, start=time_string(start, song["beats"]),
                           loop=loop, length=time_string(window, song["beats"])))
    return result


def yaml_lines(value, indent=0):
    pad = " " * indent
    if isinstance(value, dict):
        for key, child in value.items():
            key = str(key)
            if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", key):
                key = json.dumps(key)
            if isinstance(child, dict) and "amplitude" in child:
                yield pad + key + ": " + json.dumps(child, separators=(", ", ": "))
            elif isinstance(child, (dict, list)) and child:
                yield pad + key + ":"
                yield from yaml_lines(child, indent + 2)
            else:
                yield pad + key + ": " + json.dumps(child)
    elif isinstance(value, list):
        for child in value:
            rows = list(yaml_lines(child, indent + 2))
            yield pad + "- " + rows[0][indent + 2:]
            yield from rows[1:]


def main():
    WRITTEN.clear()
    samples, generators, songs = {}, {}, {}
    for name, source, pitch, trim_start, trim_end, fade_in, fade_out, curve in SAMPLE_SETTINGS:
        samples[name] = dict(sample=SAMPLE_PATHS[source], semitones_shift=pitch,
                             trim_start_ms=trim_start, trim_end_ms=trim_end,
                             fade_in_ms=fade_in, fade_out_ms=fade_out, fade_curve=curve)
    for song in SONGS:
        prefix, flavor = song["prefix"], song["flavor"]
        for suffix, factory in [("BASS", bass_wave), ("REED", lead_wave), ("ORGAN", organ_wave)]:
            generators[prefix + "_" + suffix] = factory(flavor)
        pads = []
        for index, settings in enumerate(SAMPLE_SETTINGS):
            gain = PAD_GAINS[index]
            if flavor == 1 and index in (0, 8, 12):
                gain *= 1.08
            if flavor == 2 and index in (2, 3, 9, 10):
                gain *= 0.85
            pads.append(dict(note=PAD_NAMES[index], sample=settings[0],
                             mpc_mode_keybind=PAD_KEYS[index], gain=round(gain, 3)))
        generators[prefix + "_KIT"] = dict(type="SAMPLER", sample_map=pads)
        tracks = {"bass": dict(generator=prefix + "_BASS", gain=0.33),
                  "lead": dict(generator=prefix + "_REED", gain=0.25),
                  "organ": dict(generator=prefix + "_ORGAN", gain=0.15),
                  "drums": dict(generator=prefix + "_KIT", gain=0.36)}
        sequences = [dict(name=part["name"], length=f"{part['bars']}B",
                          n_repeats=part["repeats"],
                          tracks={track: clips(song, part, track) for track in tracks})
                     for part in song["sections"]]
        songs[song["id"]] = dict(name=song["name"], tempo=song["tempo"],
                                 beat_per_bar=song["beats"], track_config=tracks,
                                 sequences=sequences)
        bars = sum(part["bars"] * part["repeats"] for part in song["sections"])
        seconds = bars * song["beats"] * 60 / song["tempo"]
        print(f"{song['name']}: {bars} bars, {len(sequences)} sections, {seconds:.2f}s")
    project = dict(name="Black Velvet ROM - Three Original Gothic Test Songs",
                   sample_rate=44100, ppqn=PPQN, samples=samples,
                   generators=generators, songs=songs)
    header = """# Black Velvet ROM: original gothic chiptunes for MiniMIDI TUI rehearsal.
# Launch: ./minimidi gothic_test.yaml
# Regenerate: python3 gothic_test/compose.py (stdlib only).
# 01: 132 BPM E-minor post-punk motor; 02: 108 BPM D-Phrygian industrial march.
# 03: 138 BPM C-sharp harmonic-minor waltz, three beats per bar.
# Three mono synths and one sixteen-pad sampler per song; all repeats finite.
# The four original sample recordings supply all sixteen processed pad variants.
# MPC keys: k kick, s snare, h closed hat, o open hat; 1-0/z/x variants.
# Static wave expressions only; no runtime reverb, delay, chorus, or envelopes.
# See docs/gothic-test.md for song forms, resources, and hands-on checks.
"""
    (ROOT / "gothic_test.yaml").write_text(header + "\n".join(yaml_lines(project)) + "\n")
    print(f"Wrote gothic_test.yaml and {len(WRITTEN)} distinct MIDI assets.")


if __name__ == "__main__":
    main()
