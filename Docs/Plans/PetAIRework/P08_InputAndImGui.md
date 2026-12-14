# P08 — Game Input, Markers, Observation UI, and Integrated Controls

> **2026-12-11 KST (QA Q05):** Native selection, stop, rerun and original results supersede dashboard execution controls. The approved P08 input, HUD, fixture/cleanup and manual debug obligations and historical results are preserved.

> **Development handoff (2026-12-11 KST):** Use the real `Pet_01` starter to verify input and HUD behavior during StateTree development. Keep native `L_PetCommands` results and attended lobby PIE evidence distinct. The original P08 R1 review remains open. Q05's R2 cutover review covers the native execution replacement.

> **P09 input coverage:** The T08c asset check reconciles the 16 exact keyboard mappings with the Player Blueprint CDO. The named Enhanced Input actor exercises the real PIE LocalPlayer, production Input Mapping Context, and controller key ingress. It passed in Normal RHI retry `20261212T095802360Z-ExplicitTests-f3ac7cf8` and Regression `20261212T100003164Z-Regression-aea7138f`. Its assertions distinguish selection and recipient failures from AI execution failures. Retain the prior attended viewport evidence and review P08 R1 alongside P09 R3.

## Required Context

This is the entry point for P08. Apply project-root AGENTS.md and applicable routed instructions before planning or execution. This navigation header does not change approved gameplay, scope, tests, or approval authority.

