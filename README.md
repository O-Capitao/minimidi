# MiniMIDI

MiniMIDI is a small, terminal-based MIDI arranger and software synthesizer
written in C. A YAML project describes a set of synth tracks and an ordered
arrangement of Standard MIDI Files. MiniMIDI loads that arrangement, renders
each logical track with a simple oscillator, and provides playback and piano
roll navigation through an ncurses interface.

The current engine is intentionally compact: projects have at most four
tracks, each track is monophonic, and MIDI note events drive square, triangle,
or sine oscillators. Project tempo controls the whole arrangement.

## Features

- YAML project files with strict schema and range validation
- Standard MIDI File format 0 and format 1 input
- Per-track waveform and gain controls
- Multiple named sequences, finite repeats, and infinite repeats
- Timed, optionally looping MIDI clips
- Automatic MIDI path resolution relative to the project file
- PPQN conversion between source MIDI files and the project timeline
- Real-time mono audio through PortAudio
- Responsive ncurses piano-roll view and transport controls
- YAML read/write API and an offline render path used by the tests

## Architecture

MiniMIDI separates file parsing from the runtime arrangement and keeps the UI
off the real-time audio path.

```text
 PROJECT.yaml                         .MID files
      |                                   |
      v                                   v
 libyaml parser                    MIDI parser
 minimidi-proj-file.[ch]           minimidi.[ch]
      |                                   |
      +--------> runtime compiler <-------+
                 minimidi-proj.[ch]
                         |
                         v
                   runtime project
                    /           \
                   v             v
          ncurses UI          PortAudio callback
        minimidi-tui.[ch]     minimidi-audio.[ch]
                   |             |
                   +-- commands ->|  lock-free ring buffer
                   |<- status ----+  atomic snapshots
```

The main components are:

| Component | Responsibility |
| --- | --- |
| `src/main.c` | Owns startup, shutdown, the main UI loop, and subsystem lifetimes. |
| `minimidi-proj-file.[ch]` | Reads, validates, and writes YAML. It retains the source spelling of time values and MIDI paths while also calculating ticks and resolved paths. |
| `minimidi.[ch]` | Parses SMF headers and tracks, flattens MIDI tracks into a tick-sorted note-event array, and pairs note-on/note-off events for display. |
| `minimidi-proj.[ch]` | Compiles the file model into playback-ready sequences and clips, caches each distinct MIDI file, rescales durations, sorts clips, and rejects invalid arrangements. |
| `minimidi-audio.[ch]` | Advances the sequence timeline in the PortAudio callback, consumes transport commands, dispatches MIDI notes, synthesizes each track, and mixes mono audio. It also exposes an offline renderer. |
| `minimidi-tui.[ch]` | Draws the active sequence as a piano roll, follows the playhead, and sends transport commands. |
| `minimidi-rb.[ch]` | Implements the fixed-capacity single-producer/single-consumer command queue shared by the UI and audio callback. |
| `minimidi-log.[ch]` | Writes diagnostics to `minimidi.log`. |

Project data is fully loaded before audio starts. Event edits and wave
configuration changes suspend the audio callback while updating runtime data.
The UI sends transport commands through the ring buffer and updates tempo and track gains through atomics. The callback publishes time, sequence,
tick, playback state, and output peak level through atomics for the UI to read.

## Requirements

- A C11 compiler (GCC is the default)
- `make` and `pkg-config`
- ncurses and panel development files
- PortAudio development files
- libyaml development files
- A terminal at least 40 columns by 12 rows
- A working default audio output device

The Makefile looks up these pkg-config modules:
`portaudio-2.0`, `ncurses`, `panel`, and `yaml-0.1`.

## Build and run

```sh
make compile
./minimidi test_proj.yaml
```

The executable accepts exactly one argument: the path to a YAML project.
MiniMIDI starts stopped at the beginning of the first sequence. Diagnostics
are printed to standard error and written to `minimidi.log` in the current
working directory.

Other useful targets are:

```sh
make test       # build and run the automated parser/sequencer tests
make sanitize   # run the tests with AddressSanitizer and UBSan
make clean      # remove the executable, objects, and test binary
```

For a manual end-to-end check, run `make clean && make compile`, launch
`./minimidi test_proj.yaml`, and exercise playback and the TUI controls.

## Project input

A project is a YAML mapping with seven required top-level properties. Unknown
or duplicate properties are rejected.

```yaml
name: "My Project"
tempo: 120
sample_rate: 44100
ppqn: 960
beat_per_bar: 4

track-config:
  bass:
    wave: SQUARE
    gain: 0.80
  lead:
    wave: TRIANGLE
    gain: 0.60

sequence:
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

  - name: "verse"
    length: "4B"
    n_repeats: 4
    tracks:
      bass:
        - midi: "midi_test_003.MID"
          start: "0"
          loop: true
          length: "4B"
```

### Project properties

