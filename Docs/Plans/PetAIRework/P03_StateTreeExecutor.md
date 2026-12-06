# P03 — Single StateTree Executor and Transitions for Test Pets

## Required Context

This is the entry point for P03. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§5–8, 11–12 (executor, keys, lifecycle, test isolation). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Per-slot command receipt, snapshot and dispatch contracts. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Policy and lifecycle regression contracts. |
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Test environment, BT asset reference inventory, deferred Functional discovery. |

## Output Contracts

Executor output: test DA `/Game/Data/Pets/DA_Pet_AI_Pilot`, single Controller-owned `UStateTreeAIComponent`, execution-key and generation rules, common `FPetAIWorldScenarioRunner`, `APetCommandsFunctionalTest`, isolated `/Game/Tests/PetAI/L_PetCommands`, Editor-only `BornToEndurePetAITests`. Recorded P03 verification includes actual PIE and shared ImGui; retain unverified visual and Shipping/Cook items. P04 supersedes the Pilot tree reference with Runtime-compatible ST; the Probe remains test-only.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** COMPLETE · Single StateTree Brain, transitions, same-Leaf key replacement, T03b isolated-world and actual PIE verification complete

**Objective**　Prove active Brain uniqueness, behavior transitions, same-Leaf intent changes, and lifetime on the test DA.

**Requirements**　R02, R06, F01, H01–H02, H07–H08, M01–M03, M05

**Prerequisites**　P02 completion confirmed. Before starting, inspect test DA, isolated map, and existing BT reference inventory. Compare current worktree FunctionalTestingEditor enablement and verify actual Functional Test discovery/execution.

**Current Implementation**　Manager and Character have per-slot command receipt connected. Current game runs existing BT and returns UnsupportedExecutor for new commands. Manager preloading and Character validation require BehaviorTree/BB; AIController::RunBehaviorTree and existing lifecycle tests also assume BT/BB.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | BornToEndure.Build.cs | PrivateDependencyModuleNames | Add `GameplayStateTreeModule`; retain forward declarations in public headers | Link installed engine AI component |
| Modify | Data/PetBaseDataAsset.h | EPetAIExecutorType, AIExecutorType, StateTree, UsesStateTreeExecutor, GetSelectedAIAssetPath | Preserve existing serialized default `BehaviorTree`; use `StateTree` when explicitly selected | DA-level rollback |
| Modify | Component/PetManagerComponent.cpp | RequestSpawnAndAddPet, CompletePendingPetSpawn | Require only selected executor asset during synchronous/asynchronous preloading and revalidation | Prevent ST DA rejection for missing BT |
| Modify | Character/Pet/PetCompanionCharacter.h/.cpp | TryInitializePet, SupportsPetCommands, UsesStateTreeExecutor, GetStateTree, GetCommandState, ReceivePetCommand | Initialize ST executor, enable command support, notify Controller to reevaluate after policy finalization | Preserve BT compatibility and connect ST policy |
| Modify | Character/Pet/PetCompanionAIController.h/.cpp | StateTreeAIComp, PossessGeneration, DesiredExecutionKey, ActiveExecutionKey, TryStartPetAI, SetPlayerTarget, SetAndRunBehaviorTree, StopForDowned, OnPossess, OnUnPossess, EndPlay, NotifyCommandStateChanged | Connect single Controller-owned `UStateTreeAIComponent` Brain, disable auto-start, manage generation/execution keys, reject forced BT execution on ST Pet | Prevent duplicate executors and ensure lifetime |
| Add | AI/Pet/PetStateTreeTasks.h/.cpp | EPetAIAction, EPetAIApproachPurpose, FPetAIExecutionKey, GetPetAIReevaluateEventTag, FPetSTCondition_PetAlive, FPetSTCondition_ExecutionKeyChanged, FPetSTCondition_DesiredAction, FPetSTTask_Idle | Implement shared execution-key contract, read-only conditions, production-compatible Idle Leaf | Reuse in production tree |
| Add | Source/BornToEndurePetAITests/BornToEndurePetAITests.Build.cs, BornToEndurePetAITestsModule.cpp | FBornToEndurePetAITestsModule | Editor-only test module dependencies (`FunctionalTesting`, `StateTreeEditorModule`, `PropertyBindingUtils`, etc.) and lifecycle registration | Isolate Runtime/Game target |
| Modify | BornToEndure.uproject, Source/BornToEndureEditor.Target.cs | BornToEndurePetAITests | Register Editor-only test module (leave `BornToEndure.Target.cs` unchanged) | Establish Game/Shipping boundary |
| Add | Source/BornToEndurePetAITests/StateTreeTransitionProbeTask.h/.cpp | FPetSTTask_TransitionProbe, FPetSTProbeTaskInstanceData, FPetSTProbeRegistry | Inject/observe early completion, failure, and same-Leaf execution-key replacement only in test asset | Prevent Runtime and production DA/ST references |
| Add | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp | APetCommandsFunctionalTest, FPetAIWorldScenarioRunner, FPetAITestAssetBuilder | Implement `AFunctionalTest` BP adapter, common world scenario runner (PIE/Editor World isolated fallback), and test asset builder | Exclude reflected test types from Shipping |
| Add | Source/BornToEndurePetAITests/PetStateTreeExecutionTests.cpp | SetupAssets, T03a, T03c, T03d, T03e, T03f | Verify BT/ST coexistence, preload failure, Brain ownership, same-Leaf replacement, four-Pet Instance Data isolation | Prove transition contract without later combat |
| Modify | Tests/PetLifecycleTests.cpp | FPetLifecycleTest | Retain existing BT cases; add single ST Brain spawn/removal verification using saved `DA_Pet_AI_Pilot` | Detect double execution |
| Add | /Game/Tests/PetAI/ST_PetTransitionProbe, /Game/Data/Pets/DA_Pet_AI_Pilot, /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands | AI Schema, Probe ST, test DA, Functional Test BP, isolated level | Create/compile/save using official UE 5.8 Editor API (`FStateTreeCompiler`, `FKismetEditorUtilities`, `UPackage::SavePackage`) | P03 verification and world-test entry point for P04 onward |

