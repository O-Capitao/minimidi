# Project configuration

A project is a YAML mapping containing shared resources and a nonempty `songs`
mapping. Unknown or duplicate properties are rejected. Songs appear in YAML
order; the first song is selected at startup.

The MIDI paths below are illustrative and must point to files you supply.

```yaml
name: "My Project"
sample_rate: 44100
ppqn: 960
songs:
  intro_screen:
    name: "Intro Screen"
    tempo: 120
    beat_per_bar: 4
    track_config:
      bass:
        generator: SQUARE
        gain: 0.80
      lead:
        generator: TRIANGLE
        gain: 0.60
    sequences:
      - name: "intro"
        length: "2B"
        n_repeats: 1
        tracks:
          bass:
            - midi: "bassline1.MID"
              start: "0"
              loop: true
              length: "2B"
          lead:
            - midi: "midi_test_002.MID"
              start: "0B2b"
              loop: false
              length: "2b"
  main:
    name: "Main Song"
    tempo: 140
    beat_per_bar: 3
    track_config:
      lead:
        generator: SIN
        gain: 0.60
    sequences:
      - name: "verse"
        length: "4B"
        n_repeats: 4
        tracks:
          lead:
            - midi: "midi_test_003.MID"
              start: "0"
              loop: true
              length: "4B"
```

### Project properties

| Property | Meaning and validation |
| --- | --- |
| `name` | Required nonempty project name displayed by the TUI. |
| `sample_rate` | Required PortAudio output rate, from 8,000 through 384,000 Hz, shared by all songs. The default output device must support it. |
| `ppqn` | Required ticks per quarter note, from 1 through 32,767, shared by all songs. |
| `generators` | Optional mapping of named wave expressions or samplers available to every song. |
| `samples` | Optional mapping of sample IDs to WAV paths and processing settings, shared by every song. |
| `songs` | Required nonempty mapping of unique, nonempty song IDs to song definitions, in selection order. |

### Song properties

| Property | Meaning and validation |
| --- | --- |
| `name` | Required nonempty display name. IDs identify songs; display names may repeat. |
| `tempo` | Required song tempo in BPM, from 1 through 500. MIDI tempo events do not override it. |
| `beat_per_bar` | Required beats per bar, from 1 through 32, used to convert `B` time components in this song. The engine otherwise assumes a quarter-note beat. |
| `track_config` | Required mapping of one to four unique logical track names to generator settings. |
| `sequences` | Required nonempty list of arrangement sections, played in YAML order. Sequence names must be unique within the song. |

Track and sequence names are local to each song. A song can use different tracks,
tempo, and beats per bar from other songs. All songs compile at startup, so an
invalid arrangement or missing MIDI file in any song prevents loading the project.
Only the selected song plays; reaching its end does not advance to another song.
Use `G` in READ mode to select a song; see [controls](controls.md).

### Migrating a flat project

The former flat schema is no longer accepted. Leave `name`, `sample_rate`,
`ppqn`, and optional `generators` at the root. Create `songs`, add an ID such as
`main`, and give it a display `name`. Move `tempo` and `beat_per_bar` into that
song, rename `track-config` to `track_config`, and move `sequence` there as
`sequences`. Track settings, sequence objects, assignments, and paths retain
their previous meanings. The bundled projects demonstrate the migrated format;
[`chiptune_songs.yaml`](../chiptune_songs.yaml) contains three songs using the
existing chiptune MIDI material and shared named wave shapes.

Each track configuration supports these properties:

- `generator`: one of the case-sensitive values `SQUARE`, `TRIANGLE`, or `SIN`,
  or a named synth/sampler definition in `generators`. Defaults to `SQUARE`.
- `gain`: the initial linear amplitude multiplier, from `0.0` through `1.0`,
  defaulting to `1.0`.
  The mixer displays and adjusts the runtime value in decibels, from `-60 dB`
  (mute) through `+6 dB`; mixer adjustments are not written back to the YAML.

A sequence requires `name`, a positive `length`, and a `tracks` mapping. It
may use any subset of the configured tracks; omitted tracks are silent for
that sequence. `n_repeats` is the total number of times the sequence plays,
not the number of additional repeats. It defaults to `1`; `0` repeats the
sequence forever and prevents later sequences from being reached. The legacy
sequence key `loop` is accepted as a numeric alias for `n_repeats`, but the
writer always emits `n_repeats`.

