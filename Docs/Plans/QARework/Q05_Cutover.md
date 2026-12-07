# Q05 — Migrate instructions and remove automated ImGui

## Objective and limits

Make QA worlds free of automated ImGui setup, rendering and orchestration while keeping independent manual gameplay tools and native assertions.

## Required context and prerequisites

Read [architecture](Architecture.md), [validation](Validation.md), the active project instructions and [Q04 output](Q04_Parity.md) and the final Pet AI P08/P09 contracts. Requires Q04 R3 clearance, explicit approval of the P08 access-surface replacement and exact removal targets.

## Change targets

- Modify Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp: retire FBornToEndurePetAITestsModule panel initialization, world ticks, draw/cleanup handles, discovery, queued commands, retries, batches, selection and presentation state; retain minimal module registration. Remove private ImGui from BornToEndurePetAITests.Build.cs. Keep native test/asset builder dependencies that still have callers.
- Remove QA/GameQADashboard.{h,cpp}, QA/GameQADashboardStyle.h, QA/GameQATestTypes.h and QA/GameQATestTypesTests.cpp under the same module after reference audit. Retire only obsolete presentation checks (`DashboardFilter`, `DashboardPresentedState`); move the non-UI state-contract invariants (`BornToEndure.PetAI.Q05.RunnerStateContract`) into PetAIWorldScenario.cpp and verify passing **before** removing `GameQATestTypes.h` / `GameQATestTypesTests.cpp`. Because `RunTests.ps1` `Summary.json` `counts.timedOut` stays `0` on UE scenario timeouts, `BornToEndure.PetAI.Q05.RunnerStateContract` must preserve in C++ and explicitly assert: `TimedOut` aggregated distinctly from `Failed` (both failure), `Aborted` terminal & non-failure, `Skipped` terminal & non-failure, `Unknown` non-success/non-terminal/non-active, and partition total conservation. Track obsolete IDs and replacement evidence. Remove only parity-proven redundant PIE wrapper registrations and private latent command in PetAIWorldScenario.cpp. Keep APetCommandsFunctionalTest, runner, fixtures, builders, probe and actor assets. Keep abort/cleanup that still serves native paths.
- Modify Config/DefaultEngine.ini group entries and Scripts/QA/ExpectedTests.json together. Mark retired wrapper/foundation rows historical, never count them again as current. Keep runtime BornToEndure.Build.cs ImGui and plugin. Preserve Source/BornToEndure/DebugCode/{GameDebugActor,PetDebugComponent,PetAddAndRemoveDebugActor}.{h,cpp}, Item/PetItemDebugActor.{h,cpp} and Component/Debug/DebugImGuiComponent.{h,cpp} under the runtime module for independent manual use. Audit BP defaults, spawned pawn components and inherited game-mode actors as well as placed actors.
- Editor UI targets if Q04 confirms edits necessary: /Game/Tests/PetAI/L_PetCommands remove identified debug-only placements; /Game/Maps/PetTest receive necessary manual-only placements. Inspect world settings, class paths, labels, transforms and exact counts before asset approval. If inherited player/debug registrations still fire, approve targeted suppression in the owning debug registration or a test-specific non-debug pawn configuration; no global plugin disable or production input redesign. Read back saved/reopened worlds. Preserve /Game/Tests/PetAI/BP_FT_PetCommands and ST_PetTransitionProbe.
- Synchronize AGENTS.md (routing/native test map policy outside generated block), Docs/AgentInstructions/TestDevelopment.md (replace mandatory dashboard and per-case ImGui integration with native named actors, profiles, original events and manual isolation), Testing.md (remove mandatory dashboard/QA Foundation gates, retain cleanup and regression obligations), Reporting.md (native test IDs/evidence and separate manual checks), Documentation.md (remove obsolete shared QA presentation pointer), EditorAutomation.md (native CLI for tests, Editor for asset/readback/manual input). Preserve setup approval and supported Editor routes.
- Update Docs/Reference/TestingAndDebugging.md (current execution/extension and manual tools), DevelopmentEnvironment.md (actual module and native capabilities), Docs/Architecture.md, Docs/INDEX.md, Docs/Systems/PetAIAndCommands.md and Docs/Reference/DelegateIndex.md (remove only retired current binding/owner rows). Update corresponding owning system delegate sections for a verified changed binding; disclose any additional exact target before editing. Add dated supersession to Docs/Plans/GameQAFramework.md and Docs/Plans/PetAIRework/{INDEX.md,P08_InputAndImGui.md,P09_Migration.md}; preserve historical milestones, original approvals and test results. Link former dashboard documentation anchors or repair affected historical links. Never rewrite a historical pass as native evidence.

Cut over instruction and implementation as one approved change. Retain management actions (Pet spawn/remove, item grant/remove, stats, debug commands and bug reproduction) in gameplay/manual environments. Keep live Pet information where useful. Audit original P08 T08a–h against the ledger: only replace QA access/control surface with native selection/stop/retry/report; retain real input, HUD and gameplay assertions, environment checks and batch safety. No QA ImGui interfaces, auto-bound delegates or manual-debug actors in automated or isolated test worlds. Native actor results own failure and cleanup. Avoid stub panels or hidden retained callbacks.

## Acceptance and verification TODO

- [ ] Build, audit references and dependencies, verify no orphan callbacks/types, test maps have zero QA/debug draw registrations and no hidden UI after PIE startup or teardown. Fresh discovery has exactly one primary ID per scenario and no setup writer selected.
- [ ] Re-run all required Pet regression children in UI/CLI, inspect original events/cleanup, compare by approved ID mapping and verify docs/delegates/links agree with code. *(Deferred migration caveat from Q04: until the post-P09 policy decision on `FireBurningMigration` and `OperatingWeaponStatusMigration` is made [required before the Q06 `Full` gate], `BTEAutomationLogic`/`Regression`/`Full` may exit `status="failed"` due solely to those 2 known historical failures. Never report a `status="failed"` `Regression` run as `passed`; in the Q05 pass report, separate passing suites [`BTEFunctional`, `BTEPIEGuards`, `PetAI`/Q05 tests including `BornToEndure.PetAI.Q05.RunnerStateContract`] from those 2 known historical failures.)*
- [ ] Verify other runtime manual panels and actions still function and toggling ImGui has zero effect on native outcomes. Confirm teardown and rerun after removal.

**Manual / coordinated:** Open isolated map and PetTest independently. In PetTest inspect live state, add/remove Pet and item, adjust stat and reproduce a command in the attended game. Confirm no test execution controls remain. Verify the UI and original evidence replace the approved P08 QA actions.

## Output contracts

Native-only scenario execution and synchronized policy, clean automated environments, retained manual controls, `BornToEndure.PetAI.Q05.RunnerStateContract` pass evidence prior to `GameQATestTypes*` removal, parity ledger with retired aliases, and observed evidence (explicitly separating the 2 deferred `Migration` failures if P09 disposition remains pending).

## Review and rollback

R2 independent review before Q06: dependency direction, all map and callback lifetimes, P08 transfer and instruction consistency. Restore removed pieces and their original instructions as a coordinated unit only under approval. Rerun parity. Never revert unrelated Pet changes, assets or generated blocks.

## Progress record

Planned. Implementation approval, execution evidence and review pending. On handoff record revision, changed targets, run IDs, failed or missing checks, reviewer decision and next owner here and in [the index](INDEX.md).
