# Lightweight specification workflow

This repository uses ordinary Markdown to connect intent, implementation, and
validation. It borrows the proposal/current-spec separation of specification
workflows without depending on OpenSpec tooling or claiming compatibility with
its file formats.

## Where information belongs

| Location | Meaning |
| --- | --- |
| `AGENTS.md` | Agent permissions, engineering rules, and workflow requirements. |
| `README.md` | Project introduction, quick start, and documentation entry points. |
| `docs/` | Current implemented behavior and development guidance. |
| `changes/<verb>-<subject>.md` | One coherent proposal and its execution record. |
| `changes/archive/YYYY-MM-DD-<slug>.md` | Completed or abandoned historical record. |

Code establishes what currently executes; docs describe that behavior. If they
disagree, inspect source/tests, report the discrepancy, and correct the relevant
record within scope. An active proposal describes intended differences; it does
not override current documentation or authorize unrelated implementation.
Archived records explain past decisions and are not current specifications.

## Starting work

For a feature, behavior change, nontrivial fix, or architectural refactor, copy
[the template](../changes/TEMPLATE.md) to a descriptive active filename such as
`add-event-scheduler.md`. Do not create speculative placeholder proposals for
unrequested features. Typo fixes and small mechanical updates can proceed
without a record. Documentation restructuring can warrant a record of its own.

Read existing proposals and inspect affected code first. Write the problem,
intended result, non-goals, compatibility/ownership concerns, and observable
acceptance criteria. Include examples or Given/When/Then scenarios when they
clarify timing, error handling, or interaction. Break implementation into tasks
that can be verified; choose checks before implementing.

User requests determine authorization. A request to plan produces a draft.
A request to implement allows the agent to record a plan and proceed without a
separate approval ceremony. An existing draft alone does not authorize work.
Ask about unresolved requirements only when they materially affect scope or
correctness; document routine assumptions and continue independent work.

## Status and execution

| Status | Meaning |
| --- | --- |
| `draft` | Proposal being defined; implementation has not started. |
| `in-progress` | Authorized implementation is underway. |
| `blocked` | Progress depends on an identified answer, dependency, or environment capability. |
| `completed` | Scoped implementation/docs and acceptance checks are complete; limitations are explicit. |
| `abandoned` | Work intentionally stopped; record why and what remains. |

Typical flow is `draft` → `in-progress` → `completed` → archive. A blocked change
can resume; an abandoned one can be archived. Update dates and status when they
change. Check tasks only after doing them; record deviations and decisions near
their rationale. Amend scope and acceptance criteria when the user steers the
work. If several active changes touch the same behavior, identify the overlap
and resolve dependencies before applying incompatible edits.

## Completion and archive

Verify acceptance criteria and record actual results. Update the relevant
`docs/` pages to describe delivered behavior, including compatibility changes.
Keep unimplemented ideas in proposals or follow-up work. Explain failures and
skipped checks; do not mark a change completed if an acceptance requirement is
still unresolved. Explicitly record any user-accepted validation limitation.

Move the completed record into `changes/archive/` using its completion date,
for example `2026-12-19-add-event-scheduler.md`; use a unique suffix if needed.
For abandoned work use the closure date and retain status `abandoned`. Preserve
the original context, acceptance evidence, and decisions. Fix relative links
when moving a record one directory deeper, and update incoming links. Neither
completion nor archiving requires a commit; agents must not commit or push.

## Resuming and reviewing

On resumption, read status, unchecked tasks, decisions, and validation evidence,
then compare against the working tree. A completed checkbox is a claim to verify
when contradicted by code, not a reason to overwrite user changes. At handoff,
report the changed behavior, checks, and outstanding limitations. The user owns
Git staging, commits, and publication unless staging was specifically requested.
