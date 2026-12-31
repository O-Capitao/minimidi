# Development and validation

## Requirements and build

Use a C11 compiler (GCC by default), make, pkg-config, and development packages
for PortAudio, ncursesw, panelw, and libyaml. The Makefile queries
`portaudio-2.0 ncursesw panelw yaml-0.1`; if pkg-config yields no libraries it
falls back to explicit linker flags. The project header also includes
`uthash.h`, so that header must be on the compiler's include path.

```sh
make compile
./minimidi chiptune_project.yaml
```

Run from the repository root for these example paths. MIDI paths within a
project resolve relative to the YAML file, not the current directory. The
chiptune example uses 44,000 Hz; the default output device must support that
rate. For custom projects, select a supported rate (commonly 44,100 or 48,000).
The UI needs at least 40 columns by 12 rows and a usable audio device.

The executable takes exactly one argument, starts with a splash screen, then
enters paused READ mode. Runtime diagnostics go to `minimidi.log` in the current
directory; startup failures also print diagnostics on standard error.

## Build targets

| Command | Purpose and limits |
| --- | --- |
| `make compile` | Build `minimidi` with C11, debug symbols, `-Wall -Wextra -Wpedantic`, and dependency files. |
| `make clean` | Remove application objects/dependencies, executable, test executables, and legacy build artifacts covered by the target. |
| `make test` | Build and run `tests/test_suite` and `tests/test_tui`; no audio device needed. |
| `make sanitize` | Clean, rebuild tests with ASan/UBSan, and run them with leak detection disabled. |
| `make lockfree-check` | Build/run the atomic capability diagnostic for the host. |

After sanitizer checks, use a clean build before returning to ordinary builds;
Make does not track compiler flags as dependencies. No formatter or coverage
threshold is configured. Keep changes consistent with nearby C code.

## Automated coverage

`tests/test_suite.c` creates temporary MIDI/YAML fixtures under `/tmp` and
cleans them up. Run from the repository root, since the suite also loads the
bundled YAML projects. It covers time/wave helpers, MIDI acceptance/rejections,
project parsing and YAML round trips, arrangement compilation, multitrack
projects, tick conversions, queue behavior/concurrency, offline audio, and
sequence transitions, multi-song parsing and serialization, shared resources,
independent song timing, and paused audio switching with stale command removal. Sampler checks use
the WAVs in `samples/` plus generated diagnostic fixtures for PCM/float formats,
malformed data, processing, schema validation/round trips, MIDI one-shots,
overlap/retrigger, seeking, paused/live audition, and per-track pad gain state.

`tests/test_tui.c` uses real ncurses windows with captured output and injected
keys, backed by an offline audio engine. It covers the READ song selector,
scrolling, Enter/Esc, EDIT/PUNCH gating, track-count changes, minimum-size resize,
and session MIDI/tempo/gain/wave preservation across songs. MPC tests cover
READ/EDIT/PUNCH gating, pad labels, key conflicts, scrolling at 40×12, grid
navigation, gain edits, song persistence, and resize cancellation. Both executables run
under sanitizers. These checks do not establish terminal emulator rendering,
live PortAudio stop/restart behavior, or audible quality; retain manual checks.

For parser and timing fixes, prefer small generated fixtures with assertions on
observable results. Include error paths, timing boundaries, and cleanup when
relevant. Avoid tests that simply duplicate an implementation's internal steps.

## Manual smoke test

1. Run `make clean && make compile` and `make test` for C changes.
2. Launch `./minimidi chiptune_project.yaml` in a terminal with audio output.
3. Dismiss the splash screen; play, pause, stop, seek, and change sequences.
4. Check pane focus/navigation, zoom, help, tempo, and mixer controls. Run
   `./minimidi chiptune_songs.yaml`; exercise `G`, Up/Down, Enter, and Esc in READ
   while paused and playing, and verify edits persist when switching back.
5. For editor changes, exercise insertion, move/resize/delete, copy/paste,
   canceled and committed wave drafts, and dirty-state behavior.
6. Launch `./minimidi sampler_project.yaml`, press `d`, audition `k`/`s`/`h`,
   focus pads with arrows, adjust gain with Page Up/Page Down, and close with
   Esc. Check pad overlap and audition while paused/playing, then insert sampler
   MIDI notes in EDIT/PUNCH and play them.
7. Resize the terminal, quit, and inspect diagnostics for unexpected errors.

Session edits are currently volatile. Use disposable fixtures if experimenting
with the YAML writer API, which replaces its destination. Consult
[controls](controls.md) for precise key bindings and [configuration](configuration.md)
for file constraints. Historical references to `test_proj.yaml`, `test_output.yaml`,
and `easylivin/midiinfo.py` do not identify files present in this checkout.

## Reporting checks

Record the command, outcome, and relevant environment limits in the change
record. Distinguish passed, failed, and not run checks. Offline rendering cannot
establish device interoperability, terminal usability, or audible quality.
Documentation-only work should check relative links, current commands, and
agreement with source; it does not require rebuilding unchanged C code.