Each key below `tracks` must exactly match a name in `track_config` and maps to
a list of MIDI assignments. An empty list creates a silent track that can
receive notes in EDIT/PUNCH. An assignment supports:

| Property | Required | Default | Meaning |
| --- | --- | --- | --- |
| `midi` | yes | — | Source Standard MIDI File. Relative paths are resolved from the directory containing the YAML file; absolute paths are preserved. |
| `start` | no | `0` | Placement on the sequence timeline. |
| `loop` | no | `false` | Repeat the source MIDI for the duration of this assignment. YAML booleans `true`/`false`, `yes`/`no`, and `1`/`0` are accepted case-insensitively where applicable. |
| `length` | no | natural MIDI duration | Playback window for the assignment. It must be positive when present. |

Assignments may appear in any YAML order; they are sorted by `start` while the
runtime project is compiled. Assignments on the same logical track must not
overlap, and every assignment must end at or before its sequence's declared
length. Touching boundaries are allowed.

`length` defines the clip's reserved window. With `loop: true`, the complete
source MIDI timeline repeats until that window ends. With `loop: false`, the
source plays once; if an explicit length is longer than the MIDI data, the
remainder of the window has no new note triggers; sampler tails may continue. If `length` is omitted, it is the source's
natural duration, so a looping clip normally needs a longer explicit length
to repeat.

### Time strings

Sequence lengths and assignment `start`/`length` values use compact,
integer-only time strings:

- `B` means bars and uses the song's `beat_per_bar`.
- `b` means beats and uses `ppqn` ticks per beat.
- `t` means raw project ticks.

Components must be ordered from largest to smallest, and each unit may occur
at most once. Components may be omitted.

| Value | Meaning with four beats per bar |
| --- | --- |
| `2B` | two bars |
| `4b` | four beats, equivalent to one bar |
| `12t` | twelve ticks |
| `0B1b2t` | one beat and two ticks |
| `0` | exactly zero; primarily useful for assignment starts |

Values such as `1.5b`, `1b1B`, repeated units, a bare number other than the
special value `0`, and zero sequence/assignment lengths are invalid.

## Named generators

`generators` is an optional top-level mapping. A track's `generator` can name one
of these expressions instead of a built-in primitive. See
[`chiptune_wave_shapes.yaml`](../chiptune_wave_shapes.yaml) for a complete project.

A primitive expression requires `type`, `amplitude`, `freq_multiplier`, and
`phase`. Optional shape parameters depend on the primitive:

| Key | Accepted values | Meaning |
| --- | --- | --- |
| `type` | `SIN`, `TRIANGLE`, `SQUARE` | Primitive waveform. |
| `amplitude` | Finite number | Linear expression amplitude; not constrained to track gain's range. |
| `freq_multiplier` | Integer 1–64 | Harmonic multiplier of the note frequency. |
| `phase` | Finite number | Phase offset in degrees. |
| `tilt` | -1 through 1 | Triangle only; default 0. Moves the peak through the cycle. |
| `split` | 0 through 1 | Square only; default 0.5. Sets the high/low transition. |
| `lean` | 0 through `split` | Square only; default 0. Adds a ramp at the cycle start. |

Composite expressions contain a single `sum` or `multiply` mapping of child
labels to expressions. Children are inline expressions, not references to other
named shapes. Composites must have children; parser recursion is bounded at
32 levels below the root. Primitive parameters cannot be mixed into a composite.

```yaml
generators:
  SOFT_LEAD:
    sum:
      fundamental:
        type: SIN
        amplitude: 0.8
        freq_multiplier: 1
        phase: 0
      overtone:
        type: SIN
        amplitude: 0.2
        freq_multiplier: 2
        phase: 0
```

Expressions compile to 2,048-sample wavetables before playback. They are not
normalized automatically; expression amplitude and track gain can cause clipping.

## Samples and sampler generators

Sample paths resolve relative to the YAML file, like MIDI paths. All samples
are loaded and processed before audio starts, including samples unused by tracks.
Missing, unsupported, malformed, or completely trimmed samples fail project loading.

