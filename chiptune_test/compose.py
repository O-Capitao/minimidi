#!/usr/bin/env python3
"""Original MiniMIDI score. Regenerate its YAML/MIDI using only Python's stdlib.

Run from any directory: python3 /path/to/chiptune_test/compose.py
This replaces only this score's YAML and named MIDI assets; session edits are
volatile in MiniMIDI. No external MIDI, music, or composition libraries are used.
"""

import json
from pathlib import Path
import re
import struct


ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "chiptune_test"
PPQN = 960
STEP = PPQN // 4
WRITTEN = {}


def note(text):
    match = re.fullmatch(r"([A-G])([#b]?)(-?\d+)", text)
    letter, accidental, octave = match.groups()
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
    # Odd partials and balanced pulses keep the bass centered around zero.
    return sum_wave(
        round_core=primitive("TRIANGLE", 0.53, tilt=[0, -0.22, 0.18][flavor]),
        pulse_body=primitive("SQUARE", 0.20, phase=180 * (flavor % 2),
                             split=0.5, lean=0),
        carved_mid=product(
            carrier=primitive("SIN", 0.13, 2, 90),
            contour=sum_wave(
                low=primitive("SIN", 0.78, 1, 0),
                grit=product(
                    edge=primitive("SIN", 0.17, 3, 0),
                    shimmer=primitive("SIN", 0.8, 2, 90)))),
        fifth_edge=primitive("SIN", [0.045, 0.065, 0.08][flavor], 5, 0))


def lead_wave(flavor):
    split = [0.24, 0.38, 0.16][flavor]
    # Opposite phases cancel the narrow pulse's DC offset. The ring branch
    # creates extra harmonic detail without requiring unsupported modulation.
    return sum_wave(
        singing_core=primitive("TRIANGLE", 0.34, tilt=[0.35, -0.4, 0.1][flavor]),
        hollow_pulse=product(
            balanced_pair=sum_wave(
                positive=primitive("SQUARE", 0.21, split=split, lean=0.035),
                negative=primitive("SQUARE", -0.21, phase=180,
                                   split=split, lean=0.035)),
            harmonic_window=sum_wave(
                cosine=primitive("SIN", 0.82, 2, 90),
                upper=primitive("SIN", 0.16, 4, 90))),
        ringing_edge=product(
            odd_carrier=primitive("SIN", 0.15, 3, 0),
            even_color=sum_wave(
                body=primitive("SIN", 0.85, 2, 90),
                sparkle=product(
                    a=primitive("SIN", 0.13, 4, 90),
                    b=primitive("SIN", 0.8, 2, 90)))),
        air=primitive("SIN", 0.035, [7, 5, 9][flavor], 0))


def arp_wave(flavor):
    return sum_wave(
        glass=product(
            fundamental=primitive("SIN", 0.63, 1, 0),
            facets=sum_wave(
                octave=primitive("SIN", 0.76, 2, 90),
                fourth=primitive("SIN", 0.19, 4, 90),
                nested=product(
                    triangle=primitive("TRIANGLE", 0.12, 2, 90, tilt=0),
                    cosine=primitive("SIN", 0.7, 4, 90)))),
        soft_triangle=primitive("TRIANGLE", 0.23, tilt=[-0.18, 0.3, -0.45][flavor]),
        tinsel=primitive("SIN", [0.035, 0.025, 0.055][flavor], 7, 0))


SAMPLE_PATHS = {
    "KICK": "samples/KICK 02 1.WAV",
    "SNARE": "samples/SNARE 09.WAV",
    "CH": "samples/CLOSEDHH 05 2.WAV",
    "OH": "samples/OPENHH 05.WAV",
}