- [INDEX.md](INDEX.md): current phase status and exact file map.
- [Architecture.md](Architecture.md): §§3, 6–9, 11–12 (input, data owners, integration and test isolation). Section numbers in the source below refer to that file.
- [PetAIReworkPlanning.md](../../Guides/PetAIReworkPlanning.md): authoritative approved R/D policy and F extension contracts applicable to this phase.
- [Validation.md](Validation.md): common verification procedure and path conventions.
- [TestingAndDebugging.md](../../Reference/TestingAndDebugging.md#named-native-pet-functional-tests-q01): current native execution contracts and verification limits.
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

**Review schedule (2026-12-12 KST).** The approved P09 rollout schedules the outstanding P08 R1 review with P09 R3 after P09 development and evidence collection. The reviews retain separate outcomes. The dashboard and wrapper history below predates the native QA cutover.

Delivered P08 output on `feat/pet-ai-system` (2026-12-07 KST; R1 review gate pending):
- **Gameplay Enhanced Input & Controller Isolation:** 16 Digital `UInputAction` assets (`/Game/EnhacedInput/InputAction/IA_Pet*`), key mappings in `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, CDO wiring on `/Game/Bluepinrts/BP_PlayerCharacter`, and `ETriggerEvent::Started` bindings in `APlayerCharacter::SetupPlayerInputComponent` forwarding to `ADefaultPlayerController`. `CanProcessGameplayPetCommands()` gates gameplay inputs against Pause, ItemStore, `PetDetailWidget`, `LevelUpRewardWidget`, Slate text-input focus, and ImGui keyboard capture. `SetFocus`, `ClearFocus`, and `Attack` remain independent, and failed `TryIssuePetCombinedFocusAttack` dispatches 0 orders without reusing stale Focus.
- **Read-only HUD & Guard Markers:** `UPetManagerComponent` exposes read-only slot/selection/last-dispatch accessors and `OnPetCommandSelectionChanged` / `OnPetCommandDispatched`. `ADefaultPlayerController` exposes `OnPetCommandFocusChanged`. `UPlayerHUDWidget` displays read-only combat slot / Focus / result / Guard snapshots (using `BindWidgetOptional` + programmatic `FallbackCommandOverlayBox` in `RootCanvasPanel`, leaving `WBP_PlayerHUDWidget` binary untouched), draws Guard world markers (`NativeTick`), and unbinds all P08 delegates in `InitializeWidget` and `NativeDestruct`, while keeping `PetSelectionWidget` / store / reward selection independent.
- **ImGui Telemetry & PetTest QA Orchestration:** `UPetDebugComponent` (`#if !UE_BUILD_SHIPPING`) adds command control header, deferred actions, and `OnPetCommandResults` telemetry with `EndPlay` cleanup. `FPetQABatchController` (`BornToEndurePetAITests`) exposes `Pet QA | Compact v3` in both `/Game/Tests/PetAI/L_PetCommands` and `/Game/Maps/PetTest`, classifies `SafeInPetTestAndIsolated` vs `IsolatedLevelOnly` (`Skipped` with `/Game/Tests/PetAI/L_PetCommands` routing), enforces filter-independent `RunAll`/`RetryFailed`, rejects duplicate batches, latches cleanup failures (`bWorldRequiresReinit`), and aborts cleanly.
- **P09 Handoff:** Normal gameplay input/HUD/Focus separation, verified `BP_PlayerCharacter` + `IMC_PlayerInputMappingContext` bindings, and multi-map `PetTest`/`L_PetCommands` QA orchestration are ready for P09 (`T08a`–`T08h` passed 11/11 and designated regressions passed 27/27 via `-NullRHI`; interactive Editor PIE verification confirmed complete by the user on 2026-12-07 KST; R1 review gate pending).

## Source Phase Plan and Progress Record

The following preserves the original plan, including historical implementation snapshots, Proposed names, source prerequisites, tests, risks, rollback and progress. Latest recorded results take precedence over historical descriptions of what was still planned; check the live branch before acting.

**Status:** IMPLEMENTATION & VERIFICATION COMPLETE (R1 Review Pending)

**Review gate (planned):** R1; R2 if shared execution or cross-module/lifetime contracts change. Review triggered gaps in input isolation, HUD lifetime, PetTest access and QA execution/cleanup before P09. See [INDEX.md](INDEX.md#risk-based-review-gates) for evidence requirements.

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
| Modify if needed | DebugCode/PetDebugComponent.h/.cpp | DrawManagementTab, DrawSelectedPet, ApplyPendingAction | Gameplay state inspection, command controls and compatible observation; expose only an approved development entry point if PetTest integration needs it | Preserve existing debug window without a Runtime dependency on Editor QA |
| Modify if needed | Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp, PetAIWorldScenario.h/.cpp | Existing discovery, adapter, batch management and system runner | Extend only missing scenarios, supported-world integration and execution eligibility; preserve existing common batch semantics | Reuse current QA execution infrastructure |
| Reuse; modify only approved gaps | Source/BornToEndurePetAITests/QA/GameQADashboard.{h,cpp}, GameQADashboardStyle.h, GameQATestTypes.h; Pet adapter | Existing shared Dashboard View/Action/Diagnostic contracts | Present test controls, progress and results through the common renderer; preserve design and ownership | No duplicate test UI or Runtime-to-Editor dependency |
| Modify if needed | Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp | Existing preparation, execution, cleanup and timeout paths (verify actual symbols) | Extend relevant fixtures and cleanup only for missing P08 requirements | Prevent cross-test state contamination |
| Modify if needed | /Game/Tests/PetAI/BP_FT_PetCommands, /Game/Tests/PetAI/L_PetCommands, Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp | Existing FunctionalTest Actor and system runner | Add or reuse obstacles/Nav/multiple Pet input/integration scenarios | Preserve original PetTest and waves |

**Implementation Details**

- Keys 1–4/all 0 remain Proposed; finalize after P00 conflict check. Connect separate Focus set/clear, Attack issuance, enemy UseSkill, tactic/Recall/Reset to same command contract via Enhanced Input Started. Combined control uses current Focus designation result. Guard point undergoes Nav validation. Test command conflicts during shop/reward/text/ImGui focus.
- HUD displays combat slots, Player Focus, per-command target/result, Guard marker from source snapshots. Restore from current values on widget recreation and unbind Delegate. InteractTarget uses test entry until production target exists.
- Gameplay debug ImGui displays Player Focus, per-Pet target/life generation, execution purpose/sequence/action generation/Move ID, skill phase, roam location, Guard checks and terminal reasons. The shared GameQA Dashboard displays scenario controls and diagnostics; the Editor Pet adapter handles individual/Run All/Abort outside the renderer. For PetTest access, choose a compatible Editor-owned integration or approved minimal development registration/entry point; unregister on shutdown. Hide test execution controls when no safe registration exists. Do not introduce a Runtime dependency on Editor modules.
- Preserve PetTest ImGui access to scenario selection, environment preparation, individual execution, Run All and failure lookup (T08e/T08h). The current Pet QA adapter is documented for `L_PetCommands`; PetTest support is not established. Verify actual entry points and propose the missing integration in the P08 Change Plan. Execute only safe cases in the current world; for others display prerequisites and route the developer to the isolated level. On map change terminate the previous run and verify cleanup before starting the next Fixture.
- Keep display/search filters independent of Run All/Retry Failed scope. T08h environment filtering means explicit execution eligibility, not a change to display filtering; report unsupported scenarios as SKIPPED with reasons and retain the approved aggregation contract. Do not silently drop scenarios.
- Execute Prepare→Execute→condition/event/Timeout→verify Cleanup→next. Compare before/after occupancy and async spawn, Enemy generation/wave/pool, attack/cast timers, Delegate/path/persistent effects/asset loading, Subsystems and reservations. Require independent world or level restart if full reset needed.
- Continue after failure/Timeout only if cleanup succeeds. Cleanup failure stops batch and blocks next execution until reinitialized. Reject duplicate batches. Abort cleans current execution and records cancellation without new execution (present as the existing `Aborted` QA state; retain the original CANCELLED outcome semantics). SKIPPED links unsupported environment or unmet prerequisite reason. Display scenario ID, elapsed time, sequence, GUID/request/execution IDs, result/failure reason and aggregates.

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

**Rollback Boundary**　Remove only P08 input mapping/HUD/marker, PetTest QA integration and test Fixture extensions; preserve pre-existing GameQA Dashboard, Pet runner, batch behavior and command contracts.

**Non-Goals**　Production map placement, new input framework, general UI redesign.

<a id="progress-record"></a>

**Progress Record**　Implementation COMPLETE (2026-12-07 KST) · Runtime/Editor changes in `BornToEndure.Build.cs`, `PetManagerComponent.{h,cpp}`, `DefaultPlayerController.{h,cpp}`, `PlayerCharacter.{h,cpp}`, `PlayerHUDWidget.{h,cpp}`, `PetCompanionCharacter.h`, `PetCompanionAIController.h`, `PetDebugComponent.{h,cpp}`, `BornToEndurePetAITests.Build.cs`, `PetQABatchController.{h,cpp}`, `BornToEndurePetAITestsModule.cpp`, `PetAIWorldScenario.{h,cpp}`, `PetAIInputAndQATests.cpp` · Assets updated via `BornToEndure.PetAI.P08.SetupAssets` (16 `IA_Pet*.uasset`, `IMC_PlayerInputMappingContext.uasset`, `BP_PlayerCharacter.uasset`, `L_PetCommands.umap`; passed 1/1 in `Saved/Logs/P08_SetupAssets.log`) · Prior `-NullRHI` baseline verification (`BornToEndure Win64 Development` Game target excluding `BornToEndurePetAITests`, P08 `11/11` in `Saved/Logs/P08_Tests.log`, regressions `27/27` in `Saved/Logs/P08_Regressions.log`) passed before the Q01/T08 native follow-up edits · Follow-up native Functional Test warning-promotion fix applied in `PlayerHUDWidget.cpp` (`HealthComp`/`ExperienceComp`/`GameStatusWidget`/`PetManagerComp` normal init logs lowered from `Warning` to `Display`) and `PetAIWorldScenario.cpp` (`ExpectAutomationWarningOnce` single-occurrence `AddExpectedMessagePlain` registration for intentional negative-path checks in `T08b`, `T08f`, and `T08g` while preserving runtime warnings) · User rebuilt the Editor target and verified in Normal-RHI Editor (`Saved/Logs/BornToEndure.log` `Test Run 3`, `13:57:27`–`13:58:33` UTC): **24/24** `L_PetCommands` native Functional Tests (**18/18** Q00 + **6/6** P08 `T08a`/`T08b`/`T08c`/`T08d`/`T08f`/`T08g`) passed with `Result={Success}` and zero promoted warnings/errors · Open handoff items: `-NullRHI` Game/CLI re-run on the final commit if required by release policy, and R1 review gate before P09 (interactive Editor PIE verification confirmed complete by the user on 2026-12-07 KST).
