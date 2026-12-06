# BornToEndure — Test development and infrastructure

Apply to planning, authoring, editing or reviewing tests/fixtures/runners/maps/ImGui or test infrastructure, to testing documentation changes, and to Functional Test design, execution or review. Apply `Docs/AgentInstructions/Testing.md` for general verification, and the C++/Editor/documentation instructions as relevant.

## Test code, assets and organization

- New test-specific C++ code/fixtures/runners/UI: `Tests/` in the appropriate module; preserve runtime/editor boundaries. Test maps/BP/DA/DT/assets: `Content/Tests/` (`/Game/Tests/`). Exclude test-only code/assets from Shipping/production cooking via build/packaging rules, not folders alone. No existing-file/asset migration without approval.
- Organize by persistent system/behavior; reuse system test maps/shared infrastructure. Never create phase-only maps (e.g. P03/P04); separate maps only for justified environment, isolation or performance needs.

### Functional Tests and ImGui
- Every new/materially changed Functional Test must be discoverable/runnable in appropriate system test map ImGui. Reuse shared runner/UI; extend approved gaps only, not per-scenario UI. Never assume capabilities or replace working infrastructure without demonstrated need and separate approval.
- Maintained UI must expose scenario selection, purpose/instructions, prerequisites, expected behavior, verification checklist, individual/sequential batch execution, stage/progress, auto results, relevant live state, expected/actual values, failure diagnostics, safe cancel/reset, final results and accessible logs. Text + visual status: Not Run, Preparing, Running, Passed, Failed, Timed Out, Aborted, Skipped; separate manual confirmation.
- Functional Test/shared infrastructure owns assertions/state; ImGui controls/displays actual state, never fakes progress/success. Automated scenarios must also run via supported Unreal mechanisms without ImGui/human input when feasible; manual-only checks remain explicit/unverified until observed.
- Independent/reproducible scenarios: reset residual state, prepare/verify readiness, execute actual behavior with condition-based progression and bounded timeouts, record assertions/events. On completion/cancel clean up test objects, delegates, timers, async work, resource references and modified state. Sequential batches unless safe parallelism established; after failure continue only after safe termination and successful cleanup, otherwise stop.

## ImGui diagnostics and evidence retention

- ImGui: scenario/stage, failed checks/reasons, recent relevant logs or direct lookup, test ID, actual detailed log/report location when available. Filtering/copy/navigation where practical. Retain diagnostics after completion/reset until explicit clear or documented new-run retention; environment reset ≠ evidence deletion.

## Testing documentation

- Maintain English `Docs/Reference/TestingAndDebugging.md` (or verified canonical equivalent): layers/modules/locations, fixtures/maps, runner/ImGui registration/execution, readiness/reset/cleanup, assertions/manual checks, log conventions/actual paths/search/retention, TODO policy/limitations. Update affected system links/indexes only; distinguish implemented/future capabilities; plan/sync affected docs per Living documentation policy.
