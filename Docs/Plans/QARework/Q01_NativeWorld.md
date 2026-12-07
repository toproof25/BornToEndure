# Q01 — Run named actors in their gameplay world

## Objective and limits

Qualify native actor execution from a cold Editor against the user-confirmed working map. Preserve its scenario assertions and retain world routing that meets the target contract. Keep wrappers and legacy ImGui functioning for parity.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q00 output](Q00_Baseline.md) and the engine symbols in Architecture. Requires frozen case/fixture map, approved test conditions and single-operator Editor/build access.

## Change targets

Candidate targets for demonstrated migration gaps are Source/BornToEndurePetAITests/PetAIWorldScenario.{h,cpp}: APetCommandsFunctionalTest world selection, readiness, attempt identity, terminal diagnostics and cleanup propagation, and FPetAIWorldScenarioRunner prerequisite and cleanup handling. Preserve actor UCLASS, reflected ScenarioId/PilotPetDataAsset and BP inheritance. Modify the existing FRunPetP04PIEScenario diagnostic path to surface a missing required fixture as an error and refuse missing/duplicate actor or fallback anchor for parity. Keep FPetAITestAssetBuilder and existing budgets. Update Docs/Reference/TestingAndDebugging.md and Docs/Systems/PetAIAndCommands.md for the verified paths. Keep BP_FT_PetCommands and L_PetCommands by default. If saved map metadata needs refresh, approve exact resave/fixture changes before touching either asset.

Observe the unmodified route first. Apply the conditional UE 5.8 override in Architecture only when the required native route demonstrably selects the wrong world and the class predicate accounts for that selection. At prepare/start check actual world and actor identity. Gate GI/BeginPlay, pilot, nav readiness and exact fixture preconditions before gameplay. Borrowed PIE world is engine-ticked; never manually double-tick. On timeout, cancel or teardown detach callbacks, abort/cleanup once, log final result including cleanup before accepting success. Keep failed-cleanup latch through subsequent callbacks; a late successful second cleanup cannot erase an earlier failure. Verify world teardown resets the latch only for a fresh world. No new global scheduler.

## Acceptance and verification TODO

- [ ] Use a fresh matching Development Editor build; rebuild incrementally with the Editor closed if inputs changed. Compare the native UI actor with the existing CLI wrapper for Return, Boundary, Terrain, Roam and final-phase cases. Compare T03b with its dashboard path.
- [ ] Show expected package, PIE world/instance, actor, exact ScenarioId, start, all assertions, cleanup and terminal once per attempt. Negative checks for plain Editor, absent/wrong/duplicate actor, terrain label missing, nav not ready, async callback after abort and cleanup failure.
- [ ] Verify failed prerequisites never become green warnings, no new scenario start on unsafe cleanup, no stale completion, no leaked spawned actors/delegates, same original assertion coverage and time limits.

**Manual / coordinated:** Run from another saved map, rerun twice in native window, verify no residual PIE or dirty map, cancel while waiting and while executing. If native UI leaves PIE open, document and require closing only the test-owned session before reuse.

## Output contracts

Qualified named native actor path with matched assertions; list qualified/blocked modes by case and retain old route evidence. Q02 may use only qualified paths.

## Review and rollback

R2 independent review before Q02: actor classification, engine world selection, shutdown and negative evidence. Keep existing map identities, wrappers and dashboard. If an override does not route the BP correctly, stop and inspect saved instance/tag/duplication semantics before proposing an adapter.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
