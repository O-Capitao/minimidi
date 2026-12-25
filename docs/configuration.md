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
        wave: SQUARE
        gain: 0.80
      lead:
        wave: TRIANGLE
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
        wave: SIN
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
| `wave_shapes` | Optional mapping of named wave expressions available to every song. |
| `songs` | Required nonempty mapping of unique, nonempty song IDs to song definitions, in selection order. |

### Song properties

| Property | Meaning and validation |
| --- | --- |
| `name` | Required nonempty display name. IDs identify songs; display names may repeat. |
| `tempo` | Required song tempo in BPM, from 1 through 500. MIDI tempo events do not override it. |
| `beat_per_bar` | Required beats per bar, from 1 through 32, used to convert `B` time components in this song. The engine otherwise assumes a quarter-note beat. |
| `track_config` | Required mapping of one to four unique logical track names to synth settings. |
| `sequences` | Required nonempty list of arrangement sections, played in YAML order. Sequence names must be unique within the song. |

Track and sequence names are local to each song. A song can use different tracks,
tempo, and beats per bar from other songs. All songs compile at startup, so an
invalid arrangement or missing MIDI file in any song prevents loading the project.
Only the selected song plays; reaching its end does not advance to another song.
Use `G` in READ mode to select a song; see [controls](controls.md).

### Migrating a flat project

The former flat schema is no longer accepted. Leave `name`, `sample_rate`,
`ppqn`, and optional `wave_shapes` at the root. Create `songs`, add an ID such as
`main`, and give it a display `name`. Move `tempo` and `beat_per_bar` into that
song, rename `track-config` to `track_config`, and move `sequence` there as
`sequences`. Track settings, sequence objects, assignments, and paths retain
their previous meanings. The bundled projects demonstrate the migrated format;
[`chiptune_songs.yaml`](../chiptune_songs.yaml) contains three songs using the
existing chiptune MIDI material and shared named wave shapes.

Each track configuration supports these properties:

- `wave`: one of the case-sensitive values `SQUARE`, `TRIANGLE`, or `SIN`,
  or a named definition in `wave_shapes`. Defaults to `SQUARE`.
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
remainder of the window is silent. If `length` is omitted, it is the source's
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

## Named wave shapes

`wave_shapes` is an optional top-level mapping. A track's `wave` can name one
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
wave_shapes:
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
time strings and YAML MIDI path spellings, emits explicit assignment defaults,
and normalizes the legacy sequence `loop` property to `n_repeats`. It writes all
songs in their stored order, preserving IDs and display names. This API serializes
the file model; it does not save runtime session edits.

The full runtime project is constructed with `MM_Project_init` and released
with `MM_Project_free`. See the matching headers for ownership details.
