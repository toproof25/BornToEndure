# P09 — Production DA Migration, Regression, and Legacy Cleanup

## Required Context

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

PLANNED output, not delivered: staged DA migration, regression and final integration evidence, performance comparison, Shipping/Cook isolation, conditional legacy retirement with separate approval. Final acceptance remains governed by IntegrationAndTraceability.md and the original criteria below.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** PLANNED

**Review gate (planned):** R3. Integrated review of I01–I09, migration, rollback and Shipping/Cook evidence before final closure. See [INDEX.md](INDEX.md#risk-based-review-gates) for evidence requirements.

**Objective**　Migrate Pets whose references have been checked first; decide whether to retire old paths based on final integration evidence.

**Requirements**　R01–R13, D01–D08 integration, F01–F05 boundary regression, H07 H08 M05 M06

**Prerequisites**　P00–P08 passed. Obtain DA/BP/test reference inventories and recovery baseline.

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

**Progress Record**　Implementation NOT RUN · no files/assets changed · tests NOT RUN · open items/decisions and next-phase condition: do not mark overall complete before evidence for every final requirement is confirmed.