| Property | Meaning and validation |
| --- | --- |
| `name` | Non-empty project name displayed by the TUI. |
| `tempo` | Project tempo in BPM, from 1 through 500. MIDI tempo events do not override it. |
| `sample_rate` | PortAudio output rate, from 8,000 through 384,000 Hz. The default output device must support the selected rate. |
| `ppqn` | Project ticks per quarter note, from 1 through 32,767. |
| `beat_per_bar` | Beats per bar, from 1 through 32. This is used to convert `B` time components; the engine otherwise assumes a quarter-note beat. |
| `track-config` | Mapping of one to four unique logical track names to synth settings. |
| `sequence` | Non-empty list of named arrangement sections, played in YAML order. Sequence names must be unique. |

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

Each key below `tracks` must exactly match a name in `track-config` and maps to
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

- `B` means bars and uses `beat_per_bar`.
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

## MIDI input and playback behavior

MiniMIDI accepts Standard MIDI Files with:

- format 0 or format 1 headers;
- metrical PPQN timing; and
- one or more `MTrk` chunks.

Format 1 tracks are flattened into one event stream and sorted by absolute
tick. If note-off and note-on events share a tick, note-off is processed first.
Source ticks are rescaled to the project PPQN, while project `tempo` determines
wall-clock playback. SMPTE time divisions and format 2 files are rejected.

Only note-on and note-off messages affect synthesis. A note-on with velocity
zero is treated as note-off. Other channel messages, meta events (including
tempo changes), and SysEx data are skipped. Their timing still contributes to
the source track duration.

There is one oscillator per logical project track, so playback is monophonic
within that track even if its MIDI contains chords or multiple channels. The
latest note-on becomes active; a note-off silences it only when it matches the
currently active note. Velocity, program changes, controllers, pitch bend,
aftertouch, envelopes, and instruments are not modeled.

The audio callback mixes all configured tracks into a single floating-point
mono channel and clamps the result to `[-1.0, 1.0]`. The mixer screen shows a
vertical peak meter in dBFS, measured on the mixed signal before that clamp, so
readings above 0 dBFS indicate that the mix is being clipped. The meter uses
green below -12 dBFS, yellow from -12 to -3 dBFS, and red at -3 dBFS and above.
At a sequence boundary the engine either restarts the sequence, advances to
the next one, or stops after the last finite sequence. Pressing play after the
complete arrangement has ended rewinds first.

Distinct MIDI paths are cached in the runtime project, so reusing a file in
multiple assignments does not parse or store it more than once.

## TUI controls

MiniMIDI opens to a splash screen. Press any key to enter READ mode with
playback paused and the time cursor at the start of the first sequence.
The top pane shows track 1 and has focus. Additional panes show subsequent
tracks when there is enough terminal space.

The controls below are the official keyboard map. Commands use ordinary
keys and the terminal's standard arrow and function keys.

The lower-right corner shows the current mode in bold. EDIT uses red text,
PUNCH uses purple text, and READ uses the standard footer text color.
The label gains `(dirty)` after a committed MIDI, wave, tempo, or gain edit.
The marker remains for the rest of the session. Navigation, canceled entries,
and unchanged settings leave a clean session clean.

### READ and EDIT

| Action | READ | EDIT |
| --- | --- | --- |
| Play or pause from the time cursor | Space | — |
| Enter or leave EDIT | `e` enters EDIT | `e` or Esc returns to READ |
| Select an event for editing | — | Space enters PUNCH |
| Copy the note under the cursor | — | `c` |
| Paste the clipboard note at the cursor | — | `v` |
| Pan the view | Arrows | — |
| Move the cursor | — | Arrows |
| Zoom in or out | `+` / `-` | Same |
| Focus the next or previous pane | Tab / Shift+Tab | Same |
| Load a track into the focused pane | `1`–`4` | Same |
| Previous or next sequence | `[` / `]` | Same |
| Go to a specific sequence | `g`, type number, Enter | Same |
| Open mixer | `m` | Same |
| Set tempo | `t` | Same |
| Configure the focused track's wave | `w` | Same |
| Show help for the current mode | `?` or F1 | Same |
| Move time cursor to sequence start | Home | Same |
| Stop playback and return to sequence start | `s` | — |
| Quit | `q` | `q` |

Entering EDIT pauses playback and preserves the time cursor. Leaving EDIT
preserves the position where editing ended, so Space in READ plays from there.
Home returns to the start of the current sequence and preserves playback state.

In READ, Left/Right pans by one bar and Up/Down pans by one semitone.
Panning changes the view while the time cursor keeps its position.
In EDIT, Left/Right moves the time cursor by one grid step and Up/Down moves
the pitch cursor by one semitone. Zoom determines the size of a grid step.
The view scrolls to keep the edit cursor visible.

The EDIT pitch cursor starts on an event intersecting the time cursor.
Otherwise it uses the next note on the focused track, or A4 if there is no
remaining note. The horizontal pitch guide runs beneath the displayed notes.

