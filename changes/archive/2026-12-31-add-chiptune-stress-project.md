# Add three-song chiptune stress project

Status: completed
Created: 2026-12-31
Updated: 2026-12-31

## Problem and intended outcome

The existing examples are too short and sparse for an extended TUI rehearsal.
Provide three original, complete chiptune arrangements with sampled drums and
complex editable wave expressions in a separate test project.

## Scope and non-goals

Add `chiptune_test.yaml`, its original MIDI score assets and reproducible
standard-library composition script, plus usage documentation. Preserve all
existing modified/untracked work. No engine, UI, parser, or build changes.
The MIDI files are required project inputs, not generated test output.

## Requirements and acceptance criteria

- [x] Exactly three distinct songs, each with a finite multipart arrangement,
      recurring hooks, contrasting sections, transitions, and an ending.
- [x] Each song has four tracks: monophonic bass, lead, arpeggio/countermelody,
      and polyphonic sampled drums using all four requested WAV paths.
- [x] Named wave expressions exercise nested sums/products and all primitive
      parameters; sampler resources exercise pitch, trimming, fades, and pad gains.
- [x] Many named sections, clip boundaries, loops, rests, different tempos,
      and a different meter provide realistic TUI navigation/editing material.
- [x] The actual runtime loader accepts the project, every song renders offline
      to completion, and finite output/mix peaks are checked.
- [x] Document launch command, song forms, pad bindings, and manual TUI checks.

## Design and affected areas

Use the existing schema in [configuration](../../docs/configuration.md) and four-track
limit in [audio](../../docs/audio.md). Relative MIDI/sample paths make the project
load independently of the shell working directory. The supplied sampler WAVs
remain external inputs; do not modify or duplicate them. Original score MIDI
uses only note events and timing metadata supported by the current engine.

## Implementation tasks

- [x] Inspect configuration, existing work, sampler paths, and audio constraints.
- [x] Compose three contrasting songs and generate their MIDI assets.
- [x] Build the detailed YAML resources and arrangements.
- [x] Validate loading, wave tables, clip timing, and complete offline playback.
- [x] Update documentation and record actual results before archiving.

## Validation strategy

Use a temporary C harness outside the repository to initialize the real project
and offline engine, inspect each arrangement, and render all songs at the
configured sample rate. Check completion, per-section signal, nonfinite output,
and pre-clamp peak. Run existing parser/audio/TUI tests. Check generated asset
reproducibility and documentation links. Attempt live TUI/audio only if usable
terminal/audio access exists; record environmental limits explicitly.

## Decisions and open questions

- 2026-12-31: Use a new project rather than overwrite any existing modified
  chiptune example. Compose directly into MIDI/YAML to preserve the requested
  MiniMIDI workflow. Synth parts are monophonic because each track owns one
  oscillator; drums can overlap across pads. Velocity is not used for dynamics.
- 2026-12-31: All sections use finite repeats so later sections remain reachable.
  Extra pad variants reuse only the four requested local WAV files.

## Validation results

All checks below ran on 2026-12-31 against the existing working tree, including
the user's in-progress sampler implementation; application C/build files were
not changed by this task.

- `python3 chiptune_test/compose.py`: wrote the 1,936-line
  [project](../../chiptune_test.yaml) and 130 required MIDI assets. Repeated
  generation produced byte-identical hashes for all 131 output files; all 256
  MIDI assignments reference existing, used assets.
- A temporary C harness in `/tmp/minimidi-score-check.c` compiled the real
  project loader and offline engine with `-Wall -Wextra -Wpedantic` and no
  warnings. `/tmp/minimidi-score-check chiptune_test.yaml` passed: exactly three
  songs, sixteen processed samples, nine finite nonzero wavetables, and 130
  cached MIDI files. Every synth clip is monophonic with paired note-offs;
  every drum event maps to a pad, and all sixteen pads are used in each song.
  All 44 sections produced signal and each arrangement finished at its exact
  expected sample count, with no nonfinite output or clipped samples:

  | Song | Sections / assignments | Duration | Pre-clamp peak |
  | --- | --- | --- | --- |
  | Neon Sidequest | 15 / 87 | 149.611 s | 0.6821 (-3.32 dBFS) |
  | Midnight Cartridge | 14 / 82 | 154.576 s | 0.7180 (-2.88 dBFS) |
  | Comet Carousel | 15 / 87 | 99.310 s | 0.5914 (-4.56 dBFS) |

- `/tmp/minimidi-score-tui-check chiptune_test.yaml`: temporary harness using
  actual ncurses windows, injected keys, and offline audio passed 726 key
  dispatches. Selected all songs, visited every sequence, walked every component
  of all nine wave trees, auditioned all sixteen pads per song, scrolled to the
  last pad and adjusted its gain, at both 100×40 and 40×12 terminal sizes.
- `make test`: parser/project/queue/audio suite passed 21,223 checks; TUI suite
  passed 518 checks. Expected rejection diagnostics came from invalid fixtures.
- `make compile`: successful, already up to date. No C/build changes, so no
  clean rebuild or sanitizer/atomic-specific check was needed for this score.
- Documentation relative-link checks and `git diff --check`: passed.
- Live PortAudio playback/listening and terminal-emulator visual inspection:
  not run; this environment has no `/dev/snd`. Offline tests do not establish
  subjective musical quality or live device compatibility.

## Completion and follow-up

Delivered three original finite songs (about 6:44 total), 44 sections, 256 clip
assignments, nine nested wave patches, and three sixteen-pad kits deriving from
only the requested four WAV files. The deterministic
[score script](../../chiptune_test/compose.py) uses Python's standard library.
[The guide](../../docs/chiptune-test.md) documents launch, song forms, resources,
pad bindings, regeneration, and hands-on TUI rehearsal; README and the docs index
link to it. Existing chiptune examples and sampler/code changes are preserved.
Live listening remains for the user's rehearsal; there are no implementation
changes or commits/pushes in this task.