**Implementation Details**

- Engine `AAIController` searches for Brain; `RunBehaviorTree` adopts BTComp as `BrainComponent`. Existing BT Pets retain existing execution path; create ST component only on test Pet ST path. Test Pet uses Controller-owned `UStateTreeAIComponent`. Stop and clean up any existing Brain before connecting new executor.
- Disable auto-run before registering newly created `UStateTreeAIComponent`. Verify StateTree asset, AI Schema context and Controller compatibility; confirm `AAIController::BrainComponent` points to this component. Call `StartLogic()` only when Ready, Alive, and Owner valid.
- When ST selected, remove BB OwnerActor requirement and read FollowPawn from Character source of truth. Do not duplicate restart for same Pawn, Possess generation, and StateTree asset. Reject `SetAndRunBehaviorTree` for ST Pet. Ready Downed Pet remains registered without running.
- On Owner loss and UnPossess, invalidate movement requests and asynchronous generations first, stop execution, and clean up prior Pawn execution data and subscriptions. Reinitialize for new Pawn on Controller reuse. On EndPlay stop executor and clean up Controller-owned component and Delegates.
- Bind in order AI Schema AIController → `GetPawn()` → current Pet → read-only policy result. Parent State provides only common conditions/read-only data. Movement, attack, casting run only in mutually exclusive Leaves. Idle is also handled in Leaf; without valid order or boundary change, movement/attack calls 0. Unimplemented commands return Unsupported.
- Each Leaf entry condition checks next action and lifetime generation. Each Task's `ExitState` cleans up only its own requests and Delegates. Verify in Editor whether same-Leaf reselection unnecessarily restarts requests.
- Coalesce movement/cast completion and command application in Controller; notify behavior reevaluation via `SendStateTreeEvent()`. Read command/tactic data from Character source of truth.
- World Automation creates runner directly in isolated world; FunctionalTest BP calls it from StartTest; P08 ImGui can start from PetTest and route execution needing isolation to approved test world. Reject duplicate starts by execution ID; clean up owned Pets/enemies/handles on completion/failure/Timeout. Block new actions and clean up on world shutdown. Proposed Editor-only module owns reflected test types and BP adapters. In P08 ImGui calls shared runner through development registration path without reverse linkage from production Runtime. Place test BP/level under /Game/Tests/PetAI; no production asset references.

- Verify §8 command/environment events and completion/failure transitions in Probe. Put any test-only Task in test types/module; prohibit references outside Probe. Observe next selection, return to Idle, execution count, cancellation identifiers.
- Test same-Leaf key comparison and execution refresh path. Verify Instance Data, execution keys, and request tokens independent for four Pawns sharing ST. If Bridge StateTree tools are restricted, configure nodes/Conditions/Transitions using approved Editor UI.
- Verify `bStartAILogicOnPossess` and component auto-start separately. Connect/clean up Brain while Pawn Context valid. Test-only Leaves/Tasks referenced only by Probe and test DA. Runtime-compatible tree from P04 onward uses common Tasks and actual actions. Before production DA migration verify zero direct/transitive references to test paths/Editor classes.

