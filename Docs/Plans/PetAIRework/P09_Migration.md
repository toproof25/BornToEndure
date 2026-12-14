# P09 — Production DA Migration, Regression, and Legacy Cleanup

> **2026-12-11 KST (QA Q05):** Use current native groups, current IDs and original execution evidence for P09. Dashboard and wrapper references in the original record are historical. The two known Pet migration failures require disposition before the QA Q06 Full gate.

> **2026-12-11 KST (QA Q06 decision):** Both migration leaves remain required in `Regression` and `Full`; either failure leaves QA Full and Release acceptance open. Detailed attack verification is deferred to follow-up attack-specific Automation and Functional Tests. See the [Q05 disposition](../QARework/Q05_Cutover.md#progress-record).

> **2026-12-11 KST — QA Q06 follow-up.** The Burning and Wind data corrections passed both unchanged Migration tests. Regression and Full each passed all 89 Q06 leaves with warnings. See the [correction and retained evidence](../QARework/Q06_Integration.md#migration-data-correction-2026-12-11-kst). Production Pet AI migration and packaged runtime validation remain tracked under their existing gates.

## Current Development and Release Gates

The approved production executor for Pet_01, Pet_02, and the default Pet Blueprint is StateTree. The three saved datasets select `/Game/AI/Pet/ST_PetCommand`. Historical rollout and BT restoration evidence below describe the original migration. The legacy implementation and assets remain available to the explicit compatibility tests and reference audit. Physical retirement requires a separate approval.

- Development runs the 91-leaf Regression profile through `Scripts/QA/RunTests.ps1`. The two additional native actors check LocalPlayer Enhanced Input routing and concurrent four-Pet StateTree commands and replacement. Keep the existing 89 leaves and the original failure and retry records. See [Testing and Debugging](../../Reference/TestingAndDebugging.md#native-groups-profiles-and-cli-runner).
- T09a checks both starter row routes and the Pet Blueprint default DA in Lifecycle, including exact tree selection, one running StateTree Brain, failed start cleanup, and a subsequent spawn.
- T09c/I05 requires a restored known-good StateTree configuration and a separate StateTree-only performance baseline. Record the validated source revision and the matching tree, DA, and Blueprint versions. Restore that configuration in isolation, start a fresh process, and confirm the correct tree, one running Brain, command routing, and teardown for the starter and default routes. Record real restoration independently of the failure fixture.
- For performance, record the engine, build, device, map, seed, fixture, targets, equipment, warm-up, sample windows, and repeated 1-Pet and 4-Pet workloads. Capture Game Thread p50/p95, Nav and MoveTo requests, StateTree transitions and restarts, target changes, and active Brain counts. Keep the first verified measurements as the baseline for later comparable candidates. The earlier BT measurements remain historical.
- T09d/I09 is a release-candidate check. Reconcile the Win64 Shipping build, Cook/Stage, receipt, cooked inventories, recursive references, and staged executable hash for the same candidate. Check the retained manual debug actors on the live PetTest route. Start the actual packaged game from MainLobby separately for each starter and correlate the selected row, loaded DA, exact StateTree, and running Brain to that build. Approve minimal candidate-specific diagnostics separately if the packaged runtime cannot already supply that identity.
- Review P08 R1 and P09 R3 together after relevant evidence is available, with distinct verdicts. Final integration acceptance remains open while any required I01–I09 evidence or review is pending.

## Required Context

**Historical approved rollout (2026-12-12 KST).** The live table has two rows. Use `Pet_01` and `DA_Pet_AI_Pilot` as the StateTree control. Migrate `DA_Pet_Test_02`, the `Pet_02` row target, first. Then migrate `DA_Pet_Test_01`, the `PetBaseData` default on `/Game/Bluepinrts/BP_PetCompanionCharacter2`. The player Blueprint's `PetManagerComp.DefaultPetClass` selects that Pet Blueprint. Both migration DAs currently select `BT_Pet`. The shared Controller Blueprint also retains a `BT_Pet` class default. `BT_Pet` and the performance fixture tree reference `BB_Pet`.

For each DA, save `AIExecutorType=StateTree`, `StateTree=/Game/AI/Pet/ST_PetCommand`, and `BehaviorTree=None` together. Reopen the saved data and verify startup and removal before proceeding. To roll back a DA, restore `AIExecutorType=BehaviorTree`, `StateTree=None`, and `BehaviorTree=/Game/AI/Pet/BT_Pet`, reload in a fresh session, and verify a single running BT Brain and the correct Blackboard owner. Roll back the second DA before the first when restoring both. Keep the legacy BT, BB and Controller default available for recovery and comparison.

Perform the P08 R1 review with P09 R3 after P09 development and evidence collection. Record distinct review outcomes for P08 and P09 before closing P09.

This is the entry point for P09. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§2–12 (baseline, all shared contracts, performance and migration). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Baseline BT/DA/BP reference inventory, initial behavior, existing regression failures and performance baseline. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Approved command policy and test evidence. |
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Fixed slots, snapshots, dispatch and compatibility. |
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | Single Brain, Probe and Editor module separation. |
| [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md#output-contracts) | Runtime ST, movement/Anchor, Nav and actual PIE verification. |
| [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md#output-contracts) | Combat, target lifetime and roaming regression. |
| [P06_ActiveSkill.md](P06_ActiveSkill.md#output-contracts) | Manual/automatic skill contracts and cast lifetime. |
| [P07_DirectCommands.md](P07_DirectCommands.md#output-contracts) | Direct order/Guard/interaction integration and reservation lifetime. |
| [P08_InputAndImGui.md](P08_InputAndImGui.md#output-contracts) | Actual input/HUD, batch runner, cleanup and UI isolation. |

## Output Contracts

The saved StateTree rollout is recorded below. Development Regression evidence, StateTree restoration and performance evidence, packaged isolation and startup, and integrated review are tracked separately. Final acceptance follows the current gates and [integration criteria](IntegrationAndTraceability.md#final-integration-procedure).

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** DA migration saved. Final integration acceptance open.

**Review gate (planned):** R3. Integrated review of I01–I09, migration, rollback and Shipping/Cook evidence before final closure. See [INDEX.md](INDEX.md#risk-based-review-gates) for evidence requirements.

**Objective**　Migrate Pets whose references have been checked first; decide whether to retire old paths based on final integration evidence.

**Requirements**　R01–R13, D01–D08 integration, F01–F05 boundary regression, H07 H08 M05 M06

**Prerequisites**　StateTree development on `Pet_01` is complete, and the P00–P08 prerequisites and applicable review gates are met. Obtain current `DT_Pet` / DA / BP / test reference inventories and a recovery baseline. The saved `DT_Pet.Pet_01` row already uses `DA_Pet_AI_Pilot` with `ST_PetCommand`. Reconcile the original DA target list below against current row and asset references before approving the rollout to all Pets. See the [starter route readback](../QARework/Q06_Integration.md#attended-shipping-smoke-and-starter-identity).

**Current Implementation**　Live saved registry confirmed BT_Pet referencers DA_Pet_Test_01/02 and BP_PetCompanionAIController, and BB_Pet referencer performance-test BT. P01.Lifecycle directly checks BB OwnerActor and missing BT failure. Separate BP performance-test assets also exist.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | /Game/Data/Pets/DA_Pet_Test_01, /Game/Data/Pets/DA_Pet_Test_02 | Executor/StateTree reference | Migrate one DA at a time then synchronous/asynchronous reload | Isolate regressions to specific data |
| Keep | /Game/Data/DataTableRow/DT_Pet, /Game/Maps/PetTest, /Game/Maps/PetAITest_BP_CPP | Row names/test environment | Verify with same rows and existing game entry points | Ownership/reward/test compatibility |
| Modify | Tests/PetLifecycleTests.cpp, DebugCode/PetDebugComponent.cpp | Lifecycle assertions/executor display | Assertions centered on active executor/Owner/uniqueness; separate Fixture for BT-only tests | Detect invalid initialization after production DA change |
| Move | AI/Pet/BTService_PetRadar.cpp, AI/Pet/BTService_PetActiveSkill.cpp | Detection/skill-start authority | Migrate each converted DA to P05/P06 single execution path | Prevent duplicate evaluation on same Pet |
| Replace | /Game/AI/Pet/BT_Pet, /Game/AI/Pet/BB_Pet | Production behavior/derived BB | Replace migrated Pet execution references with ST and C++ source-of-truth reads | Remove duplicate policy/target ownership |
| Remove | Character/Pet/PetCompanionAIController.h/.cpp, Data/PetBaseDataAsset.h | Old BT start/BehaviorTree field (conditional) | Remove with separate approval only when all references and old serialized-data support end | Retain deprecated if still used |
| Remove | AI/Pet/BTTask_MoveToAttackPosition.h/.cpp, AI/Pet/BTService_DetectEnemy.h/.cpp (conditional) | Old task/service | Remove only when native/Content/test references all 0 | Prevent load failure in referencing BP |
| Keep | BornToEndure.Target.cs, BornToEndureEditor.Target.cs, Config/DefaultGame.ini | Game/Editor target/Cook settings audit | First compare Shipping module list and Cook result | Approve relevant setting changes separately only if actual issue |
| Modify | Config/DefaultGame.ini (conditional) | Packaging Cook exclusion (Proposed) | Verify test-path exclusion only if default Cook includes test paths | Prevent distribution of development levels |

**Implementation Details**

- First migrate only one existing production DA; verify starting weapon/skill/equipment/initial Owner/UI/wave in fresh process. Second migrate other DA, reverify different equipment and four mixed slots. If additional DAs/derived BPs exist, compare P00 inventory and P09 scope; apply current approved scope.
- General regression covers Stat/Item, synergy, status effects, pool sharing, projectiles, basic/override skills, enemy damage, rewards, shop, detail, ImGui, Nav. Preserve existing callback paths and data-load failure cases.
- Audit old BT/BB, Radar/Attack/Skill services/tasks separately for unmigrated DA, performance-test BP, previous saved package references. Record removable and retained sets by exact file. Deletion is not a prerequisite for release. Only when entire bundle has graduated from legacy remove old preload/controller/test branches and fields in same change.

- Before migration audit saved/indirect references of production maps/DAs/BPs and Runtime-compatible ST. Connect only ST with zero recursive references to Probe, Editor-only Tasks, test classes/levels to production DA. Separate P08 production UI and test code by target. Execute Shipping UBT and approved Cook; compare logs, AssetRegistry/package list and module dependencies. Specify exclusion rules in P09 change plan after inspecting actual Target/Packaging settings.

**Editor and Asset Tasks**　Reference Viewer, BP compile/save/reload, load test map and starting map, check selected executor. If `/Game/AI/Pet/BP_PetCompanionAIController` defaults retain live BT references, first inspect role and derived consumers; include in separate plan. Do not move/delete core assets via filesystem.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T09a | R01 R04–R06 M02 | Migrate two actual data variants | Protected old DAs and production DT/starting Player | Restart/spawn/equipment swap/skill/remove for each DA; compare P00 results | One executor; normal starting equipment/skill/HP/notifications/pool leases | World Automation/PIE |
| T09b | R01–R13 D01–D08 | Final four-Pet integration | Different tactics/skills/speeds, world with enemies and walls | Execute I01–I04, I07–I08 in test world; cross-cast/remove then respawn | Expected behavior per GUID; prior recipient/generation contamination 0 | Functional |
| T09c | F03 M02 | Performance/references/recovery | 1/4-Pet environment with recorded measurement conditions | Measure equivalent BT/ST functionality separately from new-feature load; restore/reload DA | §10 individual measurements/comparison limits, old-reference retention/zero evidence, existing BT recovery | Performance/Asset/PIE |
| T09d | M06 H08 | Test-reference separation and Shipping/Cook | Probe, Editor test types, Runtime ST and production DAs coexist | Recursive reference audit before DA migration; compare Game Development and Shipping build/Cook results | Production DA/ST transitive Probe/Editor Task references 0; test code/assets in Cook 0 | UBT/Cook/Asset Audit |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　R01–R13 and Part III integration pass; per-DA save/reload and single Brain, user controls/generation isolation, existing regression, recovery, Shipping/Cook test isolation evidence secured.

**Build and Validation**　Common UBT and existing BornToEndure.Pet, new policy/world/Functional groups and I01–I09. After separately approved Shipping UBT/Cook, check production asset loading, package list, test-code exclusion, legacy references.

**Compatibility and Risks**　BP serialization and task assets cannot be determined by source reference search alone. Distinguish removable files from behavior migration.

**Rollback Boundary**　Restore each DA's original BT references/executor selection. For deletion phase protect source/assets/resaved referencers as one recovery unit before execution.

**Non-Goals**　Enemy combat redesign, actual shipping of Mounted/devices/EQS, unconditional BT asset deletion.

<a id="progress-record"></a>

**Approved execution baseline (2026-12-12 KST).** The saved registry and resolved Blueprint class defaults match the two-stage rollout above. The two focused pre-migration NullRHI Automation leaves (`BornToEndure.Pet.P01.Lifecycle`, `BornToEndure.Pet.P03.T03a.BTSTCoexistence`) passed with warnings in `20261211T233944751Z-ExplicitTests-0fc8df13`. The retry links to `20261211T233933653Z-ExplicitTests-a909b2ea`, which was blocked at discovery and has neither a native test report nor an execution log. The attended baseline and equivalent-workload measurements remain open.

**Migration saved and reloaded (2026-12-12 KST).** `DA_Pet_Test_02` was changed first. A saved-property restore and fresh package reload returned it to `BehaviorTree` with `BT_Pet`, after which the StateTree settings were reapplied. The first-stage NullRHI run `20261211T234526865Z-ExplicitTests-e159a473` passed all three selected leaves, with warnings in Lifecycle and Dispatch T02e. `DA_Pet_Test_01` was then migrated and reloaded. The final registry lists all three DAs as `ST_PetCommand` referencers and only the shared AI Controller Blueprint as a direct `BT_Pet` referencer. The three DA dependency walks found no `/Game/Tests`, `/Game/Test`, or `BornToEndurePetAITests` dependencies among 129 referenced packages. The StateTree validated with the AI Component schema, and both the Pet Blueprint and Controller Blueprint validated with zero errors and warnings.

**Native automation extension (2026-12-12 KST).** The separate `BornToEndure.PetAI.P09.SetupAssets` invocation added the named Enhanced Input and four-Pet actors to `L_PetCommands`. Its saved `index.json` records both actor paths and scenario IDs under `C:/Users/Public/Documents/ESTsoft/CreatorTemp/BornToEndure-P09-SetupAssets/20261212T095225209Z/`. The first focused Logic run `20261212T095301214Z-ExplicitTests-a4a854e2` passed all 10 leaves with warnings on seven. First Normal RHI run `20261212T095350001Z-ExplicitTests-d8b964f6` passed five of six. The four-Pet replacement failed during starting weapon initialization with a synchronous fixture spawn. The scenario now requests the replacement through the same asynchronous weapon preload and spawn path as the initial roster. Preserve the original run and retry linkage.

**Focused native retry.** `20261212T095647871Z-ExplicitTests-84f655ac` preserved the original failure and stopped at the runner freshness gate because the runtime test DLL was older than the edited Editor test source. After both modules were linked, `20261212T095802360Z-ExplicitTests-f3ac7cf8` passed all six Normal RHI leaves with no warnings. The retry links to the blocked attempt and retains `20261212T095350001Z-ExplicitTests-d8b964f6` as its first failure. The named input actor observed two selection events, one individual recipient, four group recipients, and an actual Recall arrival. The four-Pet actor observed four StateTree Brains, independent A/B damage, four Recall arrivals, one old-GUID terminal result, three preserved survivors, no stale callback or damage, and no Reset marker residue. T07b observed one old-approach TargetLost result and zero damage to the reactivated enemy generation. Existing T07d covers the successful attack-recovery case and T07i covers invalid recovery.

**Development Regression (2026-12-12 KST).** Win64 Development Editor built with UE 5.8.4. `Scripts/QA/RunTests.ps1 -Profile Regression` completed 91/91 expected leaves in `20261212T100003164Z-Regression-aea7138f`. The three child runs share this prefix and use suffixes `-AutomationLogic` (64/64, 38 leaves with warnings), `-PIEGuards` (1/1, one leaf with warnings), and `-FunctionalL_PetCommands` (26/26 Normal RHI, no warnings). Each child completed every expected ID with a valid report. Functional assertions and cleanup passed. The parent `Summary.json` identifies each child's `Summary.json`, `index.json` and retained `Execution.log`. Both weapon/status Migration leaves remain required and passed. The three production data routes and both new named actors passed. This records Development coverage for the integrated paths exercised here.

**Attended Editor validation (2026-12-12 KST).** The operator reported that both starter playthroughs from the actual lobby behaved as expected in PIE. At that checkpoint, the combined four-Pet scenarios, rollback rehearsal, and performance measurements were open. See the Development Regression and current I05 criteria for subsequent evidence.

**Attended command follow-up (2026-12-12 KST).** The operator reported that four-Pet commands, command replacement during casting, and Pet removal followed by a fresh spawn worked as expected. In a two-Pet session, the remaining Pet retained its tactic when the other Pet was removed. In the tested Guard cases, the Pet attacked the target inside the Guard area and did not attack the outside target. These observations cover the reported play cases. The combined scenarios and their negative-path assertions remain tracked below.

**Final non-PIE Automation.** Win64 Development Editor built successfully. `20261211T234816740Z-BTEAutomationLogic-6b9fafdc` was blocked by the runner freshness gate because the older Editor test DLL had not relinked. A rebuild of both modules cleared the gate. `20261211T234911530Z-BTEAutomationLogic-dbcc7420` exposed six weapon/lifecycle failures caused by direct BT-only target assignment and one Guard HUD failure caused by its navigation-free fixture. Weapon, item and health tests now grant normal attack authority explicitly. The P08 HUD fixture preserves its BT executor in a memory copy. `20261211T235146352Z-BTEAutomationLogic-b1c68d50` passed all 64 selected leaves, including 39 with warnings. Both weapon/status migration leaves passed. The original results and retry linkage remain under `Saved/QA/Runs/<RunId>/`.

| Integration | P09 evidence and remaining check |
| --- | --- |
| I01 | Isolated slot and generation contracts and attended four-Pet commands are supplemented by the named four-Pet Normal RHI retry. Concurrent A/B damage, all four Recall arrivals, same-slot fresh GUID, survivor snapshots, and previous cast isolation passed. |
| I02–I03 | The operator confirmed Guard inside/outside behavior. The Normal RHI retry adds old-move generation isolation during a live approach, actual Enhanced Input routing, and the four-Pet Recall and Reset marker checks. The isolated NavUnavailable leaf remains required. |
| I04 | Isolated lifecycle, registration, projectile, health, status, item and weapon checks and the complete Development Regression profile passed. The end-to-end shop/reward, combat and level shutdown sequence remains open. |
| I05 | The BT property restoration remains historical evidence. Runtime restoration of a verified StateTree configuration and 1-Pet/4-Pet StateTree performance measurements remain open under the current I05 criteria. |
| I06 | The runner state contract, guard and normal orchestration passed. The existing PIE actors cover abort and cleanup-failure latching. Keep native failed, timed-out, and skipped outcome evidence distinct when reconciling final I06. |
| I07–I08 | T05e and T07g/h cover Free roaming and Guard direct search, with Follow-specific coverage tracked separately where required. T06b/e/g, T06f, and T07d/i cover the existing cast protection and attack resume cases. The operator also confirmed replacement during casting. |
| I09 | Win64 Development Game, Shipping, Cook and Stage succeeded. Native QA assets and the Editor test module were absent from the checked package evidence. The live lobby depends on the shared `PetTest` gameplay map. Review its retained manual debug actors and confirm that both selected starter rows spawn and start StateTree in the Shipping executable. |

**Win64 Shipping and Cook evidence.** `C:/Users/Public/Documents/ESTsoft/CreatorTemp/BornToEndure-P09-20261212-Shipping/` contains `PackagingResult.json`, `IsolationAudit.json`, `IoStoreInventory.csv`, `PakInventory.csv`, the cooked metadata and the staged manifests. Development Game, Shipping and Cook/Stage each returned exit code 0, and the staged executable SHA-256 matches the built executable. The IoStore includes MainLobby, `DT_Pet`, all three Pet DAs, `ST_PetCommand`, Power Shot and Healing Field. The audit found no `/Game/Tests`, performance test content, Probe, named native test fixture package, or `BornToEndurePetAITests` entries in the inspected package, manifests and receipt.

The inventory does include `/Game/Maps/PetTest`. The saved route is `MainLobby` through `BP_LobbyGameModeBase` to `BP_LobbyPlayerController.GameplayLevel`, which resolves to `PetTest`. `ALobbyPlayerController::TravelToGameplayLevel` uses that soft reference to travel and hand off the selected starter. Retain the map for the current production route. The level includes `GameDebugActor`, `PetAddAndRemoveDebugActor` and `PetItemDebugActor`. Their native ImGui registration is compiled out for Shipping. The staged map still contains manual debug actor placements, so keep a strict test-only content exclusion verdict and the packaged two-starter runtime verdict open for R3. Excluding the whole map would require a replacement gameplay routing decision.

### Verification Status

- [x] Build Win64 Development Editor, place the two named actors, and load and discover their saved identities.
- [x] Run the changed Automation and Normal RHI Functional checks. Preserve the fixture failure, freshness block, and passing retry.
- [x] Run the complete 91-leaf Development Regression and reconcile the IDs, assertion outcomes, and Functional cleanup from structured evidence.
- [ ] Rehearse restoration of the verified StateTree configuration and record the 1-Pet and 4-Pet performance baseline.
- [ ] Collect remaining integrated gameplay and native outcome evidence. Review P08 R1 and P09 R3 with separate verdicts.
- [ ] Revalidate Shipping, Cook/Stage, package and debug isolation, and the two packaged starter StateTree starts for a release candidate.

**Closure condition.** Keep final acceptance open until the current gates and all required integration evidence are confirmed.
