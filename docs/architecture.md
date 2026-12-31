# Architecture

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
| `minimidi-sample.[ch]` | Loads and validates WAV data, downmixes, trims, resamples pitch/rate, and applies fades before playback. |
| `minimidi-proj.[ch]` | Compiles the file model into playback-ready sequences and clips, caches each distinct MIDI file, rescales durations, sorts clips, and rejects invalid arrangements. |
| `minimidi-audio.[ch]` | Advances the sequence timeline in the PortAudio callback, consumes transport commands, dispatches MIDI notes, synthesizes each track, and mixes mono audio. It also exposes an offline renderer. |
| `minimidi-tui.[ch]` | Draws the active sequence as a piano roll, follows the playhead, and sends transport commands. |
| `minimidi-rb.[ch]` | Implements the fixed-capacity single-producer/single-consumer command queue shared by the UI and audio callback. |
| `minimidi-log.[ch]` | Writes diagnostics to `minimidi.log`. |

All songs and their shared resources are fully loaded before audio starts. Event
edits and wave configuration changes suspend the audio callback while updating
runtime data. The UI sends transport commands through the ring buffer and updates
tempo and track gains through atomics. The callback publishes time, sequence,
tick, playback state, and output peak level through atomics for the UI to read.

## Startup and ownership

`main.c` requires exactly one project path, initializes `minimidi.log`, compiles
an `MM_Project`, creates a 64-command queue, initializes audio, and initializes
the TUI. The main thread runs `MM_TUI_step` until quit or failure. Cleanup stops
and destroys audio before destroying the TUI, command queue, and project, then
closes logging. Usage errors return 2; initialization/runtime failures return 1.

The runtime project owns the parsed file model, cached MIDI data, compiled
wavetables, preprocessed sample buffers, and an array of `MM_Song` records. Each song owns its sequence and
track arrays and retains its session tempo and track settings. `song`,
`sequence_arr`, and `tracks_arr` on `MM_Project` are borrowed views of the selected
song; selecting a song updates those views. Named wavetables, processed samples, and cached MIDI are
shared across songs. Each sampler track owns its session pad gains; audio owns
fixed arrays of voice cursors. Names and configuration pointers in runtime objects can borrow storage from the file model; keep it alive until runtime
cleanup. Ordinary clips borrow cached MIDI and converted event ticks. Edited
clips use `owns_midi` to distinguish their private event and tick storage. Free
projects through `MM_Project_free`, rather than freeing borrowed members.

## Editing boundaries

`src/tui/minimidi-edit.[ch]` implements note lookup, insertion, deletion,
replacement, and clipboard operations. `src/tui/minimidi-wave.[ch]` implements
wave drafts and previews. These are separate from transport rendering and YAML
serialization. The TUI suspends the PortAudio stream around structural edits.
Tempo and gain adjustments use atomics instead. See [audio](audio.md) for the
threading contract and [controls](controls.md) for user-visible edit behavior.

Song selection uses `MM_AudioEngine_select_song` on the main thread with the
PortAudio stream stopped. It saves the outgoing tempo and gains, clears stale
commands, selects the runtime song, resets oscillators and transport, and
publishes a paused position at sequence zero. The TUI resets pane state and then
restarts the stream. Its per-song wave editors own any session wavetables until
TUI destruction, after audio destruction. See [audio](audio.md) for the contract.

## Current limits

Each song has at most four logical tracks, with one active oscillator per synth track
or overlapping one-shot pads per sampler track, and one tempo for its arrangement. Output is mono and only one song plays at a
time. Session edits are not saved to disk.
Future work belongs in `changes/`; this document describes the current code.