**Editor and Asset Tasks**　Restart Editor after UHT/UBT; create Root/Alive/Autonomous/Idle with StateTreeAIComponentSchema; verify AIController→current Pet Context. Test DA copies existing verified Mesh/weapon/skill references. UI menu names and MCP StateTree editing support Unverified. Compile/Save/reload after manual edits.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T03a | M02 | BT/ST coexistence | Existing DA and test DA in one world | Before ready/Owner supply/repeated call/UnPossess→repossession | Per-Pet running Brain 0→1; duplicate repeated starts 0; old-generation events invalid | World Automation |
| T03b | R02 R06 | Idle/Downed | Test Pet, no commands/enemies / initial HP 0 | Observe current position→damage→command→remove | Alive Idle within displacement tolerance; Downed paths/attacks/subscriptions 0 | Functional |
| T03c | M02 | Preload failure | Old DA missing BT, new DA missing ST | Spawn synchronously/asynchronously for each | Missing selected asset: registration/Added 0, reservation/weapon lease reclaimed | World Automation |
| T03d | M02 H08 | Brain ownership/lifetime | StateTree test Pet, existing BT Pet, same AIController class | ST creation→Register→Possess→Start→Stop→UnPossess→repossession→EndPlay | GetBrainComponent returns ST component. Duplicate active Brain on same Controller 0; simultaneous BT/ST 0; old-generation event effects 0 | World Automation |
| T03e | H01 H02 H07 M01 | Events and same Leaf | Probe and state/environment event doubles | Intent transition, duplicate environment event/same key, purpose change, inject success/failure | Same-key restarts 0; changed execution replaced once. Actual detection/Nav tested separately P04–P05 | World Automation |
| T03f | H02 M02 M03 | Four-Pet Instance Data | Shared ST, four independent tokens | Replace keys for only two Pawns; UnPossess another then emit old event | Execution key and request cleanup affect owning Pawn only; new ownership generation contamination 0 | World Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**

- Test Pet `GetBrainComponent()` returns Controller-owned `UStateTreeAIComponent`. At most one active Brain per AIController; simultaneous BT/ST execution on same Pawn 0.
- After StateTree stop and repossession, old Pawn movement/Delegate/event starts or ends new behavior 0 times.
- Duplicate Parent/Leaf behavior execution 0. Existing BT Owner tests and new ST tests all pass.

**Build and Validation**　GameplayStateTreeModule linkage/UHT/UBT, AI Schema/StateTree save/reload, existing P01.Lifecycle and T03a–T03f. Compare test-type inclusion and dependency direction between Editor Development and Game Development. Record Functional Test discovery and execution separately.

**Compatibility and Risks**　Controller recreation, auto-start, and BP defaults may start execution prematurely. Do not batch-save existing serialized DAs.

**Rollback Boundary**　First detach test DA/ST and test asset references; remove new executor, Editor test module registration, and target dependency together. Return to existing BT path and reverify lifecycle baseline.

**Non-Goals**　Convert all Pets to ST or implement attack/movement in this phase.

<a id="progress-record"></a>

**Progress Record**　2026-12-06 KST · UE 5.8: confirmed UHT/UBT build and linkage for `BornToEndure Win64 Development` (Game target, exit code 0) and `BornToEndureEditor Win64 Development` (Editor target, exit code 0). `BornToEndure.target` excludes `BornToEndurePetAITests`, included only in `BornToEndureEditor.target`, confirming one-way module isolation.

Created, compiled, and saved four assets via official UE 5.8 Editor API (`UStateTreeEditorData` + `FStateTreeCompiler`, `FKismetEditorUtilities`, `UPackage::SavePackage`): `/Game/Tests/PetAI/ST_PetTransitionProbe`, `/Game/Data/Pets/DA_Pet_AI_Pilot`, `/Game/Tests/PetAI/BP_FT_PetCommands`, `/Game/Tests/PetAI/L_PetCommands` (`Saved/Logs/P03-SetupAssets.log`). Reloaded saved assets in a fresh process and completed verification below.

