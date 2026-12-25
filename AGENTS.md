# Agent instructions

## Authority and guardrails

Agents may edit project source, tests, fixtures, build files, and documentation
as needed to complete the user's task. Read-only review requests remain
read-only. Proceed with routine, reversible work without asking for permission.

**Agents must not commit or push.** Do not run `git commit`, `git push`, create
commits through APIs, or publish repository changes through another service.
Leave all work in the working tree for the user to review and commit. Do not
stage files unless the user specifically requests staging. A request to commit
or push requires the user to explicitly revise this rule first.

Inspect `git status --short` before editing. Preserve existing user changes,
untracked files, and unrelated work. Do not reset, discard, overwrite, or delete
them. Avoid unrelated refactors and generated artifacts. Ask only when scope is
materially ambiguous, an action is destructive, or the environment requires
approval. Do not rewrite these guardrails without a user request.

## Repository map and reading order

MiniMIDI is a C11 terminal MIDI arranger and mono synthesizer. Start with
[README.md](README.md) and [docs/README.md](docs/README.md), then read relevant
source and active change records. Module responsibilities:

| Path | Responsibility |
| --- | --- |
| `src/main.c` | Startup, main loop, cleanup, subsystem lifetimes. |
| `src/midi/` | Standard MIDI File parsing and note events. |
| `src/project/` | YAML model, validation, runtime compilation, wave expressions. |
| `src/audio/` | Synthesis, sequencer, PortAudio, offline rendering. |
| `src/tui/` | ncurses UI, note edits, clipboard, wave editor. |
| `src/common/` | Logging, SPSC queue, shared constants and transport commands. |
| `tests/` | Generated-fixture parser/sequencer tests and atomic capability check. |
| `docs/` | Current behavior, architecture, development, and working process. |
| `changes/` | Active proposals, implementation tasks, and validation evidence. |
| `changes/archive/` | Completed or abandoned change records. |

## Working with changes

Use the lightweight Markdown workflow in [docs/change-workflow.md](docs/change-workflow.md).
No OpenSpec installation, generator, or special command is required.

1. Read relevant active records before starting. A proposal is context, not an
   instruction to implement all of it. Follow the user's requested scope.
2. For features, behavior changes, nontrivial fixes, or architectural refactors,
   create or update one `changes/<verb>-<subject>.md` using
   [changes/TEMPLATE.md](changes/TEMPLATE.md). Record the problem, scope,
   requirements, observable acceptance criteria, plan, and validation strategy
   before implementation. Small typo or mechanical fixes need no record.
3. An explicit implementation request authorizes implementation within that
   scope; no additional proposal approval is required. A planning-only request
   ends at a proposal. Record unresolved questions and reasonable assumptions;
   ask about choices that materially affect the requested outcome.
4. Keep status, tasks, decisions, and actual validation results current as work
   proceeds. Link affected docs, source, and tests. Do not claim unchecked work
   is complete or describe proposed behavior as already available.
5. Update `docs/` with delivered behavior before marking a change completed.
   Report failed or skipped checks, risks, and remaining work honestly.
6. Archive completed records as `changes/archive/YYYY-MM-DD-<slug>.md`, using
   the completion date and preserving decisions and evidence. Archive abandoned
   work with status `abandoned` and a reason. Repair links when moving records.
   Archiving is a file move, never a Git commit or push.

Existing user-created records may use other names. Preserve them unless the
task calls for reorganizing them. Never invent implementation history or create
completed records for work that was not performed.

## Engineering conventions

Use four-space indentation and function braces on their own lines; preserve
nearby style. Public application types/functions use `MM_`; constants use
uppercase snake case. Keep declarations in matching headers and private helpers
`static`. Use fixed-width integer types for MIDI binary values and document
ownership where pointers borrow or transfer storage.

Preserve the SPSC queue contract and callback ownership described in
[docs/audio.md](docs/audio.md). No allocation, I/O, logging, UI calls, or blocking
locks in the render path. Suspend the audio stream before structural edits to
callback-visible data. Transport pause alone does not provide synchronization.

## Validation and handoff

Use [docs/development.md](docs/development.md) to select checks. For C/build
changes, run `make clean && make compile` and `make test`; use `make sanitize`
for memory/lifetime/parser changes and `make lockfree-check` for atomic changes.
Treat new compiler warnings as defects. Test relevant TUI/audio paths manually
when terminal and audio access are available; report unavailable checks.
Documentation-only changes need link, command, and source-consistency checks,
not an obligatory rebuild. Add meaningful regression tests for behavior fixes.

Do not add binaries, objects, logs, or generated test output to the deliverable.
Finish with a concise account of changed behavior/files, validation results,
and material limitations. Leave committing and pushing to the user.
