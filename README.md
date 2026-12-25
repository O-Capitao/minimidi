# MiniMIDI

MiniMIDI is a terminal MIDI arranger and software synthesizer written in C11.
YAML projects contain multiple songs that arrange Standard MIDI Files into named
sequences and drive up to four monophonic synth tracks per song. An ncurses
interface provides piano-roll views, transport, note editing, a mixer, and waveform
editing.

The engine supports MIDI formats 0 and 1, per-song tempo, project-wide PPQN
conversion, finite or infinite sequence repeats, looping clips, and mono
PortAudio output.
Tracks use square, triangle, sine, or composed wavetable shapes. Session edits
currently last only until exit; saving them is not implemented.

## Build and run

Install a C11 compiler, make, pkg-config, PortAudio, ncursesw/panelw, libyaml
development files, and the `uthash.h` header, then run:

```sh
make compile
./minimidi chiptune_project.yaml
```

Use a terminal at least 40 columns by 12 rows with a working default audio
device. The example requests 44,000 Hz; choose a supported rate in your project
if your device rejects it. Dismiss the splash screen with any key, use Space
to play/pause, `G` in READ to select a song, `?` for help, and `q` to quit.
Diagnostics go to `minimidi.log`.

```sh
make test            # parser, project, queue, offline audio, and TUI tests
make sanitize        # ASan/UBSan tests; leak detection disabled
make lockfree-check  # host atomic capability diagnostic
make clean           # remove build artifacts
```

See [development](docs/development.md) for dependencies, coverage, and manual
checks, and [configuration](docs/configuration.md) to create a project.
Sample projects include [chiptune_project.yaml](chiptune_project.yaml),
[chiptune_wave_shapes.yaml](chiptune_wave_shapes.yaml),
[splash_screen.yaml](splash_screen.yaml), and the three-song
[chiptune_songs.yaml](chiptune_songs.yaml).

## Documentation and proposed changes

The [documentation index](docs/README.md) covers architecture, configuration,
MIDI/audio behavior, terminal controls, and development.

Substantial work starts with a Markdown record in [changes/](changes/README.md),
using its template. Records capture requirements, acceptance criteria, tasks,
decisions, and validation. Delivered behavior is folded into `docs/`; closed
records move to `changes/archive/`. This lightweight specification workflow
requires no additional tooling. See [the workflow](docs/change-workflow.md).

[AGENTS.md](AGENTS.md) defines agent rules: agents may edit project files to
complete requested work, but must leave commits and pushes to the user.