# All sixteen pads derive from exactly the four requested local recordings.
# name, source, pitch, start trim, end trim, fade in, fade out, curve
SAMPLE_SETTINGS = [
    ("KICK", "KICK", 0, 0, 300, 0.15, 18, "EXP"),
    ("SNARE", "SNARE", 0, 0, 0, 0.1, 12, "LINEAR"),
    ("CH", "CH", 0, 0, 0, 0.1, 5, "LOG"),
    ("OH", "OH", 0, 0, 0, 0.1, 35, "EXP"),
    ("KICK_TIGHT", "KICK", 2, 0, 750, 0.2, 20, "LINEAR"),
    ("SNARE_GHOST", "SNARE", -1, 0, 55, 0.3, 24, "LOG"),
    ("CH_SOFT", "CH", -2, 0, 4, 0.5, 9, "EXP"),
    ("OH_SHORT", "OH", 3, 0, 110, 0.2, 25, "LINEAR"),
    ("KICK_SUB", "KICK", -4, 0, 450, 0.3, 35, "LOG"),
    ("SNARE_HIGH", "SNARE", 5, 0, 30, 0.15, 16, "EXP"),
    ("CH_HIGH", "CH", 7, 0, 0, 0.1, 6, "LINEAR"),
    ("OH_LOW", "OH", -5, 0, 20, 0.5, 40, "LOG"),
    ("KICK_TOM", "KICK", 9, 0, 650, 0.2, 28, "EXP"),
    ("SNARE_TAIL", "SNARE", -5, 22, 0, 3, 30, "LINEAR"),
    ("CH_CLICK", "CH", 12, 2, 18, 0.1, 3, "LOG"),
    ("OH_WASH", "OH", -9, 8, 0, 12, 90, "EXP"),
]
PAD_NOTES = [36, 38, 42, 46, 35, 40, 44, 49, 33, 39, 45, 51, 41, 43, 47, 53]
PAD_NAMES = ["C2", "D2", "F#2", "Bb2", "B1", "E2", "Ab2", "C#3",
             "A1", "Eb2", "A2", "Eb3", "F2", "G2", "B2", "F3"]
PAD_KEYS = ["k", "s", "h", "o", "1", "2", "3", "4",
            "5", "6", "7", "8", "9", "0", "z", "x"]
PAD_GAINS = [0.78, 0.58, 0.23, 0.27, 0.64, 0.16, 0.14, 0.20,
             0.64, 0.36, 0.15, 0.20, 0.43, 0.23, 0.12, 0.18]


def vlq(value):
    result = [value & 127]
    value >>= 7
    while value:
        result.insert(0, (value & 127) | 128)
        value >>= 7
    return bytes(result)


def midi_asset(name, notes, length, source_ppqn, drums=False):
    """Store format-0 MIDI with an exact EOT, preserving rests in loop periods."""
    notes = sorted(notes)
    key = (tuple(notes), length, source_ppqn, drums)
    if key in WRITTEN:
        return WRITTEN[key]
    channel = 9 if drums else 0
    events = []
    for start, pitch, duration in notes:
        end = min(start + duration, length)
        assert 0 <= start < end <= length and 0 <= pitch <= 127
        on = round(start * source_ppqn / PPQN)
        off = round(end * source_ppqn / PPQN)
        assert off > on
        events.extend([(on, 1, bytes([0x90 | channel, pitch, 100])),
                       (off, 0, bytes([0x80 | channel, pitch, 0]))])
    # Off events precede on events at shared ticks, including on the drumtrack.
    events.sort()
    data = bytearray()
    last = 0
    for tick, _, message in events:
        data.extend(vlq(tick - last) + message)
        last = tick
    end = round(length * source_ppqn / PPQN)
    data.extend(vlq(end - last) + b"\xff\x2f\x00")
    path = ASSETS / (name + ".mid")
    path.write_bytes(b"MThd" + struct.pack(">IHHH", 6, 0, 1, source_ppqn)
                     + b"MTrk" + struct.pack(">I", len(data)) + data)
    relative = path.relative_to(ROOT).as_posix()
    WRITTEN[key] = relative
    return relative


def time_string(ticks, beats):
    if ticks == 0:
        return "0"
    bars, ticks = divmod(ticks, beats * PPQN)
    quarter, ticks = divmod(ticks, PPQN)
    return (f"{bars}B" if bars else "") + (f"{quarter}b" if quarter else "") + (
        f"{ticks}t" if ticks else "")


