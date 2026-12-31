# Add gothic chiptune test project

Status: completed
Created: 2026-12-31
Updated: 2026-12-31

## Problem and intended outcome

Repeat the three-song composition/TUI exercise with a more gothic sound.
Create an additional playable project with new melodies, minor/modal harmony,
driving low-register bass, colder organ/bell wave colors, and darker drum grooves.

## Scope and non-goals

Add `gothic_test.yaml`, required original MIDI inputs and their deterministic
standard-library composition script, plus documentation. Preserve the previous
chiptune project and all unrelated working-tree changes. No engine/TUI/build
implementation changes, external music, or new sample recordings.

## Requirements and acceptance criteria

- [x] Three original multipart songs with recurring hooks, contrasting sections,
      transitions, and finite endings; one song uses a different meter.
- [x] Four tracks per song: monophonic bass, lead, organ/arpeggio, and drums.
      Each drumtrack uses the original four requested WAVs, including both hats.
- [x] Gothic character comes from newly composed minor/Phrygian/harmonic-minor
      material, restrained melody registers, ostinatos, and distinct drum grooves.
- [x] Nine complex nested wave patches, sixteen processed sample variants, and
      sixteen-pad kits provide substantial configuration/TUI editing coverage.
- [x] Actual runtime loading and full offline rendering pass, with all sections
      audible, finite output, mapped drum events, and no clipping.
- [x] Document launch, song forms, controls, limitations, and regeneration.

## Design and affected areas

Follow the existing [configuration](../../docs/configuration.md) and
[audio constraints](../../docs/audio.md): three single-oscillator synths plus one
polyphonic sampler track, no velocity dynamics, envelopes, delay, or reverb.
Compose directly in the requested MIDI/YAML workflow. Use low sustained tones,
phrased ostinatos, and static nested harmonic expressions for the desired color.
All MIDI/sample paths resolve relative to the YAML file. MIDI assets are project
inputs, not generated test output.

## Implementation tasks

- [x] Inspect the existing score, working tree, and relevant schema constraints.
- [x] Compose three new songs, patches, sample settings, and arrangements.
- [x] Generate the YAML/MIDI and verify reproducibility and asset references.
- [x] Run real-loader, complete-render, and targeted ncurses checks.
- [x] Update documentation, record evidence, and archive this record.

## Validation strategy

Use the temporary real-loader/offline renderer and ncurses harnesses from the
previous exercise, adapting expectations if necessary. Check complete sample
counts, monophonic note pairing, pad mapping/usage, per-section signal, wave
finiteness, and pre-clamp peak. Run existing tests, compare regeneration hashes,
and check links/whitespace. Live listening requires an audio device; report
unavailable checks explicitly.

## Decisions and open questions

- 2026-12-31: Create a separate gothic project so both sets remain available.
  Write new hooks and grooves rather than merely transpose the previous songs.
  Preserve the familiar base pad bindings `k`/`s`/`h`/`o`.
- 2026-12-31: Use dedicated four-bar MIDI clips for builds so later-bar tom/roll
  variations remain audible. Other drum sections use two-bar grooves looped
  through longer windows plus a distinct last-bar fill. Keep the final chorus
  answer an octave lower and use sustained tonic codas/endings.

## Validation results

All checks ran on 2026-12-31. This task did not alter application C, build files,
existing tests, previous scores, or source WAVs.

- `python3 gothic_test/compose.py`: generated the 2,061-line
  [project](../../gothic_test.yaml) and 154 required MIDI assets. Invoking the
  absolute script path from `/tmp` regenerated all 155 output files byte for
  byte. All 267 MIDI references resolve; every generated MIDI is referenced.
  Sample-path verification found exactly the four requested existing WAV paths.
  Hashes of the previous score were unchanged during regeneration.
- `/tmp/minimidi-score-check gothic_test.yaml`: reused the temporary harness
  built for the previous exercise against the unchanged current C sources.
  Loaded three songs, sixteen processed samples, nine finite nonzero wave tables,
  and 154 cached MIDI files. Every synth clip had monophonic paired notes; every
  drum note was mapped and all sixteen pads were used in each song. Every one of
  the 48 sections produced signal. Each song finished at its exact expected
  sample count; no nonfinite output or clipped samples occurred.

  | Song | Sections / assignments | Duration | Pre-clamp peak |
  | --- | --- | --- | --- |
  | Velvet Circuit | 16 / 89 | 178.182 s | 0.7045 (-3.04 dBFS) |
  | Black Glass Procession | 16 / 89 | 182.222 s | 0.6724 (-3.45 dBFS) |
  | Cathedral Static | 16 / 89 | 127.826 s | 0.6095 (-4.30 dBFS) |

- `/tmp/minimidi-score-tui-check gothic_test.yaml`: reused the real-ncurses,
  injected-key/offline-audio harness; passed 806 key dispatches across all songs,
  sections, wave components, and sixteen pads, including pad scrolling/gain edits
  at 100×40 and 40×12.
- `make test`: passed 21,223 parser/project/queue/audio checks and 518 TUI checks,
  with zero failures. Invalid-input diagnostics were expected test output.
- `make compile`: successful, already up to date. No C/build changes required a
  clean rebuild or sanitizer/atomic-specific checks for this score.
- Documentation relative-link checks and `git diff --check`: passed.
- Live listening, PortAudio device playback, and terminal-emulator visual
  inspection: not run, because `/dev/snd` is unavailable. The musical direction
  is established by the score/patches; offline checks do not establish
  subjective musical quality or live device compatibility.

## Completion and follow-up

Delivered three new gothic chiptunes, about 8:08 total, with 48 finite sections,
267 assignments, nine complex wave patches, and three sixteen-pad drum kits.
The self-contained [composition script](../../gothic_test/compose.py) uses only
Python's standard library. The [guide](../../docs/gothic-test.md) covers musical
forms, patches, samples, pad mappings, TUI checks, and regeneration; the project
README and documentation index link to it. Live listening remains for the user's
local rehearsal. All work remains unstaged/uncommitted in the working tree.
