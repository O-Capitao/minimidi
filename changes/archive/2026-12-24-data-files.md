# A change in the config data layout
The input config file currently represents all the data needed to reproduce / work in a song.
I want to change this so that the input file actually contains the defintions for a number of songs.
So the new config data yaml file format should be:

```yaml
name: PROJECT-NAME
sample_rate: 
ppqn: 
wave_shapes:
    WAVE: (wave shape object as is)
songs:
    intro_screen:
        name: 
        tempo:
        beat_per_bar:
        track_config:
            TRACK: (track config object as is)
        sequences:
            - (sequence objects as is)
```

## UI Changes
Navigating between songs when viewing the project in the minimidi TUI should be possible when the UI is in READ mode by pressing "G" (or shift + g) - a modal should appear showing a list of the songs contained in the file and one item is selectable by moving the arrows up and down and pressing Enter. The modal can be escaped using Esc.

## Test file
Make a test file to test the changes, generate a project with 3 songs similar to what is in `chiptune_wave_shapes.yaml`.

## Implementation record

Status: completed
Created: 2026-12-19
Updated: 2026-12-24

### Scope and acceptance criteria

- [x] Parse and serialize ordered, nonempty `songs` mappings with unique IDs;
  each song requires name, tempo, beat_per_bar, track_config, and sequences.
- [x] Keep name, sample_rate, ppqn, and optional wave_shapes at project scope;
  validate song properties and track references independently.
- [x] Compile all songs, share MIDI/wave resources, and initially select the first.
- [x] In READ, G opens a scrolling song selector; Up/Down selects, Enter switches,
  and Esc cancels. EDIT/PUNCH do not open it. Switching starts paused at sequence
  one, resets pane/cursor state, and retains each song's session edits.
- [x] Supply a three-song example using the existing wave-shape example's MIDI
  material, migrate bundled projects, and document the new schema and controls.
- [x] Cover parsing, round trips, rejected input, runtime isolation, and audio
  switching with regression tests; run required build/test/sanitizer checks.

### Design and plan

1. Split the file model into project-wide resources and owned song records;
   parse song nodes after shared properties, regardless of YAML property order.
2. Compile owned runtime song arrays while keeping active-song views for the
   existing sequencer/editors. Shared cached MIDI stays immutable; edited clips
   retain private storage. Free every song before shared resources.
3. Switch the audio engine only with its stream stopped; drain obsolete commands,
   reset transport/oscillators/publication, then restart the stream. Store tempo,
   mixer gains, and applied wave editors per song for the session.
4. Add the modal, examples, tests, and current documentation.

Affected areas: [file model](../../src/project/minimidi-proj-file.h),
[runtime](../../src/project/minimidi-proj.h), [audio](../../src/audio/minimidi-audio.c),
[TUI](../../src/tui/minimidi-tui.c), [library tests](../../tests/test_suite.c), [TUI tests](../../tests/test_tui.c),
[configuration](../../docs/configuration.md), [controls](../../docs/controls.md).

### Decisions

- 2026-12-24: Use the exact new keys `track_config` and `sequences`. The old flat
  schema is replaced; bundled examples and tests will be migrated. Wave shapes
  remain optional, preserving primitive-only projects. Song IDs and names must
  be nonempty; IDs are unique, while display names may repeat.
- 2026-12-24: Song order follows YAML mapping order. Selecting the current song
  closes the modal without rewinding. Esc leaves playback and position intact.
- 2026-12-24: The requested three-song test project organizes existing MIDI
  assignments; no new musical material is composed.

### Validation strategy

Run `make clean && make compile`, `make test`, `make sanitize`, and
`make lockfree-check` (audio switching resets existing atomics). Exercise TUI
selection/cancellation, READ-only gating, and switching between track counts
using a terminal/offline engine when possible. Check documentation links and
sample project loading. Report audio-device limitations explicitly.

### Tasks and actual results

- [x] File/runtime/audio implementation.
- [x] TUI selector and session ownership.
- [x] Examples and regression tests.
- [x] Documentation and validation; archive on completion.

### Validation results (2026-12-24)

- `make clean && make compile`: passed with no compiler warnings.
- `make test`: passed, 20,450 library checks and 396 ncurses TUI checks, zero
  failures. Tests load every bundled project, including the three-song example.
- `make sanitize`: passed both suites with ASan/UBSan, zero failures or sanitizer
  reports; leak detection disabled by the existing target.
- `make lockfree-check`: passed; all checked atomic types are lock-free.
- TUI automation exercises real ncurses windows with captured output and injected
  keys on an offline engine: visible song names/IDs and highlighted rows,
  scrolling through 40 songs, Enter/Esc, same-song selection, lowercase g,
  READ-only gating, pending seeks, track-count changes, minimum 40x12 resize,
  and retention/isolation of note, tempo, gain, and applied wave edits.
- Markdown relative-link check and `git diff --check`: passed.
- Live PortAudio playback/stop/restart and visual inspection in a terminal
  emulator: not run. This environment has no `/dev/snd`; offline rendering and
  captured ncurses tests do not establish device behavior or audible quality.
- Build artifacts removed with `make clean` after validation.

### Completion and follow-up

Delivered the requested multi-song schema, READ-mode selector, shared resources,
session preservation, migrated examples, and [three-song test project](../../chiptune_songs.yaml).
Current behavior and migration instructions are in `docs/`. No feature work is
pending within this scope. A live-device smoke test remains recommended on the
user's system. Existing unrelated working-tree changes were preserved; no files
were staged and no commits or pushes were made.