def swing_tick(step, swing):
    return step * STEP + (swing if step % 2 else 0)


def melody_bar(score, swing=0, transpose=0, gate=0.88):
    notes = []
    step = 0
    for token in score.split():
        pitch, duration = token.split("/")
        duration = int(duration)
        if pitch != ".":
            start = swing_tick(step, swing)
            end = swing_tick(step + duration, swing)
            notes.append((start, note(pitch) + transpose,
                          max(24, round((end - start) * gate))))
        step += duration
    return notes, step


# Authored hooks/answers. Durations are sixteenth-note cells; '.' is a rest.
NEON_HOOK = [
    "G5/2 Eb5/1 F5/1 G5/2 C6/2 Bb5/2 G5/1 F5/1 Eb5/4",
    "F5/2 D5/2 Eb5/1 F5/1 G5/2 F5/3 Eb5/1 D5/2 Bb4/2",
    "Eb5/2 G5/1 Bb5/1 C6/3 Bb5/1 G5/2 F5/2 Eb5/2 G5/2",
    "F5/3 Eb5/1 D5/2 F5/2 G5/2 A5/1 G5/1 F5/2 D5/2",
    "G5/2 Eb5/1 F5/1 G5/2 C6/2 Eb6/2 D6/1 C6/1 Bb5/4",
    "A5/2 F5/2 G5/1 A5/1 Bb5/2 A5/3 G5/1 F5/2 D5/2",
    "Eb5/2 G5/2 C6/2 Bb5/1 G5/1 F5/2 Eb5/2 D5/2 F5/2",
    "G5/3 F5/1 Eb5/2 D5/2 C5/6 ./2",
]
NEON_VERSE = [
    "./2 C5/2 Eb5/1 G5/1 Eb5/2 D5/2 C5/2 ./2 G4/2",
    "Bb4/3 D5/1 F5/2 D5/2 ./2 F5/2 D5/2 Bb4/2",
    "C5/2 Eb5/2 G5/3 F5/1 Eb5/2 ./2 G5/2 Bb5/2",
    "A5/2 F5/2 D5/2 C5/2 ./2 D5/2 F5/4",
    "G5/2 ./2 Eb5/1 F5/1 G5/2 C6/2 G5/2 Eb5/4",
    "F5/3 D5/1 Bb4/2 D5/2 F5/2 ./2 G5/2 F5/2",
    "Eb5/2 C5/2 D5/1 Eb5/1 G5/2 Bb5/2 G5/2 F5/4",
    "D5/2 F5/2 A5/2 G5/2 F5/3 D5/1 G5/2 ./2",
]
MIDNIGHT_HOOK = [
    "C#5/3 E5/1 F#5/2 ./1 E5/1 C#5/2 A4/2 C#5/4",
    "B4/2 C#5/1 E5/1 F#5/3 E5/1 C#5/2 B4/2 A4/4",
    "E5/3 F#5/1 G#5/2 B5/2 A5/2 G#5/1 F#5/1 E5/4",
    "D#5/2 C#5/2 B4/3 G#4/1 A4/2 B4/2 C#5/2 ./2",
    "C#5/3 E5/1 F#5/2 A5/2 G#5/2 F#5/2 E5/4",
    "C#5/2 B4/1 A4/1 C#5/3 E5/1 F#5/2 E5/2 C#5/4",
    "B4/2 E5/2 G#5/2 F#5/2 E5/3 C#5/1 B4/2 G#4/2",
    "A4/2 C#5/2 E5/3 C#5/1 F#5/6 ./2",
]
MIDNIGHT_VERSE = [
    "./3 F#4/1 A4/2 C#5/2 E5/3 C#5/1 A4/2 ./2",
    "C#5/2 E5/2 F#5/3 E5/1 C#5/2 B4/2 A4/4",
    "./2 E5/2 G#5/2 F#5/2 E5/3 B4/1 G#4/2 B4/2",
    "D#5/3 C#5/1 B4/2 G#4/2 A4/2 C#5/2 ./4",
    "F#4/2 A4/1 C#5/1 E5/2 F#5/2 A5/3 F#5/1 E5/4",
    "C#5/3 B4/1 A4/2 ./2 E5/2 C#5/2 A4/4",
    "B4/2 E5/2 G#5/3 F#5/1 E5/2 C#5/2 B4/2 G#4/2",
    "A4/3 B4/1 C#5/2 E5/2 F#5/4 ./4",
]
COMET_HOOK = [
    "F#5/2 A5/1 B5/1 A5/2 F#5/2 E5/2 D5/2",
    "E5/2 F#5/2 A5/3 G5/1 E5/2 C#5/2",
    "D5/2 F#5/1 A5/1 B5/2 A5/2 F#5/4",
    "G5/3 F#5/1 E5/2 D5/2 C#5/2 A4/2",
    "F#5/2 A5/1 B5/1 D6/2 C#6/2 B5/2 A5/2",
    "G5/2 B5/2 A5/3 F#5/1 E5/2 C#5/2",
    "D5/2 F#5/2 A5/2 G5/1 F#5/1 E5/2 C#5/2",
    "E5/2 C#5/2 D5/6 ./2",
]
COMET_VERSE = [
    "./2 D5/2 F#5/2 A5/2 F#5/2 E5/2",
    "C#5/2 E5/1 F#5/1 A5/2 G5/2 E5/4",
    "B4/3 D5/1 F#5/2 A5/2 F#5/2 D5/2",
    "G5/2 F#5/2 E5/3 D5/1 C#5/2 A4/2",
    "D5/2 F#5/2 A5/2 B5/1 A5/1 F#5/4",
    "G5/3 B5/1 A5/2 G5/2 F#5/2 D5/2",
    "E5/2 F#5/2 G5/2 A5/2 B5/2 A5/2",
    "G5/2 E5/2 C#5/2 A4/2 ./2 A5/2",
]


