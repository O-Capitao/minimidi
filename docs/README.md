# Documentation

These pages describe the current implementation. Proposed work lives in
[changes/](../changes/README.md); historical decisions live in its archive.

| Document | Contents |
| --- | --- |
| [Architecture](architecture.md) | Module boundaries, startup, data flow, and ownership. |
| [Configuration](configuration.md) | Multi-song YAML schema, time strings, wave expressions, serialization API. |
| [Audio and MIDI](audio.md) | Supported MIDI, timing, synthesis, transport, threading, offline rendering. |
| [Terminal controls](controls.md) | READ/EDIT/PUNCH, clipboard, mixer, wave drafts, dirty state. |
| [Development](development.md) | Dependencies, build/test targets, coverage limits, manual checks. |
| [Change workflow](change-workflow.md) | Proposals, statuses, implementation, evidence, and archiving. |

Agent permissions and required working practices are defined in
[AGENTS.md](../AGENTS.md). Update these pages alongside delivered behavior;
do not present pending proposals as implemented functionality.
