# Establish a lightweight specification workflow

Status: completed
Created: 2026-12-19
Updated: 2026-12-19

## Problem and intended outcome

Repository guidance limited agents to advisory work and described obsolete
fixtures and testing practices. The user requested editable project files,
a prohibition on committing/pushing, detailed documentation, and a Markdown
change workflow with archived records.

## Scope and non-goals

Rework agent instructions, reorganize the README into a quick start, document
current behavior under `docs/`, and add a change template and archive structure.
Application code, build behavior, fixture contents, and session persistence
are outside scope. No OpenSpec dependency or format compatibility is introduced.

## Requirements and acceptance criteria

- [x] Agents can edit project files within requested scope; commits and pushes are forbidden.
- [x] Current architecture, configuration, audio/MIDI, controls, and development practices are documented.
- [x] Change records have a template, statuses, acceptance criteria, validation evidence, and archive rules.
- [x] Documentation uses current build targets and available example projects.
- [x] Existing unrelated files and the empty user-created change record are preserved.

## Design and affected areas

[AGENTS.md](../../AGENTS.md) defines permissions and required practice.
[The documentation index](../../docs/README.md) links the current reference.
[The workflow](../../docs/change-workflow.md) separates current behavior from
proposals and historical evidence. [The template](../TEMPLATE.md) keeps each
proposal in one Markdown file.

## Implementation tasks

- [x] Inspect source, headers, Makefile, tests, and existing documentation.
- [x] Rewrite agent rules and introduce the change lifecycle.
- [x] Move detailed reference material into docs and add missing source-backed detail.
- [x] Add template, indexes, archive, and a focused README.
- [x] Check relative links, whitespace, commands, and source consistency.

## Validation strategy

For this documentation-only change, check all local Markdown link targets,
run `git diff --check`, and compare described APIs, schema limits, threading,
build targets, and test coverage against repository source. No C rebuild or
interactive smoke test is required because application files are unchanged.

## Decisions and open questions

- 2026-12-19: The user's explicit request authorizes this documentation work.
- 2026-12-19: Use plain Markdown and one record per substantial change; avoid mandatory tooling or a separate approval ceremony for already requested implementation.
- 2026-12-19: Preserve the existing empty `2026-12-19_data-files.md` without assigning it scope or status.
- 2026-12-19: Retain the detailed keyboard reference from the previous README, and add waveform-schema and ownership details from source.

## Validation results

- 2026-12-19: Relative Markdown link target check passed for all 14 Markdown files, including the final archived record.
- 2026-12-19: `git diff --check` passed.
- 2026-12-19: Manual source review checked Makefile targets, startup/cleanup, public data models, wave parser constraints, queue synchronization, callback publication, and automated test scope.
- 2026-12-19: Build, automated C tests, sanitizers, and interactive audio/TUI checks not run; documentation-only scope.

## Completion and follow-up

The documentation structure and agent workflow are ready for use. No source
changes, staging, commits, or pushes were performed. Saving session edits remains
an application limitation, not work implemented by this change.