def section(name, role, bars, repeats=1, variant=0):
    return dict(name=name, role=role, bars=bars, repeats=repeats, variant=variant)


SONGS = [
    dict(id="neon_sidequest", name="01 - Neon Sidequest", tempo=154, beats=4,
         ppqn=480, swing=0, flavor=0, prefix="NEON", hook=NEON_HOOK,
         verse=NEON_VERSE, tonic="C2", chord_roots=["C2", "Bb1", "Eb2", "F2"],
         chords=[(0, 3, 7, 10), (0, 4, 7, 9), (0, 4, 7, 11), (0, 4, 7, 9)],
         bridge_roots=["Ab1", "Eb2", "F2", "G2"],
         bridge_chords=[(0, 4, 7, 11), (0, 4, 7, 9), (0, 4, 7, 9), (0, 4, 7, 10)],
         sections=[section("01 Insert Coin", "boot", 2),
                   section("02 Pixel Skyline", "intro", 4),
                   section("03 Rooftop Run", "verse", 8),
                   section("04 Jump Buffer", "lift", 4),
                   section("05 Neon Hook", "hook", 8, 2),
                   section("06 Warp Pipe Fill", "turn", 2),
                   section("07 Rooftop Answer", "verse", 8, variant=1),
                   section("08 Double Jump", "lift", 4, variant=1),
                   section("09 Hook Returns", "hook", 8, variant=1),
                   section("10 Save Point", "break", 4),
                   section("11 Hidden District", "bridge", 8),
                   section("12 Charge The Dash", "build", 4),
                   section("13 Bonus Stage Solo", "solo", 4),
                   section("14 Last Life Victory", "final", 8, 2),
                   section("15 Home Screen", "outro", 4)]),
    dict(id="midnight_cartridge", name="02 - Midnight Cartridge", tempo=118,
         beats=4, ppqn=960, swing=80, flavor=1, prefix="NIGHT", hook=MIDNIGHT_HOOK,
         verse=MIDNIGHT_VERSE, tonic="F#1", chord_roots=["F#1", "D2", "A1", "E2"],
         chords=[(0, 3, 7, 10), (0, 4, 7, 11), (0, 4, 7, 11), (0, 4, 7, 9)],
         bridge_roots=["B1", "D2", "G#1", "C#2"],
         bridge_chords=[(0, 3, 7, 10), (0, 4, 7, 9), (0, 3, 6, 10), (0, 4, 7, 10)],
         sections=[section("01 Rain On The CRT", "boot", 2),
                   section("02 After Hours", "intro", 4),
                   section("03 Side Street", "verse", 8),
                   section("04 Window Lights", "lift", 4),
                   section("05 Midnight Hook", "hook", 8),
                   section("06 Vinyl Skip", "turn", 2),
                   section("07 Side Street Reply", "verse", 8, variant=1),
                   section("08 Midnight Reprise", "hook", 8, variant=1),
                   section("09 Empty Platform", "break", 4),
                   section("10 Last Train Bridge", "bridge", 8),
                   section("11 Platform Chase", "build", 4),
                   section("12 Glass Keys Solo", "solo", 4),
                   section("13 Dawn Hook", "final", 8),
                   section("14 Power Down", "outro", 4)]),
    dict(id="comet_carousel", name="03 - Comet Carousel", tempo=174,
         beats=3, ppqn=240, swing=0, flavor=2, prefix="COMET", hook=COMET_HOOK,
         verse=COMET_VERSE, tonic="D2", chord_roots=["D2", "A1", "B1", "G1"],
         chords=[(0, 4, 7, 11), (0, 4, 7, 9), (0, 3, 7, 10), (0, 4, 7, 11)],
         bridge_roots=["E2", "B1", "G1", "A1"],
         bridge_chords=[(0, 3, 7, 10), (0, 3, 7, 10), (0, 4, 7, 11), (0, 4, 7, 10)],
         sections=[section("01 Observatory Boot", "boot", 2),
                   section("02 Launch Waltz", "intro", 4),
                   section("03 Orbital Arcade", "verse", 8),
                   section("04 Gravity Lift", "lift", 4),
                   section("05 Comet Hook", "hook", 8, 2),
                   section("06 Meteor Turn", "turn", 2),
                   section("07 Lunar Reply", "verse", 8, variant=1),
                   section("08 Slingshot", "lift", 4, variant=1),
                   section("09 Comet Reprise", "hook", 8),
                   section("10 Zero Gravity", "break", 4),
                   section("11 Dark Side Bridge", "bridge", 8),
                   section("12 Starfall Solo", "solo", 4),
                   section("13 Reentry Build", "build", 4),
                   section("14 Victory Orbit", "final", 8, 2, 1),
                   section("15 Starlight Landing", "outro", 4)]),
]