Tab and Shift+Tab cycle through visible panes, wrapping at either end.
Track numbers choose which track appears in the focused pane.
Sequence numbers start at 1. The `g` prompt supports multiple digits,
Backspace edits the number, and Esc cancels. Sequence selection places the
cursor at the selected sequence's start and preserves playback state.

### Note clipboard

In EDIT, `c` copies the note intersecting both the cursor's time and pitch.
In PUNCH, `c` copies the selected note, including its current edits.
Copying from the middle of a note stores the whole selected note's duration.

In EDIT, `v` adds a new note at the cursor's time and pitch using the copied
duration, MIDI channel, velocity, and release velocity. It stays in EDIT
with the cursor in place and leaves existing notes present, allowing repeated
pastes. Duration is shortened to fit the destination clip or loop boundary.
Pasting into empty space creates an editable clip when needed.

The clipboard stores a value snapshot shared across tracks, panes, and
sequences for the current session. Changing or deleting the source note
leaves the snapshot intact. Copying empty space keeps the previous clipboard
contents and beeps. Pasting an empty clipboard beeps.
Copy leaves the dirty flag unchanged, and a successful paste marks it dirty.

### PUNCH

Press Space in EDIT to select the event under the cursor and enter PUNCH.
The selected event is highlighted. Pressing Space over empty space creates
a note one grid step long, limited by the available clip or sequence space.

| Action | Keys |
| --- | --- |
| Copy the selected note | `c` |
| Move cursor within the selected event | Left / Right |
| Move event backward or forward by one grid step | `h` / `l` |
| Move event down or up one semitone | `j` / `k` |
| Remove the event portion before the cursor | `s`, then Left |
| Remove the event portion after the cursor | `s`, then Right |
| Resize the event shorter by one grid step | `r`, then Left |
| Resize the event longer by one grid step | `r`, then Right |
| Delete the selected note and return to EDIT | Delete or Backspace |
| Quit | `q` |
| Finish editing and return to EDIT | Esc |
| Show PUNCH help | `?` or F1 |

Trimming and resizing use two-key sequences. Resizing moves the event's end,
preserving its start and pitch, with a minimum duration of one tick.
If shortening would leave the cursor outside the event, the cursor moves to
the event's last tick. Event movement and resizing stay within the
clip's reserved window, or within the current repetition for a looping clip.
Pitch stays within MIDI notes 0–127. Editing a looping clip changes its source
event, so that edit appears in every repetition of the clip.
Delete or Backspace removes the selected note and its paired note-off event,
marks the session dirty, and returns to EDIT at the same time and pitch.
Deleting from a looping clip removes that source note from all its repetitions.
Esc from PUNCH returns to EDIT. A second Esc returns to READ.

### Mixer and configuration

| Action | Keys |
| --- | --- |
| Select track in mixer | Left / Right, or `1`–`4` |
| Adjust selected track gain | Up / Down |
| Close mixer | `m` or Esc |
| Open tempo entry | `t` |
| Open selected track's wave configuration | `w` |
| Select a configuration field | Up / Down |
| Adjust a field or choose an option | Left / Right |
| Enter a numeric value | Type the value, then Enter |
| Apply and close wave configuration | Enter when no value is being entered |
| Cancel a pending entry or close a dialog | Esc |

The mixer adjusts gain in 1 dB steps from -60 dB (mute) through +6 dB.
Tempo entry accepts 20–300 BPM. Enter applies a valid tempo and closes the
entry, and Esc cancels. Backspace edits numeric entries.

Wave configuration starts with the selected track's current settings.
Choose a built-in or named preset, select a component, and adjust its type,
amplitude, frequency multiplier, phase, or waveform-specific parameters.
Within this dialog, `a` adds a component and `d` removes the selected
operation's last child. A numeric entry takes one Enter to accept the value
and a second Enter to apply the complete configuration and close the dialog.
Esc first cancels a pending numeric entry. With no pending entry, Esc closes
the dialog and discards its changes.

Help shows commands for READ, EDIT, PUNCH, or the mixer as appropriate.
Esc, `?`, or F1 closes help and returns to the previous view.
Resizing the terminal cancels an open wave draft and recreates the windows.
Terminals smaller than 40 columns by 12 rows show a size warning.

MIDI edits, wave changes, tempo, and gain changes last for the current session.
Saving session edits to MIDI or YAML files is planned for later.

## YAML library API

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
and normalizes the legacy sequence `loop` property to `n_repeats`.

The full runtime project is constructed with `MM_Project_init` and released
with `MM_Project_free`. See the matching headers for ownership details.

## Optional MIDI inspection helper

`easylivin/midiinfo.py` can print decoded fixture events. It requires Python 3
and the third-party `mido` package:

```sh
python3 easylivin/midiinfo.py bassline1.MID
```