```yaml
samples:
  KICK:
    sample: samples/kick.wav
    semitones_shift: -2
    trim_start_ms: 0
    trim_end_ms: 0
    fade_in_ms: 2
    fade_out_ms: 5
    fade_curve: LINEAR
generators:
  DRUM_MACHINE:
    type: SAMPLER
    sample_map:
      - note: C2
        sample: KICK
        mpc_mode_keybind: k
        gain: 1
```

A track uses `generator: DRUM_MACHINE`. Samples are named resources; a sampler's
`sample_map` must be a nonempty list. Samplers cannot contain wave parameters,
`sum`, or `multiply`, and cannot appear inside wave expressions. Synth and sampler
names share a namespace; built-in names cannot be redefined. Samples use their
own namespace. See [sampler_project.yaml](../sampler_project.yaml) for a complete
project with an empty editable pattern and three live pads.

| Sample property | Default | Meaning |
| --- | --- | --- |
| `sample` | required | Nonempty WAV path. |
| `semitones_shift` | 0 | Finite semitone shift from -96 through 96, including fractions. Resampling changes pitch and duration together. |
| `trim_start_ms`, `trim_end_ms` | 0 | Finite nonnegative milliseconds removed from the start/end, rounded down to source frames. Some audio must remain. |
| `fade_in_ms`, `fade_out_ms` | 0 | Finite nonnegative fade lengths in milliseconds, applied after pitch/rate conversion and limited to the processed length. Overlapping fades multiply. |
| `fade_curve` | `LINEAR` | `LINEAR`, `LOG`, or `EXP`, case-sensitive. |

Supported input is little-endian RIFF/WAVE integer PCM (8/16/24/32 bits) or IEEE
float (32/64 bits), with 1–8 channels and source rates up to 384,000 Hz. Channels
are averaged to mono. Float input must be finite and within [-1, 1]. Compressed
and extensible WAV formats are rejected. Each input data chunk and processed
float buffer is limited to 256 MiB. Output is linearly interpolated at the
project sample rate; pitch shifting does not preserve duration and uses no
additional anti-aliasing filter.

For fade progress x from 0 to 1, LINEAR is x, LOG is log(1 + 9x)/log(10),
and EXP is (10^x - 1)/9. Fades start/end at zero, with the reverse progress for
fade-out. A one-frame fade zeros the endpoint.

Each pad requires `note`, `sample` (an existing sample ID), and
`mpc_mode_keybind` (one printable, non-space ASCII character). `note` uses an
uppercase letter, optional `#` or `b`, and octave: C4 is MIDI 60, C2 is 36,
Eb2 equals D#2, and the final MIDI value must be 0–127. Each note and binding
must be unique within its sampler. Optional `gain` defaults to 1 and accepts
finite values from 0 through 1. Runtime MPC gain changes, like mixer gains,
can reach +6 dB and remain in the session only.

MIDI note-ons play mapped one-shots, ignoring velocity. Note-offs and unmapped
notes have no effect on samples. Pads overlap, and retriggering the same pad
restarts its voice. Pads have independent gains per song track, even when they
share a generator or processed sample. See [audio](audio.md) for transport rules
and [controls](controls.md) for audition keys.

### Generator migration

Rename top-level `wave_shapes` to `generators` and each track's `wave` or
`wave_type` to `generator`. The reader retains these legacy spellings as aliases,
but rejects simultaneous aliases. The writer emits only the new spellings.
Wave expression syntax and built-in names remain unchanged.

## Serialization API

The project-file layer can also be used independently:

```c
MM_File_Project project;

if (MM_Proj_File_read("project.yaml", &project) == 0) {
    MM_Proj_File_write(&project, "project-copy.yaml");
    MM_Proj_File_free(&project);
}
```

`MM_Proj_File_write` creates or replaces the destination. It preserves stored
time strings and YAML MIDI/sample path spellings, emits explicit assignment defaults,
and normalizes the legacy sequence `loop` property to `n_repeats`. It writes all
songs in their stored order, preserving IDs and display names. This API serializes
the file model; it does not save runtime session edits.

The full runtime project is constructed with `MM_Project_init` and released
with `MM_Project_free`. See the matching headers for ownership details.
