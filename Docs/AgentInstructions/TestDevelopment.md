# BornToEndure — Test development and infrastructure

Apply to planning, authoring, editing or reviewing tests/fixtures/runners/maps/ImGui or test infrastructure, to testing documentation changes, and to Functional Test design, execution or review. Apply `Docs/AgentInstructions/Testing.md` for general verification, and the C++/Editor/documentation instructions as relevant.

## Test code, assets and organization

- Place new test-specific code in the appropriate module's established `Tests/` or `QA/` structure.
- Preserve existing system test module organization and runtime/editor boundaries.
- Test assets belong under `Content/Tests/` (`/Game/Tests/`).
- Exclude test-only code/assets from Shipping and production cooking through build/packaging rules, not folders alone. No unapproved migration.
- Organize by persistent system/behavior; reuse system test maps/shared infrastructure. Never create phase-only maps (e.g. P03/P04); separate maps only for justified environment, isolation or performance needs.

Apply [focused selection](Testing.md#c--focused-validation). Reuse sufficient coverage. Automated worlds must start and finish without QA or manual debug draw registrations.

### Native Functional Tests and manual debugging

- Place representative Functional Tests as individually named, saved actors in the owning system test map. Preserve stable map package, actor identity, test ID and fixture prerequisites.
- Make current IDs discoverable through native Test Automation and the approved CLI runner. Update the expected manifest and applicable allowlisted group together. Keep asset authoring outside routine profiles.
- The scenario and native actor own assertions, readiness, bounded execution, result events and cleanup. Preserve identity, fixture safety, explicit outcomes and first-failure evidence.
- Clean up actors, delegates, timers, async work and references after completion or cancellation. After unsafe cleanup, block further starts in that environment until verified teardown.
- Use native selection, Stop Tests, rerun and structured result events for operator controls. Keep manual gameplay ImGui outside automated worlds, and record attended input, HUD and visual checks separately.

### QA execution and diagnostic contracts

- Distinguish runner state, presented state, previous diagnostics and current batch results.
- Use actual scenario and execution identities. Never count stale or duplicate terminal results as results of a new execution.
- Preserve original row indices, test identities and batch target order when filtering or changing selection.
- Each new execution must have a fresh execution ID.
- Group selection and exact-leaf reruns must preserve their documented scope independently of search filters.
- Explicit execution-environment eligibility is a separate contract; never start unsafe scenarios or silently drop required results.
- Reopening a clean test environment restores readiness. Keep prior attempt diagnostics and use a new run ID for each rerun.
- Failed, Timed Out, Aborted, Skipped and Unknown must remain distinguishable. Unknown is not success or a confirmed terminal result.
- Cleanup failure must remain visible independently of assertion results and prevent unsafe continuation.
- Scope callbacks and fixture ownership to the correct world and execution ID. Release registrations during teardown.

### Cross-system QA expansion

- Reuse native execution, manifests and evidence with the existing system-oriented modules and maps. Add a map or module only for demonstrated ownership, isolation or environment needs.
- Preserve Functional Test UCLASS identities and Blueprint references unless a separately approved migration requires changes.

## Diagnostics and evidence retention

- Record native events and complete logs with scenario and execution IDs, stages, expected/actual results, failure reason and cleanup status. Use the runner's isolated run directories for original evidence and compare compatible attempts.
- Review JSON evidence under the [native QA procedure](../Reference/TestingAndDebugging.md#reviewing-a-native-run). Log retention does not authorize inspection.
- Keep manual gameplay debugging in the designated environment. Opening or resetting gameplay tools must preserve native evidence.

## Testing documentation

- Maintain English `Docs/Reference/TestingAndDebugging.md` (or verified canonical equivalent): layers/modules/locations, fixtures/maps, native test registration/execution and manual debugging, readiness/reset/cleanup, assertions/manual checks, log conventions/actual paths/search/retention, pending checks and limitations.
- Update affected system links/indexes only; distinguish implemented/future capabilities; plan/sync affected docs per Living documentation policy.