def harmony(song, part, bar):
    bridge = part["role"] in ("bridge", "build", "solo", "lift")
    roots = song["bridge_roots"] if bridge else song["chord_roots"]
    chords = song["bridge_chords"] if bridge else song["chords"]
    index = bar % len(roots)
    if part["role"] == "outro" and bar >= part["bars"] - 2:
        return note(song["tonic"]), song["chords"][0]
    return note(roots[index]), chords[index]


def pitched_bar(song, part, track, bar):
    role = part["role"]
    cells = song["beats"] * 4
    root, chord = harmony(song, part, bar)
    swing = song["swing"]
    variant = part["variant"]
    last = bar == part["bars"] - 1
    if track == "lead":
        if role in ("boot", "break") or (role == "intro" and bar < 2):
            return []
        if role in ("lift", "bridge", "build"):
            # A different contour and harmonic destination between the hooks.
            steps = [0, 2, 4, 6, 8, 10] if cells == 12 else [0, 3, 4, 6, 8, 11, 12, 14]
            degrees = [2, 1, 0, 1, 2, 3, 2, 1]
            notes = [(swing_tick(s, swing), root + 36 + chord[degrees[i]],
                      STEP * (1 if role == "build" else 1.65))
                     for i, s in enumerate(steps)]
        elif role == "solo":
            ladder = [0, 2, 1, 3, 2, 1, 0, 2, 3, 1, 2, 0, 3, 2, 1, 2]
            notes = [(swing_tick(s, swing), root + 36 + chord[ladder[s]]
                      + (12 if s % 6 == 5 else 0), STEP * 0.58)
                     for s in range(cells)]
        elif role == "turn":
            notes = [(s * STEP, root + 36 + chord[i % 4], STEP * 0.65)
                     for i, s in enumerate(range(0, cells, 2))]
        else:
            score = song["verse"] if role in ("verse", "intro") else song["hook"]
            index = (bar + (4 if variant and role == "verse" else 0)) % len(score)
            notes, total = melody_bar(score[index], swing, gate=0.85)
            assert total == cells, (song["id"], index, total)
            if role == "final" and bar >= 4:
                # Octave answer, rather than a verbatim final chorus.
                notes = [(t, p + 12, d * 0.85) for t, p, d in notes]
        if role == "outro" and last:
            notes = [(0, note(song["tonic"]) + 36, (cells - 2) * STEP)]
        return [(t, p, round(d)) for t, p, d in notes]
    if track == "bass":
        if role in ("boot", "break"):
            pattern = [(0, 0, 6), (cells - 4, 7, 2)]
        elif song["beats"] == 3:
            pattern = [(0, 0, 2.8), (4, 12, 1.3), (6, 7, 1.3),
                       (8, 12, 1.3), (10, chord[1], 1.2)]
        elif song["swing"]:
            pattern = [(0, 0, 2.3), (3, 12, 0.7), (6, 7, 1.5),
                       (8, 0, 2), (11, chord[1], 0.7), (14, 7, 1.3)]
        else:
            pattern = [(0, 0, 1.65), (2, 12, 1.3), (4, 0, 1.65),
                       (6, 7, 1.3), (8, 0, 1.65), (10, 12, 1.3),
                       (12, chord[1], 1.3), (14, 7, 1.3)]
        if role == "outro" and last:
            return [(0, root, (cells - 2) * STEP)]
        return [(swing_tick(s, swing), root + interval, round(duration * STEP))
                for s, interval, duration in pattern]
    if role == "outro" and last:
        return [(0, root + 24, STEP), (2 * STEP, root + 31, STEP),
                (4 * STEP, root + 36, (cells - 6) * STEP)]
    # Arpeggios spell one chord at a time; each synth track is monophonic.
    stride = 4 if role in ("break", "outro") else 2 if role in ("boot", "intro", "verse") else 1
    order = [0, 2, 1, 3, 2, 1, 3, 2] if variant else [0, 1, 2, 3, 2, 1, 0, 2]
    notes = []
    for index, step in enumerate(range(0, cells, stride)):
        pitch = root + 24 + chord[order[index % 8]]
        if role in ("hook", "final", "solo") and index % 8 >= 4:
            pitch += 12
        # Skip around the kick to give the dense choruses a little breathing room.
        if role == "final" and step % 8 == 0:
            continue
        notes.append((swing_tick(step, swing), pitch, round(STEP * (0.50 if stride == 1 else 0.85))))
    return notes


