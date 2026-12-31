# Cartridge Overload: three-song TUI test project

Run from the repository root:

```sh
make compile
./minimidi chiptune_test.yaml
```

Dismiss the splash screen, press Space to play, and use `G` in READ to select
another song. Each song ends normally; selecting another song starts it paused.
The project requests 44,100 Hz and 960 PPQN. Keep the four WAV files in
`samples/`; their paths and the MIDI paths resolve relative to the YAML file.

| Song | Feel | Tempo/meter | Arrangement | Duration |
| --- | --- | --- | --- | --- |
| Neon Sidequest | Bright minor-key rooftop chase, octave answers, fast arpeggios | 154 BPM, 4/4 | 15 sections, 96 bars | 2:30 |
| Midnight Cartridge | F-sharp minor, swung sixteenths, spacious bass and glassy lead | 118 BPM, 4/4 | 14 sections, 76 bars | 2:35 |
| Comet Carousel | D-major arcade waltz, climbing hooks, rapid starfall solo | 174 BPM, 3/4 | 15 sections, 96 bars | 1:39 |

All three are original compositions. Each has an opening, verse and answer,
recurring eight-bar hook, quieter breakdown, contrasting bridge, build, solo,
final hook, and tonic ending. Neon and Comet repeat their first and final hook
sections twice. Every sequence uses finite repeats so the entire form is reachable.

## Resources and arrangement details

The [project](../chiptune_test.yaml) contains 44 sequences and 256 MIDI
assignments backed by 130 distinct MIDI files in [chiptune_test/](../chiptune_test/).
Each song has four tracks in the same order: `bass`, `lead`, `arps`, `drums`.
Synth parts are monophonic, with explicit release gaps; chord harmony comes from
arpeggios. Velocity/CC changes and time-varying envelopes are not simulated by
the engine, so drum ghost notes use separately mapped pads with lower gains.

Nine named wave patches combine sine, triangle, and square primitives in nested
`sum` and `multiply` expressions. They include tilted triangles, narrow pulses,
lean, harmonic multipliers, opposite phases, and negative component amplitudes.
These are static wavetable colors. Each song has its own bass, lead, glass patch,
and sixteen-pad sampler definition, making preset browsing and component editing
substantial without exceeding the four-track limit.

Sixteen processed sample resources derive from exactly these four input files:

- `samples/KICK 02 1.WAV`
- `samples/SNARE 09.WAV`
- `samples/CLOSEDHH 05 2.WAV`
- `samples/OPENHH 05.WAV`

Variants exercise pitch shifts, start/end trims, overlapping sample playback,
and LINEAR/LOG/EXP fades. All sixteen pads are used in each song. Open and closed
hats are independent one-shots; the engine does not model a choke group.

The arrangements include empty lead lanes in openings/breakdowns, adjacent
four-bar melodic clips, two-bar drum sources looped through longer windows,
separate final-bar fills, finite sequence repeats, and an arpeggio entrance at
`1b120t`. Source MIDI resolutions are 480, 960, and 240 PPQN respectively, testing
rescaling into the shared project resolution. End-of-track events retain the
intended loop period, including trailing rests.

## MPC pads

In READ, press `4` to put drums in the focused pane, then `d` to open MPC.
The same pad notes and keys apply to all songs; their gains are stored separately.

| Key | MIDI note | Pad |
| --- | --- | --- |
| `k` | C2 | Kick |
| `s` | D2 | Snare |
| `h` | F#2 | Closed hat |
| `o` | Bb2 | Open hat |
| `1` | B1 | Tight kick |
| `2` | E2 | Ghost snare |
| `3` | Ab2 | Soft closed hat |
| `4` | C#3 | Short open hat |
| `5` | A1 | Sub kick |
| `6` | Eb2 | High snare |
| `7` | A2 | High closed hat |
| `8` | Eb3 | Low open hat |
| `9` | F2 | Pitched kick/tom |
| `0` | G2 | Snare tail |
| `z` | B2 | Hat click |
| `x` | F3 | Open-hat wash |

Arrow keys move pad focus; Page Up/Page Down change gain. Esc closes MPC before
using normal transport or track selection. The number keys trigger pads while
MPC is open. At 40×12 the grid requires scrolling, useful for testing the last row.

## Hands-on rehearsal

1. Play the full arrangements. Check recurring hooks, transitions, fills,
   breakdowns, and finite endings. Press Space after an ending to replay.
2. Use `G` to switch songs while paused and playing. Check tempo/meter and verify
   the third song's three-beat bar grid. Switch back after editing to check
   session preservation.
3. Use `[`/`]` and `g` with a two-digit sequence number. Seek inside drum loops,
   across the separate final-bar fill, and near sequence-repeat boundaries.
4. On tracks `1`–`3`, open `w`, select the Component field, then use Left/Right
   to walk the nested tree. Change a primitive's phase, tilt, split, or lean;
   try both Esc cancellation and Enter application. Browse all nine presets.
5. On track `4`, open `d`, audition the four base samples and all twelve variants,
   scroll to the final pad, change gains, close, and switch songs/back.
6. Enter EDIT with `e`. Try copying/pasting a melody into a silent lead lane,
   editing a source note in a looped drum clip, moving/resizing notes near clip
   boundaries, and zooming into the swung sixteenths.
7. Open `m` and watch peaks while all four tracks play. Adjust gains and tempo,
   exercise help, then resize down to 40×12 with wave/MPC/song dialogs open.

Edits remain in memory until exit. See [controls](controls.md) for precise keys
and [configuration](configuration.md) for the schema.

## Reproduce the score

The assets are included and need no Python at playback time. To regenerate
the score from its authored motifs and arrangement data, run:

```sh
python3 chiptune_test/compose.py
```

The [composition script](../chiptune_test/compose.py) uses only Python's standard
library and writes the YAML and its MIDI assets deterministically. Regeneration
replaces these score files, so retain any manual changes you want beforehand.
