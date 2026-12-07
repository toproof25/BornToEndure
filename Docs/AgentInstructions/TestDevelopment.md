# BornToEndure — Test development and infrastructure

Apply to planning, authoring, editing or reviewing tests/fixtures/runners/maps/ImGui or test infrastructure, to testing documentation changes, and to Functional Test design, execution or review. Apply `Docs/AgentInstructions/Testing.md` for general verification, and the C++/Editor/documentation instructions as relevant.

## Test code, assets and organization

- Place new test-specific code in the appropriate module's established `Tests/` or `QA/` structure.
- Preserve existing system test module organization and runtime/editor boundaries.
- Test assets belong under `Content/Tests/` (`/Game/Tests/`).
- Exclude test-only code/assets from Shipping and production cooking through build/packaging rules, not folders alone. No unapproved migration.
- Organize by persistent system/behavior; reuse system test maps/shared infrastructure. Never create phase-only maps (e.g. P03/P04); separate maps only for justified environment, isolation or performance needs.

### Functional Tests and ImGui

- Every new/materially changed Functional Test must be discoverable/runnable in appropriate system test map ImGui.
- Reuse the appropriate system-specific runner and shared GameQA Dashboard; extend approved gaps only, not per-scenario UI.
- Never assume capabilities or replace working infrastructure without demonstrated need and separate approval.
- Maintained UI must expose scenario selection, purpose/instructions, prerequisites, expected behavior, verification checklist, individual/sequential batch execution, stage/progress, auto results, relevant live state, expected/actual values, failure diagnostics, safe cancel/reset, final results and accessible logs.
- Text + visual status: Not Run, Preparing, Running, Passed, Failed, Timed Out, Aborted, Skipped; separate manual confirmation.
- Functional Test/shared infrastructure owns assertions/state; ImGui controls/displays actual state, never fakes progress/success.
- Automated scenarios must also run via supported Unreal mechanisms without ImGui/human input when feasible; manual-only checks remain explicit/unverified until observed.
- Independent/reproducible scenarios: reset residual state, prepare/verify readiness, execute actual behavior with condition-based progression and bounded timeouts, record assertions/events.
- On completion/cancel clean up test objects, delegates, timers, async work, resource references and modified state.
- Sequential batches unless safe parallelism established; after failure continue only after safe termination and successful cleanup, otherwise stop.

### Shared GameQA Dashboard

- Reuse the existing GameQA Dashboard for maintained Functional Test interfaces. Read the relevant QA architecture and extension procedure in `Docs/Reference/TestingAndDebugging.md`.
- Preserve separation between scenario execution, assertions, orchestration, diagnostics and rendering.
- System-specific runners own test behavior and results; adapters supply common QA display data and handle returned commands.
- The dashboard must not execute gameplay behavior, own test Actors or runners, call Functional Testing APIs, or determine test success.
- Preserve caller-owned dashboard data lifetimes. Do not retain borrowed view references or row pointers beyond the rendering call.
- Add scenarios through existing runners, metadata, test Actors and system test maps. Do not create per-scenario renderers or duplicate dashboard code.
- Preserve established dashboard layout, styles, interaction patterns and status semantics unless a shared UI change is explicitly approved.
- Extend shared QA contracts only for demonstrated correctness, usability or cross-system needs. Keep system-specific behavior outside the shared presentation layer.
- Verify current QA module boundaries against `Docs/Reference/TestingAndDebugging.md`. Do not assume proposed infrastructure already exists.

### QA execution and diagnostic contracts

- Distinguish runner state, presented state, previous diagnostics and current batch results.
- Use actual scenario and execution identities. Never count stale or duplicate terminal results as results of a new execution.
- Preserve original row indices, test identities and batch target order when filtering or changing selection.
- Each new execution must have a fresh execution ID.
- Run All and Retry Failed must retain their documented scope independently of display filters.
- Explicit execution-environment eligibility is a separate contract; never start unsafe scenarios or silently drop required results.
- Reset restores execution readiness without deleting retained diagnostics. Clear Diagnostics explicitly removes retained results.
- Failed, Timed Out, Aborted, Skipped and Unknown must remain distinguishable. Unknown is not success or a confirmed terminal result.
- Cleanup failure must remain visible independently of assertion results and prevent unsafe continuation.
- Scope panel state, commands and callbacks to the correct test world. Prevent cross-world execution and release registrations during teardown.

### Cross-system QA expansion

- Prefer existing system-oriented test modules and maps. Introduce new test modules or maps only when required by ownership, isolation or environment.
- When another system requires the shared dashboard, assess extracting the presentation and common QA contracts into an independent Editor-only QA module.
- Do not perform speculative module extraction or generic runner redesign before a concrete need.
- Module extraction requires a separate approved plan covering dependencies, public headers, API exports, build targets, asset references and regression tests.
- Preserve existing Functional Test UCLASS identities and Blueprint references unless migration is explicitly required and approved.

## ImGui diagnostics and evidence retention

- ImGui: scenario/stage, failed checks/reasons, recent relevant logs or direct lookup, test ID, actual detailed log/report location when available. Filtering/copy/navigation where practical.
- Retain diagnostics after completion/reset until explicit clear or documented new-run retention; environment reset ≠ evidence deletion.

## Testing documentation

- Maintain English `Docs/Reference/TestingAndDebugging.md` (or verified canonical equivalent): layers/modules/locations, fixtures/maps, runner/ImGui registration/execution, readiness/reset/cleanup, assertions/manual checks, log conventions/actual paths/search/retention, TODO policy/limitations.
- Update affected system links/indexes only; distinguish implemented/future capabilities; plan/sync affected docs per Living documentation policy.