| Verification | Result |
| --- | --- |
| T03a · T03c · T03d | Confirmed same-world BT/ST coexistence; delayed Owner supply/repeated call duplicates 0; missing BT/ST sync/async failures registration/Added/pool lease 0 and all four slots reclaimed; `GetBrainComponent()` returns single `UStateTreeAIComponent`; `SetAndRunBehaviorTree` rejected; UnPossess/EndPlay cleanup |
| T03e · T03f | In `ST_PetTransitionProbe` confirmed `Idle → ProbeA`, three duplicate same-key events with 0 restarts, one same-Leaf (`ProbeA`) execution-key replacement (old token canceled/new token issued), transition to `ProbeB`, return to `Idle` after `Succeeded`/`Failed`. Of four Pets sharing ST, changed keys of two and performed UnPossess/repossession on one; blocked old-generation events with no contamination of other Pawns |
| T03b · Functional discovery/execution | `Project.Functional Tests` filter discovered, ran, and passed one `Project.Functional Tests.Tests.PetAI.L_PetCommands.FT_PetCommands_T03b` (Idle displacement within tolerance, paths/attacks 0; Downed stop/command rejection; initial HP 0 registered but not running; removal cleanup) |
| Regression (13) | All passed: `BornToEndure.Pet.CommandPolicy` 6, `CommandDispatch` 5, `P01.Lifecycle` (existing BT + saved `DA_Pet_AI_Pilot` reload) 1, `P02.ItemTransaction` 1 |

Initial run exposed `T03c` async wait method, `TickWorld` not incrementing `GFrameCounter`, and Editor-only module `AFunctionalTest` running in Editor World without `GameInstance`. Corrected respectively using `ADD_LATENT_AUTOMATION_COMMAND`, `++GFrameCounter`, and `FPetAIWorldScenarioRunner` isolated-world fallback; confirmed all 18 Automation + 1 Functional passed.

**Logs**　`Saved/Logs/P03-SetupAssets.log` · `Saved/Logs/P03-Automation-Retry.log` · `Saved/Logs/P03-Functional-Retry.log` (initial failures: `Saved/Logs/P03-Automation.log`, `Saved/Logs/P03-Functional.log`).

**Actual PIE follow-up fixes and verification · 2026-12-06 KST**

- In initial PIE, `ftest start` started test but equipping starting weapon failed. Modified `FPetAIWorldScenarioRunner` to use existing `UPetManagerComponent::RequestSpawnAndAddPet()` for both Alive and initial HP 0 Pets, registering only after starting weapon resources ready. Idle observation begins after Alive Pet registration completes.
- In PIE on `/Game/Tests/PetAI/L_PetCommands`, Editor test module shows `Pet AI 시험` ImGui window. `시험 실행` button executes same `FT_PetCommands_T03b` as `ftest start`. Displays current stage and elapsed time from weapon preparation through cleanup, final result and failure reason. Existing input toggle shortcut `Alt+Q`.
- After fix, UE 5.8.4 Editor/Game Development builds exit code 0. Build target data confirmed `BornToEndurePetAITests` included in Editor target but excluded from Game target. All 18 Automation and one isolated-world Functional passed. Asset-generation `P03.SetupAssets` excluded from regression run. [Post-fix regression log](../../../Saved/Logs/P03-Async-ImGui-Regression.log)
- Actual PIE confirmed `World=/Game/Tests/PetAI/UEDPIE_0_L_PetCommands`, `PIE=1`. Both Pets had `등록=1` after `Weapon_Fire_01` preparation. `FT_PetCommands_T03b` passed Idle displacement, Downed stop/command rejection, initial HP 0 registration and AI not running, post-removal list cleanup. Manual execution result confirmed in PIE log. [PIE log](../../../Saved/Logs/BornToEndure.log)

**Unverified items and next work**
1. **Visual Editor UI/asset inspection (NOT RUN)**: Visually inspect `/Game/Tests/PetAI/ST_PetTransitionProbe` `StateTreeAIComponentSchema`, nodes and transitions, `/Game/Data/Pets/DA_Pet_AI_Pilot` `AIExecutorType = StateTree` and retained `BehaviorTree` default of production DAs (`DA_Pet_Test_01`/`02`), floor/NavMesh/`FT_PetCommands_T03b` placement in `/Game/Tests/PetAI/L_PetCommands` in Unreal Editor.
2. **Full Pet regression and Shipping/Cook isolation (deferred)**: Reconcile full `BornToEndure.Pet` suite (including two P00 baseline weapon/burn failures) in P05–P06/P09. Verify exclusion of `BornToEndurePetAITests` and `/Game/Tests/PetAI/*` from Shipping build and Cook packages in P09 (`T09d`/`I09`).
3. **P04 change plan**: Verify actual NavMesh and test-path conditions in `/Game/Tests/PetAI/L_PetCommands`. Plan common movement request lifetime, early-completion reconciliation, Anchor (Follow/Guard/Free/Recall), and Runtime-compatible common StateTree (`ST_PetCommand`); obtain approval under AGENTS.md.

