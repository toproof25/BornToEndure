# P08 — Game Input, Markers, Observation UI, and Integrated Controls

## Required Context

This is the entry point for P08. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§3, 6–9, 11–12 (input, data owners, integration and test isolation). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [IntegrationAndTraceability.md](IntegrationAndTraceability.md): relevant R/D/F/H/M rows, phase tests and integration evidence; do not execute unrelated later-phase tests by default.

### Phase dependencies

Read the listed prior phase Output Contracts and relevant Progress Record / test or implementation details when needed. Validate current source/assets against them. These are navigation dependencies, not new prerequisites, new approval gates, or permission to redo completed work. Retain the original Prerequisites below. If a needed contract or evidence is unavailable, report the blocker rather than inventing it.

| Exact phase file | Required contract or evidence |
|---|---|
| [P00_Baseline.md](P00_Baseline.md#output-contracts) | Input mapping/focus baseline and original test environment. |
| [P02_CommandDispatch.md](P02_CommandDispatch.md#output-contracts) | Command selection, target snapshots and individual receipt results. |
| [P03_StateTreeExecutor.md](P03_StateTreeExecutor.md#output-contracts) | Functional adapter, runner, test map and actual ImGui integration record. |
| [P04_MovementAndAnchor.md](P04_MovementAndAnchor.md#output-contracts) | Guard Anchor/return and fixture contracts. |
| [P05_CombatAndRoaming.md](P05_CombatAndRoaming.md#output-contracts) | Target, normal combat and Free roaming observable state. |
| [P06_ActiveSkill.md](P06_ActiveSkill.md#output-contracts) | Skill lifecycle and authority state. |
| [P07_DirectCommands.md](P07_DirectCommands.md#output-contracts) | Direct attack/interaction/Guard outcomes and cancellation/reservation. |
| [P01_CommandPolicy.md](P01_CommandPolicy.md#output-contracts) | Policy results/sequence; consult only the relevant policy rules. |

## Output Contracts

PLANNED output, not delivered: game input and HUD/marker feedback; shared ImGui runner registration, individual and sequential batch execution, cleanup and isolation. P09 consumes actual game entry points and target separation. Completion requires T08 and existing detail/shop/reward regression.

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** PLANNED

**Objective**　Send actual commands via keyboard/HUD and expose per-Pet receipt reason and progress.

**Requirements**　R01–R13 user controls, H07–H08, M04–M06

**Prerequisites**　P02–P07; finalize input/marker display method. Use verified test formation.

**Current Implementation**　PlayerCharacter binds Enhanced Input; DefaultPlayerController switches GameOnly/UIOnly/GameAndUI. Existing PetSelectionWidget handles detail view; GameDebugActor and PetDebugComponent manage per-world ImGui and deferred actions.

**Implementation Changes**

| Action | File or Asset | Symbol | Change | Reason |
| --- | --- | --- | --- | --- |
| Modify | Character/Player/PlayerCharacter.h/.cpp, Core/DefaultPlayerController.h/.cpp | SetupPlayerInputComponent, SetUpPlayerInputMode, UI mode transitions | Selection/command input, Focus set/clear and Attack issuance, designation-result snapshot and UI focus check | Provide gameplay input path |
| Add | Proposed under /Game/EnhacedInput/InputAction/: IA_PetSelect1–4, IA_PetSelectAll, IA_PetFollow, IA_PetFree, IA_PetGuard, IA_PetStop, IA_PetAutoSkill, IA_PetSetFocus, IA_PetClearFocus, IA_PetAttack, IA_PetRecall, IA_PetUseSkill, IA_PetReset | Digital InputActions (Proposed) | Bind each action Started to same command API | Identify new selection/command even with another key held |
| Modify | /Game/EnhacedInput/IMC_PlayerInputMappingContext, /Game/Bluepinrts/BP_PlayerCharacter | Mapping/InputAction defaults | Connect individual/all selection and command keys | Execute in actual game |
| Modify | UI/PlayerHUDWidget.h/.cpp, /Game/UI/Main/WBP_PlayerHUDWidget | Combat slots/command results/Guard display (Proposed) | Display selection, per-recipient reason, Guard coordinates | Feedback in game even with ImGui off |
| Modify | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, DrawSelectedPet, ApplyPendingAction | Query/command/regression scenario execution and result display | Reuse existing debug window |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | Scenario Registry, RunAll, Batch Runner (Proposed) | Execute registered scenarios in specified order and aggregate results | Automate batch tests |
| Modify | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, Run All button, Batch Status (Proposed) | Invoke shared runner; display progress, individual and overall results | ImGui test controls |
| Modify | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | Prepare, Execute, Cleanup (Proposed) | Shared scenario initialization/execution/cleanup/Timeout | Prevent cross-test state contamination |
| Modify | /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands, Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp (P03 Proposed) | FunctionalTest, common runner | Add obstacles/Nav/multiple Pet input/integration scenarios | Preserve original PetTest and waves |

**Implementation Details**

- Keys 1–4/all 0 remain Proposed; finalize after P00 conflict check. Connect separate Focus set/clear, Attack issuance, enemy UseSkill, tactic/Recall/Reset to same command contract via Enhanced Input Started. Combined control uses current Focus designation result. Guard point undergoes Nav validation. Test command conflicts during shop/reward/text/ImGui focus.
- HUD displays combat slots, Player Focus, per-command target/result, Guard marker from source snapshots. Restore from current values on widget recreation and unbind Delegate. InteractTarget uses test entry until production target exists.
- ImGui displays Player Focus, per-Pet target/life generation, execution purpose/sequence/action generation/Move ID, skill phase, roam location, Guard checks and terminal reasons. Deliver individual/Run All/Abort through existing deferred actions. Proposed test module registers execution callbacks at development debug entry and unregisters on shutdown. Hide test execution buttons when no registration.
- PetTest ImGui provides scenario selection, environment preparation, individual execution, Run All, failure reason lookup. Execute only safe cases in current world. For others display prerequisites and let developer open isolated level to continue same execution flow. On map change terminate previous run and verify cleanup before starting next Fixture.
- Execute Prepare→Execute→condition/event/Timeout→verify Cleanup→next. Compare before/after occupancy and async spawn, Enemy generation/wave/pool, attack/cast timers, Delegate/path/persistent effects/asset loading, Subsystems and reservations. Require independent world or level restart if full reset needed.
- Continue after failure/Timeout only if cleanup succeeds. Cleanup failure stops batch and blocks next execution until reinitialized. Reject duplicate batches. Abort cleans current execution and records CANCELLED without new execution. SKIPPED links unsupported environment or unmet prerequisite reason. Display scenario ID, elapsed time, sequence, GUID/request/execution IDs, result/failure reason and aggregates.

**Editor and Asset Tasks**　Verify UI and ImGui in original PetTest. Isolated test map contains start point, continuous/disconnected NavMesh, LOS wall, targets, four spawn points, AFunctionalTest-based BP. BP handles only P03 runner start/result notification→FinishTest. Before WBP edit inspect actual parent/tree/BindWidget/input consumption; compile/save/reload. Finalize exact action keys after P00 conflict survey together with control proposal below.

<a id="tests"></a>

**Tests**

| Test ID | Requirement | Scenario | Initial Conditions | Procedure | Expected Result | Test Type |
|---|---|---|---|---|---|---|
| T08a | R01 R05 | Keys 1–4/all/mixed results | Four Pets: one Downed, one cannot skill | Individual/all UseSkill with game keys, select empty slot | Request recipients and Accepted/Deferred/Rejected match HUD/execution results | PIE/Functional |
| T08b | R10 R12 | Guard marker lifetime | Two Pets Guard same point | Change coordinates→recreate widget→Reset/remove; designate unsupported ground | Marker count/coordinates/slot match; failure preserves prior marker; residual 0 | Functional/PIE |
| T08c | R01 R11 | Input isolation/display equivalence | Shop/detail/reward screens and ImGui on/off | Test same shortcuts/existing movement/basic attack/interaction | Game commands in UI 0, in game 1; HUD/ImGui/runner result IDs match | PIE |
| T08d | H08 M05 | Functional Fixture reuse | Isolated level, ImGui off | Two Fixtures and Timeout in same World; inject cleanup failure or restore in new level | Next run only after verified cleanup; safe reinitialization required if not restorable | Functional |
| T08e | H08 M04 | Batch execution access from PetTest | Supported, isolation-needed, failed, Timeout cases in PetTest | Individual execution and Run All access; proceed in indicated isolated level if needed | Start/results accessible in PetTest. Environment matches actual order/aggregation. Next run after cleanup confirmation | ImGui/Automation |
| T08f | H08 M04 | Abort batch execution | Scenario running in Run All | Request Abort during run→clean current test→end entire batch | In-progress requests/Actors cleaned. Next scenario executions 0. Record abort result | ImGui/Functional |
| T08g | R11 H03 | Separate Focus/Attack input | Two Pets and Enemy A/B, invalid aim point | Designate A→attack A, change only designation to B→other Pet B skill, failed combined input | Preserve existing A behavior, independent B Payload, new shots on failed combined input 0, HUD/ImGui results match | PIE |
| T08h | H08 M04 M05 | Cleanup failure/environment filter | Unsupported environment and injected Cleanup failure | Filter supported scenarios→Run All→duplicate request→Cleanup failure | Unsupported SKIPPED; duplicate rejected. Next runs after Cleanup failure 0. Retain state until reinitialized | ImGui/Automation |

<a id="acceptance-criteria"></a>

**Acceptance Criteria**　Verify Focus/Attack independence and UI focus isolation with actual controls. Start next test only after each Fixture cleanup. Aggregate failures/Timeout; after Cleanup failure or Abort next starts 0. Common tests runnable with ImGui disabled.

**Build and Validation**　UHT/UBT, BP/WBP/IMC/map reload, actual input/visual verification, T08a–T08h and existing detail/shop/reward selection regression.

**Compatibility and Risks**　Combining existing Pet detail selection with command selection may change shop recipient. HUD must not mutate simulation state.

**Rollback Boundary**　Remove input mapping/HUD/marker/Batch UI and test Fixture extensions; preserve P03 individual runner and command contracts.

**Non-Goals**　Production map placement, new input framework, general UI redesign.

<a id="progress-record"></a>

**Progress Record**　Implementation NOT RUN · no files/assets changed · tests NOT RUN · open items/decisions and next-phase condition: proceed to P09 when all commands pass through normal game entry and test formation.