def drum_bar(song, part, bar, fill=False):
    role = part["role"]
    cells = song["beats"] * 4
    hits = []

    def hit(step, pad):
        if 0 <= step < cells:
            hits.append((swing_tick(step, song["swing"]), PAD_NOTES[pad], 60))

    if role == "boot":
        hit(0, 0)
        hit(cells - 2, 3)
        return hits
    if role == "break":
        hit(0, 8)
        hit(cells // 2, 5)
        hit(cells - 2, 15)
        return hits
    if role == "outro" and bar == part["bars"] - 1:
        hit(0, 0)
        hit(0, 3)
        return hits
    kick_steps = [0, 6, 8, 14] if cells == 16 else [0, 6, 10]
    snare_steps = [4, 12] if cells == 16 else [4, 8]
    if song["swing"]:
        kick_steps = [0, 7, 10] if bar % 2 == 0 else [0, 6, 11, 14]
    if role == "intro":
        kick_steps = [0, cells // 2]
    for step in kick_steps:
        hit(step, 0)
    for step in snare_steps:
        hit(step, 1)
    if bar % 2 == 1:
        hit(cells - 3, 5)  # Ghost dynamics come from another pad, not velocity.
    hat_stride = 4 if role in ("intro", "outro") else 2
    for step in range(0, cells, hat_stride):
        open_hat = step == cells - 2 and role not in ("intro", "outro")
        hit(step, 3 if open_hat else 2)
        if role in ("hook", "final", "solo", "build") and step % 4 == 2:
            hit(step + 1, 6)
    if role in ("hook", "final"):
        hit(cells // 2 - 1, 4)
        if bar % 4 == 0:
            hit(0, 15)
    if role == "bridge":
        hit(cells - 1, 7)
    if fill:
        # Keep the groove's first half, then introduce tom/snare/hat variations.
        hits = [event for event in hits if event[0] < (cells - 4) * STEP]
        for offset, pad in enumerate([12, 9, 13, 9]):
            hit(cells - 4 + offset, pad)
        hit(cells - 2, 10)
        hit(cells - 1, 14)
        hit(cells - 1, 11)
    if role == "build" and bar >= part["bars"] - 2:
        for step in range(cells // 2, cells):
            hit(step, 5 if step % 2 else 9)
    # The same pad has one voice: eliminate duplicate simultaneous triggers.
    return sorted(set(hits))


def render_bars(song, part, track, first, count, fill=False):
    length = song["beats"] * PPQN
    notes = []
    for index in range(count):
        bar = first + index
        events = drum_bar(song, part, bar, fill and index == count - 1) if track == "drums" else pitched_bar(song, part, track, bar)
        notes.extend((t + index * length, p, min(d, length - t))
                     for t, p, d in events)
    if track != "drums":
        # Give every synth note its own release gap, even in swung runs.
        notes.sort()
        notes = [(t, p, min(d, notes[i + 1][0] - t - 12)
                           if i + 1 < len(notes) else d)
                 for i, (t, p, d) in enumerate(notes)]
        assert all(duration > 0 for _, _, duration in notes)
    return notes


def clips(song, part, track):
    bars = part["bars"]
    bar_ticks = song["beats"] * PPQN
    role = part["role"]
    if track == "lead" and role in ("boot", "break"):
        return []
    chunks = []
    if track == "drums" and bars >= 4 and role not in ("break", "outro"):
        # Repeated two-bar pocket, then a separate one-bar turnaround clip.
        chunks = [(0, 2, bars - 1, True), (bars - 1, 1, 1, False)]
    else:
        chunks = [(first, min(4, bars - first), min(4, bars - first), False)
                  for first in range(0, bars, 4)]
    result = []
    for first, source_bars, window_bars, loop in chunks:
        notes = render_bars(song, part, track, first, source_bars,
                            fill=track == "drums" and first + window_bars == bars
                            and role not in ("boot", "break", "outro"))
        source_length = source_bars * bar_ticks
        start = first * bar_ticks
        window = window_bars * bar_ticks
        if track == "arps" and role == "intro" and first == 0:
            # A compound beat/tick placement exercises non-bar clip boundaries.
            offset = PPQN + 120
            start += offset
            window -= offset
            source_length = window
            notes = [(t, p, min(d, source_length - t)) for t, p, d in notes
                     if t < source_length]
        path = midi_asset(f"{song['id']}_{role}{part['variant']}_{track}_{first:02}",
                          notes, source_length, song["ppqn"], track == "drums")
        result.append(dict(midi=path, start=time_string(start, song["beats"]),
                           loop=loop, length=time_string(window, song["beats"])))
    return result


def yaml_lines(value, indent=0):
    """Emit readable YAML without a third-party dependency or YAML aliases."""
    pad = " " * indent
    if isinstance(value, dict):
        if "type" in value and "amplitude" in value:
            yield pad + json.dumps(value, separators=(", ", ": "))
            return
        for key, child in value.items():
            key = str(key)
            if not re.fullmatch(r"[A-Za-z_][A-Za-z_0-9]*", key):
                key = json.dumps(key)
            if isinstance(child, (dict, list)) and child:
                if isinstance(child, dict) and "amplitude" in child:
                    yield pad + key + ": " + json.dumps(child, separators=(", ", ": "))
                else:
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
    generators = {}
    for song in SONGS:
        prefix = song["prefix"]
        flavor = song["flavor"]
        for suffix, factory in [("BASS", bass_wave), ("LEAD", lead_wave), ("GLASS", arp_wave)]:
            generators[prefix + "_" + suffix] = factory(flavor)
        pads = []
        for index, settings in enumerate(SAMPLE_SETTINGS):
            gain = PAD_GAINS[index]
            if flavor == 1 and index in (1, 3, 9):
                gain *= 0.85
            if flavor == 2 and index in (2, 3, 10, 11):
                gain *= 0.85
            pads.append(dict(note=PAD_NAMES[index], sample=settings[0],
                             mpc_mode_keybind=PAD_KEYS[index], gain=round(gain, 3)))
        generators[prefix + "_KIT"] = dict(type="SAMPLER", sample_map=pads)
    samples = {}
    for name, source, pitch, trim_start, trim_end, fade_in, fade_out, curve in SAMPLE_SETTINGS:
        samples[name] = dict(sample=SAMPLE_PATHS[source], semitones_shift=pitch,
                             trim_start_ms=trim_start, trim_end_ms=trim_end,
                             fade_in_ms=fade_in, fade_out_ms=fade_out, fade_curve=curve)
    project = dict(name="Cartridge Overload - Three Original TUI Test Songs",
                   sample_rate=44100, ppqn=PPQN, samples=samples,
                   generators=generators, songs={})
    for song in SONGS:
        prefix = song["prefix"]
        tracks = {"bass": dict(generator=prefix + "_BASS", gain=0.30),
                  "lead": dict(generator=prefix + "_LEAD", gain=0.29),
                  "arps": dict(generator=prefix + "_GLASS", gain=0.13),
                  "drums": dict(generator=prefix + "_KIT", gain=0.34)}
        sequences = [dict(name=part["name"], length=f"{part['bars']}B",
                          n_repeats=part["repeats"],
                          tracks={track: clips(song, part, track) for track in tracks})
                     for part in song["sections"]]
        project["songs"][song["id"]] = dict(name=song["name"], tempo=song["tempo"],
                                             beat_per_bar=song["beats"],
                                             track_config=tracks, sequences=sequences)
        bars = sum(part["bars"] * part["repeats"] for part in song["sections"])
        seconds = bars * song["beats"] * 60 / song["tempo"]
        print(f"{song['name']}: {bars} bars, {len(sequences)} sections, {seconds:.2f}s")
    header = """# Cartridge Overload: three original songs for MiniMIDI TUI rehearsal.
# Launch: ./minimidi chiptune_test.yaml
# Score/reproduction: python3 chiptune_test/compose.py (stdlib only).
# Four monophonic/sampler lanes per song; finite repeats reach real endings.
# Synth velocity/CC/envelopes are not modeled; drum dynamics use per-pad gains.
# MPC base keys: k kick, s snare, h closed hat, o open hat.
# Variant pads: 1 2 3 4 5 6 7 8 9 0 z x. Esc closes MPC.
# Waves are static nested harmonic expressions, not time-varying FX.
# See docs/chiptune-test.md for song forms and a hands-on test checklist.
"""
    (ROOT / "chiptune_test.yaml").write_text(header + "\n".join(yaml_lines(project)) + "\n")
    print(f"Wrote chiptune_test.yaml and {len(WRITTEN)} distinct MIDI assets.")


if __name__ == "__main__":
    main()
