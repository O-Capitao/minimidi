# Black Velvet ROM: gothic chiptune TUI project

```sh
make compile
./minimidi gothic_test.yaml
```

Dismiss the splash screen and press Space to play. Use `G` in READ to select
another song. All arrangements finish; song changes start the selected song
paused. The project uses 44,100 Hz and 960 PPQN.

| Song | Character | Tempo/meter | Form | Duration |
| --- | --- | --- | --- | --- |
| Velvet Circuit | E-minor post-punk motor bass, descending reed hook, cold organ figures | 132 BPM, 4/4 | 16 sections, 98 bars | 2:58 |
| Black Glass Procession | D-Phrygian melody, half-time verses, industrial dance hooks, tom ritual | 108 BPM, 4/4 | 16 sections, 82 bars | 3:02 |
| Cathedral Static | C-sharp harmonic-minor waltz, dominant tension, organ ostinatos | 138 BPM, 3/4 | 16 sections, 98 bars | 2:08 |

These are three new original compositions. The earlier
[Cartridge Overload project](chiptune-test.md) remains available separately.

## Musical and configuration details

The [2,061-line project](../gothic_test.yaml) contains 48 sequences, 267 MIDI
assignments, nine nested wave patches, sixteen processed sample resources, and
three sixteen-pad kits. Its [154 MIDI inputs](../gothic_test/) are included.
Each song has four tracks: `bass`, `lead`, `organ`, `drums`.

Each arrangement moves through an atmospheric opening, bass entrance, verse,
lift, hook, turnaround, verse reply, contrasting lift, hook reprise, breakdown,
bridge, build, solo, final hook, coda, and tonic ending. Velvet and Cathedral
repeat their first and final eight-bar hook sections twice. All repeats are
finite. The final hook's second half answers an octave lower.

Longer melody gates, lower registers, repeated bass notes, minor thirds,
Phrygian flat seconds, and harmonic-minor leading tones give the score its darker
character. The drum parts change with the song: driving eighths in Velvet,
half-time verses opening into four-on-the-floor hooks in Procession, and a
three-beat pulse in Cathedral. Separate fill clips introduce pitched toms,
metallic snares, ghost hits, and low hat washes. Builds use dedicated four-bar
drum sources so the accelerating rolls reach their final bars.

The bass patches combine a sine foundation, tilted triangle, balanced narrow
pulses, and nested harmonic products. The reed leads combine a stronger low
fundamental with pulse notches and small bell-like partials. The organ patches
use drawbar-style sine harmonics, triangle color, and a deeper sum/product tree.
Each song has its own three named patches and sampler kit. These are static
wavetable colors; the project uses the engine's existing mono output and
single-oscillator synths. Reverb, delay, chorus, and time-varying envelopes are
not part of these definitions. Synth harmony is arpeggiated rather than chordal.

All sixteen sample variants derive from the same four recordings:

- `samples/KICK 02 1.WAV`
- `samples/SNARE 09.WAV`
- `samples/CLOSEDHH 05 2.WAV`
- `samples/OPENHH 05.WAV`

Base kick, snare, and hats are pitched down. Variants add shorter punchy hits,
sub kicks, ghost snares, metallic snares, tom-like kick transpositions, trimmed
snare tails, clicks, and longer low washes. Processing exercises pitch, trims,
fades, and all three fade curves. All sixteen pads are used in each song.
Pad gains provide ghost-note dynamics; MIDI velocity does not affect playback.
The two hats remain independent one-shots without a choke group.

MIDI and sample paths resolve relative to the YAML file. Source MIDI resolutions
are 480, 960, and 240 PPQN respectively, with exact end-of-track timing to retain
trailing rests. Arrangements include empty lead lanes, adjacent clips, two-bar
drum sources looped through longer windows, separate last-bar fills, and an
organ entrance at `1b120t`.

## Pads and hands-on checks

In READ, press `4` to select drums in the focused pane, then `d` to open MPC.

| Key | MIDI note | Pad |
| --- | --- | --- |
| `k` | C2 | Kick |
| `s` | D2 | Snare |
| `h` | F#2 | Closed hat |
| `o` | Bb2 | Open hat |
| `1` | B1 | Punch kick |
| `2` | E2 | Ghost snare |
| `3` | Ab2 | Dust hat |
| `4` | C#3 | Cut open hat |
| `5` | A1 | Sub kick |
| `6` | Eb2 | Metallic snare |
| `7` | A2 | Hat tick |
| `8` | Eb3 | Low open hat |
| `9` | F2 | Floor tom |
| `0` | G2 | Snare tail |
| `z` | B2 | Hat click |
| `x` | F3 | Low hat wash |

Arrow keys move pad focus; Page Up/Page Down change gain. Esc closes MPC.
Number keys trigger pads while MPC is open. Per-song pad gains are independent.

For a TUI rehearsal:

1. Play complete songs and check the slower verse/hook contrast in Procession,
   the three-beat grid in Cathedral, and each ending. Space replays a finished song.
2. Use `G` while paused and playing; use `g` with section numbers `10`–`16`,
   and `[`/`]` across hooks, fills, and the empty lead lanes.
3. Focus tracks `1`–`3` and open `w`. Walk the Component field through each
   nested tree; adjust phase, tilt, split, or lean, then try canceling and applying.
4. Open MPC on track `4`, audition all pads, scroll to the final pad, change
   gains, switch songs and back, and resize down to 40×12.
5. In EDIT, copy/paste into an empty lead lane, edit the source of a looped
   drum clip, and move/resize notes at clip boundaries. Watch the mixer while
   playing the dense final hooks and builds.

See [controls](controls.md) for precise keys. Session edits last until exit.

## Regeneration and validation

Playback needs only the supplied YAML/MIDI and your four sample recordings.
To regenerate this score independently of the earlier project:

```sh
python3 gothic_test/compose.py
```

The [score script](../gothic_test/compose.py) uses only Python's standard library
and deterministically replaces this score's YAML/MIDI files. Retain any manual
file edits before regeneration.

Complete offline rendering checked every section, monophonic note pairing,
all mapped pads, finite output, exact arrangement completion, and mix peaks
below clipping. A targeted ncurses check visited all songs, sections, patch
components, and pads at 100×40 and 40×12. Live listening and terminal-emulator
appearance still require a usable local audio device and terminal.
