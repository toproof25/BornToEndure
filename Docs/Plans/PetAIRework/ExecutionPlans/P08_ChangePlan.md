# P08 Execution Plan — Game Input, Markers, Observation UI, and Integrated Controls

- **Phase:** P08 ([P08_InputAndImGui.md](../P08_InputAndImGui.md))
- **Branch & Base Snapshot:** `feat/pet-ai-system` @ `7652e7c` (2026-12-07 KST)
- **Worktree Snapshot:** Clean working tree on `feat/pet-ai-system` (`git status --short` empty).
- **Approval Status:** **APPROVED** (User-approved Execution Plan)
- **Execution Status:** **COMPLETE** (Implementation, asset authoring, automated/PIE verification, and doc synchronization finished on 2026-12-07 KST)
- **Verification Status:** **AUTOMATED/PIE PASSED (`11/11` P08, `27/27` regressions, `1/1` `SetupAssets`, Editor & Game builds exit 0) & USER-CONFIRMED MANUAL PIE (2026-12-07 KST); R1 REVIEW GATE PENDING**
- **Review Gate:** **R1 (Planned)**; escalate to **R2** if shared `GameQA` presentation/execution contracts or cross-module/lifetime contracts change. Resolve any triggered gate before P09.

## 1. Objective and Scope

Connect normal gameplay keyboard/aim input, read-only HUD/Guard marker observation, gameplay debug ImGui telemetry/controls, and PetTest/isolated GameQA batch orchestration to the verified P01–P07 Pet AI command pipeline without introducing Runtime-to-Editor dependencies or breaking existing detail/shop/reward selection flows.

- **Requirements:** `R01`–`R13` user controls, `H07`–`H08`, `M04`–`M06`.
- **In Scope:**
  - Enhanced Input bindings (`ETriggerEvent::Started`) for individual/all Pet slot selection, tactics (`Follow`, `Free`, `Guard`, `Stop`, `AutoSkill`), separate Focus set/clear, direct `AttackTarget` (both current-Focus and combined Focus+Attack), `UseSkill`, `Recall`, and `Reset`, with UI/ImGui focus isolation.
  - 16 Digital `UInputAction` assets under `/Game/EnhacedInput/InputAction/`, key mappings added to `/Game/EnhacedInput/IMC_PlayerInputMappingContext`, and CDO wiring on `/Game/Bluepinrts/BP_PlayerCharacter` via official UE 5.8 Editor C++ API (`BornToEndure.PetAI.P08.SetupAssets`).
  - Read-only combat command HUD and Guard world-marker snapshot/visualization on `UPlayerHUDWidget` (preserving `PetSelectionWidget` / `PetDetailWidget` / `ItemStoreWidget` / `LevelUpRewardWidget` selection contracts), with full delegate unbinding and state restoration on widget recreation.
  - Gameplay debug ImGui telemetry and deferred command controls in `UPetDebugComponent` (`#if !UE_BUILD_SHIPPING`).
  - Editor-only PetTest access to the shared `GameQA` Dashboard in `FBornToEndurePetAITestsModule` (supporting both `/Game/Tests/PetAI/L_PetCommands` and `/Game/Maps/PetTest`), explicit environment eligibility (`SKIPPED` with routing reason for isolation-only scenarios in `PetTest`), duplicate batch rejection, cleanup-failure latching (blocking subsequent runs until world reinitialization), and safe Abort/teardown.
  - P08 test authoring and execution (`T08a`–`T08h`), designated regressions (`QA.Foundation`, `CommandPolicy`, `CommandDispatch`, `P01.Lifecycle`, `P02.ItemTransaction`, P07 subset), Editor & Game target builds, and same-task English living documentation synchronization.
- **Non-Goals:** Production map placement, new input framework, general UI redesign, destructive `WBP_PlayerHUDWidget` Designer rewrite, production Pet DA migration (P09), legacy BT removal, Shipping/Cook closure (P09).

## 2. Required Context and Dependencies

Apply repository-root [AGENTS.md](../../../../AGENTS.md) and routed instructions (`Documentation.md`, `Reporting.md`, `Testing.md`, `TestDevelopment.md`, `CppStandards.md`, `EditorAutomation.md`).

- **Governing Plan & Policy:** [P08_InputAndImGui.md](../P08_InputAndImGui.md), [INDEX.md](../INDEX.md), [Architecture.md](../Architecture.md) (§§3, 6–9, 11–12), [PetAIReworkPlanning.md](../../../Guides/PetAIReworkPlanning.md), [Validation.md](../Validation.md), [IntegrationAndTraceability.md](../IntegrationAndTraceability.md).
- **Predecessor Output Contracts (Verified on Live Branch):**
  - [P00_Baseline.md](../P00_Baseline.md#output-contracts): `IMC_PlayerInputMappingContext` has 10 mappings (`WASD`, `Shift`, `Space`, `Mouse XY`, `F`, `LMB`, `Tab`) with no digit keys `1`–`4`/`0`; `Alt+Q` toggles ImGui.
  - [P01_CommandPolicy.md](../P01_CommandPolicy.md#output-contracts): `ReducePetCommand` and all command/outcome/reason enums are complete.
  - [P02_CommandDispatch.md](../P02_CommandDispatch.md#output-contracts): `UPetManagerComponent::SelectPetSlot`/`SelectAllPetSlots`/`DispatchSelected`, `ADefaultPlayerController::SetFocusTarget`/`ClearFocusTarget`/`CaptureFocusTarget`, `APetCompanionCharacter::OnPetCommandResults` are live; read-only snapshot getters and dispatch/focus delegates will be added cleanly for HUD/ImGui observation.
  - [P03_StateTreeExecutor.md](../P03_StateTreeExecutor.md#output-contracts) – [P07_DirectCommands.md](../P07_DirectCommands.md#output-contracts): `DA_Pet_AI_Pilot`, `/Game/AI/Pet/ST_PetCommand`, `APetCommandsFunctionalTest`, `FPetAIWorldScenarioRunner`, `/Game/Tests/PetAI/L_PetCommands` (18 existing actors), and `BornToEndurePetAITests` (`QA/GameQADashboard.{h,cpp}`) are verified complete.
- **Canonical System & Reference Docs:** [UserInterface.md](../../../Systems/UserInterface.md), [PetAIAndCommands.md](../../../Systems/PetAIAndCommands.md), [PlayerAndProgression.md](../../../Systems/PlayerAndProgression.md), [DelegateIndex.md](../../../Reference/DelegateIndex.md), [TestingAndDebugging.md](../../../Reference/TestingAndDebugging.md), [DevelopmentEnvironment.md](../../../Reference/DevelopmentEnvironment.md).

## 3. Material Technical Decisions and Execution Flow

### 3.1 Enhanced Input, Key Map, Focus/Combined Attack, and UI Focus Isolation

- **Conflict-Free Key Bindings (finalized against P00 baseline):**
  - Existing bindings preserved: `WASD` (Move), `LeftShift` (Sprint), `Space` (Jump), `Mouse2D` (Look), `F` (Interact), `LMB` (ClickLeft), `Tab` (PetDetail), `Alt+Q` (ImGui input toggle).
  - New Digital (`Boolean`) `UInputAction` assets under `/Game/EnhacedInput/InputAction/`, all bound to `ETriggerEvent::Started` in `APlayerCharacter::SetupPlayerInputComponent`:
    - Selection: `IA_PetSelect1` (`One`), `IA_PetSelect2` (`Two`), `IA_PetSelect3` (`Three`), `IA_PetSelect4` (`Four`), `IA_PetSelectAll` (`Zero`).
    - Tactics & settings: `IA_PetFollow` (`Z`), `IA_PetFree` (`X`), `IA_PetGuard` (`C`), `IA_PetStop` (`V`), `IA_PetAutoSkill` (`B`).
    - Focus & direct commands: `IA_PetSetFocus` (`T`), `IA_PetClearFocus` (`Y`), `IA_PetAttack` (`G`), `IA_PetRecall` (`R`), `IA_PetUseSkill` (`E`, avoiding `Alt+Q` overlap), `IA_PetReset` (`BackSpace`).
- **Centralized Gameplay Input Entry & Isolation (`ADefaultPlayerController`):**
  - `APlayerCharacter` input callbacks delegate directly to `ADefaultPlayerController` handlers so keyboard input, ImGui controls, and automated PIE/Functional tests share the exact same gate and dispatch path.
  - `ADefaultPlayerController::CanProcessGameplayPetCommands() const` blocks gameplay Pet commands whenever any UI/focus barrier is active:
    1. `IsPaused()`
    2. `bStoreOpen` (Merchant Store open)
    3. `PlayerHUDWidgetInstance->IsPetDetailVisible()` (Pet Detail open)
    4. `PlayerHUDWidgetInstance->IsLevelUpRewardOpen()` (Level-Up Reward widget active in viewport)
    5. Slate editable text focus (`FSlateApplication::Get().HasFocusedDescendants` / focused widget type `SEditableText` / `SMultiLineEditableText` when Slate is initialized)
    6. ImGui keyboard capture (`#if !UE_BUILD_SHIPPING`: `ImGui::GetCurrentContext() && (ImGui::GetIO().WantCaptureKeyboard || ImGui::GetIO().WantTextInput)`), plus a test-only override flag (`#if WITH_DEV_AUTOMATION_TESTS`) to deterministically verify ImGui-capture isolation under `-NullRHI`.
  - **Guard Nav Validation:** `HandlePetTacticGuardInput` / `TryIssuePetGuardAtLocation(const FVector& WorldPoint)` projects `WorldPoint` via `UNavigationSystemV1::ProjectPointToNavigation`; if Nav projection fails, it rejects cleanly without mutating any Pet's existing Guard tactic, anchor, or marker.
  - **Focus & Combined Attack (`T08g`, R11):**
    - `TryIssuePetFocusTarget(AActor* Target)` calls `SetFocusTarget(Target)` only (0 Pet movement/attack commands dispatched). On success, broadcasts `OnPetCommandFocusChanged`.
    - `TryIssuePetAttackFromCurrentFocus()` captures `CaptureFocusTarget()` once and dispatches `EPetCommandKind::Attack`.
    - `TryIssuePetCombinedFocusAttack(AActor* Target)` calls `SetFocusTarget(Target)` first; **only** if this designation succeeds does it dispatch `Attack` using the newly returned snapshot. On failure, 0 commands are dispatched and any prior Focus target is never reused.
    - `TryIssuePetUseSkill()` inspects the selected Pet(s) and dispatches `EnemySkill` (with captured Focus snapshot) or `SupportSkill` (Self) through `UPetManagerComponent::DispatchSelected`.
  - **Snapshot & Notification Extensions on `UPetManagerComponent`:**
    - Add read-only getters: `GetSelectedSlot()`, `IsAllSlotsSelected()`, `GetPetInSlot(int32)`, `GetSlotPetId(int32)`, `GetLastDispatchResults()`, `GetLastOrderSequence()`.
    - Add native multicast delegates: `OnPetCommandSelectionChanged` and `OnPetCommandDispatched(const TArray<FPetCommandDispatchResult>&)`.

### 3.2 Read-Only Command HUD and Guard Marker Lifecycle (`UPlayerHUDWidget`)

- **Zero Breakage of Existing WBP & Shop/Detail/Reward Flows:**
  - Existing `PetSelectionWidget`, `PetDetailWidget`, `ItemStoreWidget`, and `LevelUpRewardWidget` selection contracts remain completely untouched.
  - `UPlayerHUDWidget` adds optional `BindWidgetOptional` text blocks (`PetCommandSlotsText`, `PetFocusStatusText`, `PetCommandResultText`, `PetGuardMarkerText`) with a lightweight programmatic fallback overlay created inside `RootCanvasPanel` when the optional widgets are not authored in `WBP_PlayerHUDWidget`. This guarantees in-game feedback with ImGui off without requiring risky binary WBP edits.
  - Track active `ULevelUpRewardWidget` via `TWeakObjectPtr<ULevelUpRewardWidget>` so `IsLevelUpRewardOpen()` accurately reports reward modal state.
- **Source-Snapshot Restoration & Delegate Lifecycle (`T08b`):**
  - `InitializeWidget(APlayerCharacter*)` unbinds any prior command delegates (`UnbindCommandDelegates()`), binds to `UPetManagerComponent` (`OnPetAdded`, `OnPetRemoved`, `OnPetCommandSelectionChanged`, `OnPetCommandDispatched`), each owned Pet (`OnPetCommandResults`, `OnPetLifeStateChanged`), and `ADefaultPlayerController` (`OnPetCommandFocusChanged`), and immediately calls `RefreshCommandHUDFromSnapshots()`.
  - `NativeDestruct()` calls `UnbindCommandDelegates()` and clears HUD-owned `GuardMarkers` / cached snapshot arrays so widget destruction and recreation leave 0 stale delegates and 0 residual markers.
  - **Guard Markers (`FPetGuardMarkerSnapshot`):** Derived exclusively from authoritative `APetCompanionCharacter::GetCommandState()` (`Tactic == EPetTactic::Guard && bHasGuardLocation`), keyed per `(SlotNumber, PetId)` so multiple Pets guarding the same coordinate maintain distinct slot-keyed markers; coordinate updates, `Reset`, tactic changes, and Pet removal immediately synchronize markers (residual = 0), and failed Guard commands preserve prior markers unchanged. In PIE/Game `NativeTick`, renders non-colliding world-space debug rings/labels (`DrawDebugCircle`/`DrawDebugString`) at each active marker coordinate; read-only snapshot getters expose exact marker count, slots, and coordinates for automated verification.
  - HUD never mutates gameplay/simulation state.

### 3.3 Gameplay Debug ImGui Telemetry and Controls (`UPetDebugComponent`)

- Under `#if !UE_BUILD_SHIPPING`:
  - Extend `DrawManagementTab` and `DrawSelectedPet` with read-only Command & AI telemetry sourced from `ADefaultPlayerController`, `UPetManagerComponent`, `APetCompanionCharacter::GetCommandState()`, and `APetCompanionAIController`:
    - Player Focus (Actor name, enemy `ActivationGeneration`, currency).
    - Per-Pet `LifeState`, `LifeGeneration`, `PossessGeneration`, `Tactic`, `bStop`, `bAutoSkill`, `GuardLocation`, Active/Pending/Resume orders (`Kind`, `OrderSequence`, `ActionGeneration`, `Stage`), `DesiredExecutionKey` vs `ActiveExecutionKey` (`Action`, `ApproachPurpose`, `DestinationRevision`), `ActiveMove` `FAIRequestID`, `RetainedCombatTarget` + generation, active skill phase (`Casting`/`Cooldown`/`Ready`), roam attempts/location, Guard batch count & `LastDirectAttackFailureReason`, active interaction `ExecutionId`, and recent terminal `FPetCommandResult` entries.
  - Extend `FPendingPetAction` / `ApplyPendingAction` with deferred command actions (Slot 1–4/All select, Follow/Free/Guard/Stop/AutoSkill/Recall/Reset/Attack/UseSkill) routed through `ADefaultPlayerController` / `UPetManagerComponent` after ImGui window close.
  - Zero Runtime-to-Editor dependency: `UPetDebugComponent` does NOT reference `BornToEndurePetAITests` or any Editor module.

### 3.4 Editor-Only PetTest GameQA Access, Environment Eligibility, and Batch Hardening

- **Editor-Owned Integration (No Runtime Dependency):**
  - `FBornToEndurePetAITestsModule` registers its `FImGuiDelegates::OnWorldDebug(World)` panel for both `/Game/Tests/PetAI/L_PetCommands` (isolated level) and `/Game/Maps/PetTest` (integrated observation level). Panel teardown unregisters on `OnWorldCleanup` and `ShutdownModule`. In Game/Shipping targets, `BornToEndurePetAITests` is excluded completely, so test execution controls never appear.
  - Reuse `GameQA::DrawDashboard` (`QA/GameQADashboard.{h,cpp}`), `GameQADashboardStyle.h`, and `GameQATestTypes.h` as-is (no breaking changes to shared presentation contracts).
- **Testable Batch Orchestrator (`Source/BornToEndurePetAITests/PetQABatchController.{h,cpp}`):**
  - Extract Pet QA environment eligibility, duplicate batch rejection, Abort handling, cleanup-failure latching, and Run All / Retry Failed orchestration into `FPetQABatchController` used by `FBornToEndurePetAITestsModule` and directly testable in Automation (`T08e`, `T08f`, `T08h`):
    - **Environment Eligibility (`T08e`, `T08h`):** Classify each scenario as `SafeInPetTestAndIsolated` or `IsolatedLevelOnly`. Display/search filters remain independent of Run All / Retry Failed scope. When Run All / Retry Failed encounters an `IsolatedLevelOnly` scenario in `PetTest`, it does not silently drop it — it records `EGameQATestState::Skipped` with an explicit reason and routing guidance to `/Game/Tests/PetAI/L_PetCommands`. Safe scenarios execute directly via `FPetAIWorldScenarioRunner` with full Prepare → Execute → Cleanup verification.
    - **Duplicate Batch Rejection (`T08h`):** Reject any new `RunAll`, `RetryFailed`, or `RunSelected` request while a run or batch is already active (`RequestError` populated, active batch undisturbed).
    - **Cleanup Failure Latch (`T08d`, `T08h`):** On `bCleanupSucceeded == false`, immediately stop the batch (0 subsequent scenarios started) and latch `bWorldRequiresReinit = true` (paired with `UnsafeScenarioWorlds`), blocking all further runs until world reinitialization.
    - **Abort (`T08f`):** Cleanly abort the running scenario, verify cleanup, record `EGameQATestState::Aborted`, and terminate the batch with 0 subsequent scenarios started.
  - Add a test-only `InjectCleanupFailureForTest()` hook on `FPetAIWorldScenarioRunner` for deterministic `T08d` and `T08h` verification.

### 3.5 Editor / Asset Authoring Route and Deviations

- **Selected Supported Route:** Official UE 5.8 C++ Editor API via `UnrealEditor-Cmd.exe` (`BornToEndure.PetAI.P08.SetupAssets`, excluded from routine regression filters), consistent with P03–P07. Direct Epic Unreal MCP (`unreal-mcp`) is not used for batch asset creation; verify Unreal Editor is closed before full UBT builds.
- **Deviations / Confirmations:**
  - `WBP_PlayerHUDWidget` binary asset is preserved untouched by using `BindWidgetOptional` + programmatic fallback inside `RootCanvasPanel`, eliminating WBP Designer breakage risk while satisfying in-game HUD display with ImGui off.
  - `QA/GameQADashboard.{h,cpp}`, `GameQADashboardStyle.h`, and `GameQATestTypes.h` are reused without modification unless an unexpected compilation/contract gap is encountered (if a shared QA contract edit becomes necessary, escalate to R2 review).
  - Key `IA_PetUseSkill` is mapped to `E` instead of `Q` to avoid colliding with `Alt+Q` (ImGui input toggle).

## 4. Approval-Relevant Contracts

### `Source/BornToEndure/Component/PetManagerComponent.h` (Additions)

```cpp
int32 GetSelectedSlot() const { return SelectedSlot; }
bool IsAllSlotsSelected() const { return bSelectAll; }
APetCompanionCharacter* GetPetInSlot(int32 SlotNumber) const;
FGuid GetSlotPetId(int32 SlotNumber) const;
uint64 GetLastOrderSequence() const { return LastOrderSequence; }
const TArray<FPetCommandDispatchResult>& GetLastDispatchResults() const { return LastDispatchResults; }

DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandSelectionChanged, UPetManagerComponent*);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandDispatched, const TArray<FPetCommandDispatchResult>&);
FOnPetCommandSelectionChanged OnPetCommandSelectionChanged;
FOnPetCommandDispatched OnPetCommandDispatched;
```

### `Source/BornToEndure/Core/DefaultPlayerController.h` (Additions)

```cpp
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandFocusChanged, const TOptional<FPetCommandFocus>&);
FOnPetCommandFocusChanged OnPetCommandFocusChanged;

bool CanProcessGameplayPetCommands() const;
bool HandlePetSelectSlotInput(int32 SlotNumber);
bool HandlePetSelectAllInput();
TArray<FPetCommandDispatchResult> HandlePetTacticFollowInput();
TArray<FPetCommandDispatchResult> HandlePetTacticFreeInput();
TArray<FPetCommandDispatchResult> HandlePetTacticGuardInput();
TArray<FPetCommandDispatchResult> TryIssuePetGuardAtLocation(const FVector& WorldPoint);
TArray<FPetCommandDispatchResult> HandlePetStopToggleInput();
TArray<FPetCommandDispatchResult> HandlePetAutoSkillToggleInput();
TOptional<FPetCommandFocus> HandlePetSetFocusInput();
TOptional<FPetCommandFocus> TryIssuePetFocusTarget(AActor* Target);
bool HandlePetClearFocusInput();
TArray<FPetCommandDispatchResult> HandlePetAttackInput();
TArray<FPetCommandDispatchResult> TryIssuePetCombinedFocusAttack(AActor* Target);
TArray<FPetCommandDispatchResult> HandlePetUseSkillInput();
TArray<FPetCommandDispatchResult> HandlePetRecallInput();
TArray<FPetCommandDispatchResult> HandlePetResetInput();
```

### `Source/BornToEndure/UI/PlayerHUDWidget.h` (Additions)

```cpp
struct FPetGuardMarkerSnapshot
{
    int32 SlotNumber = 0;
    FGuid PetId;
    FVector Location = FVector::ZeroVector;
};

struct FPetCombatSlotSnapshot
{
    int32 SlotNumber = 0;
    FGuid PetId;
    FString DisplayName;
    bool bOccupied = false;
    bool bSelected = false;
    EPetLifeState LifeState = EPetLifeState::Alive;
    EPetTactic Tactic = EPetTactic::Follow;
    bool bStop = false;
    bool bAutoSkill = true;
    bool bHasGuardLocation = false;
    FVector GuardLocation = FVector::ZeroVector;
};

// Optional BindWidget hooks + programmatic RootCanvasPanel fallback
UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PetCommandSlotsText;
UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PetFocusStatusText;
UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PetCommandResultText;
UPROPERTY(meta = (BindWidgetOptional)) TObjectPtr<UTextBlock> PetGuardMarkerText;

bool IsPetDetailVisible() const { return bIsPetDetailWidgetVisible; }
bool IsLevelUpRewardOpen() const;
void RefreshCommandHUDFromSnapshots();
const TArray<FPetCombatSlotSnapshot>& GetCombatSlotSnapshots() const;
const TArray<FPetGuardMarkerSnapshot>& GetGuardMarkerSnapshots() const;
const TArray<FPetCommandDispatchResult>& GetLatestCommandResultSnapshots() const;
FString GetDisplayedFocusSummary() const;
```

## 5. Exact Change Targets

| Action | Path | Purpose |
|---|---|---|
| Edit | `Source/BornToEndure/BornToEndure.Build.cs` | Re-enable `"Slate"` and `"SlateCore"` in `PrivateDependencyModuleNames` for `FSlateApplication` / `SEditableText` UI focus isolation |
| Edit | `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h`, `PetCompanionAIController.h` | Expose friend `FPetP08InputTestAccess` (`PetCompanionCharacter.h`) and `GetRoamGoal()` (`PetCompanionAIController.h`) for P08 tests |
| Edit | `Source/BornToEndure/Component/PetManagerComponent.h/.cpp` | Add slot/selection/last-dispatch snapshot getters and `OnPetCommandSelectionChanged` / `OnPetCommandDispatched` delegates |
| Edit | `Source/BornToEndure/Core/DefaultPlayerController.h/.cpp` | Add UI/ImGui focus isolation gate (`CanProcessGameplayPetCommands`), `OnPetCommandFocusChanged`, Nav-validated Guard issuance, Focus/combined-Attack/tactic/skill/Recall/Reset gameplay handlers |
| Edit | `Source/BornToEndure/Character/Player/PlayerCharacter.h/.cpp` | Declare 16 Pet `UInputAction` `UPROPERTY`s and bind `ETriggerEvent::Started` in `SetupPlayerInputComponent` forwarding to `ADefaultPlayerController` |
| Edit | `Source/BornToEndure/UI/PlayerHUDWidget.h/.cpp` | Add read-only combat slot / Focus / command result / Guard marker HUD snapshots, optional `BindWidgetOptional` + fallback overlay, `NativeDestruct` unbinding & cleanup, and `IsLevelUpRewardOpen` tracking |
| Edit | `Source/BornToEndure/DebugCode/PetDebugComponent.h/.cpp` | Add read-only Command/AI telemetry (Focus, life/possess/action generations, execution key, Move ID, skill phase, roam, Guard checks, terminal reasons) and deferred command controls (`#if !UE_BUILD_SHIPPING`) |
| Add | `Source/BornToEndurePetAITests/PetQABatchController.h/.cpp` | Editor-only Pet QA environment eligibility (`SafeInPetTestAndIsolated` vs `IsolatedLevelOnly` → `SKIPPED`), duplicate batch rejection, cleanup-failure latch, and Abort orchestration |
| Edit | `Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp` | Enable GameQA Dashboard in both `L_PetCommands` and `PetTest` PIE using `FPetQABatchController`; register P08 scenario metadata and cleanup-failure/environment routing |
| Edit | `Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp` | Add P08 PIE Functional scenarios (`T08a`, `T08b`, `T08c`, `T08d`, `T08f`, `T08g`), test-only cleanup-failure injection hook, and `CreateAndSaveP08TestAssets` (`BornToEndure.PetAI.P08.SetupAssets`) |
| Add | `Source/BornToEndurePetAITests/PetAIInputAndQATests.cpp` | Automation tests covering `T08a`–`T08h` (including `T08e`/`T08h` PetTest eligibility/SKIPPED/duplicate-batch/cleanup-failure latch and `T08a`/`T08b`/`T08c`/`T08g` input/HUD/marker/focus isolation) |
| Add (Editor API) | `/Game/EnhacedInput/InputAction/IA_PetSelect1`..`IA_PetSelect4`, `IA_PetSelectAll`, `IA_PetFollow`, `IA_PetFree`, `IA_PetGuard`, `IA_PetStop`, `IA_PetAutoSkill`, `IA_PetSetFocus`, `IA_PetClearFocus`, `IA_PetAttack`, `IA_PetRecall`, `IA_PetUseSkill`, `IA_PetReset` | 16 Digital `UInputAction` assets created via `BornToEndure.PetAI.P08.SetupAssets` |
| Edit (Editor API) | `/Game/EnhacedInput/IMC_PlayerInputMappingContext` | Append 16 conflict-free Pet command key mappings while preserving all 10 existing mappings |
| Edit (Editor API) | `/Game/Bluepinrts/BP_PlayerCharacter` | Wire the 16 `UInputAction` default properties on the Blueprint CDO and compile/save |
| Edit (Editor API) | `/Game/Tests/PetAI/L_PetCommands` | Place P08 `APetCommandsFunctionalTest` actors while preserving all 18 existing P03–P07 actors |
| Edit (Docs) | `Docs/Systems/UserInterface.md`, `Docs/Systems/PetAIAndCommands.md`, `Docs/Systems/PlayerAndProgression.md`, `Docs/Reference/DelegateIndex.md`, `Docs/Reference/TestingAndDebugging.md`, `Docs/Plans/PetAIRework/P08_InputAndImGui.md`, `Docs/Plans/PetAIRework/INDEX.md`, `Docs/Plans/PetAIRework/ExecutionPlans/P08_ChangePlan.md` | Synchronize new input/HUD/Guard-marker/ImGui/PetTest-QA contracts, exhaustive delegate entries, P08 test inventory, and Progress Record in English within the same task |

## 6. Verification Plan and `검증 TODO`

- **Build Verification:**
  - Close Unreal Editor if open; run `Build.bat` for `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` (confirm `Binaries/Win64/BornToEndure.target` excludes `BornToEndurePetAITests`).
- **Asset Authoring & Readback:**
  - Run `UnrealEditor-Cmd.exe` with `-ExecCmds="Automation RunTests BornToEndure.PetAI.P08.SetupAssets"` (excluded from routine regressions) and verify all 16 `IA_Pet*` assets, `IMC_PlayerInputMappingContext` mappings, `BP_PlayerCharacter` CDO bindings, and `L_PetCommands` P08 actors load and compile cleanly.
- **Automated & Functional Tests (`T08a`–`T08h` + Designated Regressions):**
  - Run `BornToEndure.PetAI.P08.T08+BornToEndure.PetAI.P08.PIE.` covering all 8 P08 scenarios (`T08a`–`T08h`).
  - Run designated regressions: `BornToEndure.QA.Foundation+BornToEndure.Pet.CommandPolicy+BornToEndure.Pet.CommandDispatch+BornToEndure.Pet.P01.Lifecycle+BornToEndure.Pet.P02.ItemTransaction+BornToEndure.PetAI.P07.T07`.
  - Run `git diff --check`.
- **Manual Editor PIE Verification (User Handoff — `-NullRHI` cannot verify rendering/live keyboard/ImGui visual layout):**
  - Open `PetTest` and `L_PetCommands` in interactive Unreal Editor PIE, verify live keyboard shortcuts (`1`–`4`/`0`, `Z`/`X`/`C`/`V`/`B`/`T`/`Y`/`G`/`R`/`E`/`BackSpace`), HUD overlay & Guard world markers with ImGui off, shop/detail/reward selection regression, and `Alt+Q` ImGui (`UPetDebugComponent` telemetry + `Pet QA | Compact v3` dashboard in `PetTest` and `L_PetCommands`).

### `검증 TODO`

- [x] (Agent) `BornToEndureEditor Win64 Development` 및 `BornToEndure Win64 Development` 빌드 성공(exit 0) 및 `BornToEndure.target`의 `BornToEndurePetAITests` 미포함 확인
- [x] (Agent) `BornToEndure.PetAI.P08.SetupAssets` 1/1 통과 (`Saved/Logs/P08_SetupAssets.log`) 및 16개 `IA_Pet*`, `IMC_PlayerInputMappingContext`, `BP_PlayerCharacter`, `L_PetCommands` 로드·컴파일 확인
- [x] (Agent) P08 자동/기능 테스트(`BornToEndure.PetAI.P08.T08+BornToEndure.PetAI.P08.PIE.`) `T08a`–`T08h` 전수 통과 확인 (`11/11` in `Saved/Logs/P08_Tests.log`)
- [x] (Agent) 지정 회귀(`BornToEndure.QA.Foundation`, `CommandPolicy`, `CommandDispatch`, `P01.Lifecycle`, `P02.ItemTransaction`, `P07.T07`, `P07.PIE`) 전수 통과 확인 (`27/27` in `Saved/Logs/P08_Regressions.log`)
- [x] (Agent) `git diff --check` 통과 및 영문 Living Docs / DelegateIndex / P08 Progress Record 동기화 확인
- [x] (User / Manual PIE) `PetTest` 및 `L_PetCommands` 에디터 PIE에서 실제 키보드 단축키, ImGui OFF 상태의 HUD/Guard 마커 표시, 상점·상세·레벨업 보상 선택 회귀, `Alt+Q` ImGui(`PetDebugComponent` 및 `Pet QA` 대시보드) 시각·입력 동작 확인 (User-confirmed complete on 2026-12-07 KST)

## 7. Risks, Compatibility, and Rollback Boundary

- **Risks:**
  - Mixing command slot selection (`1`–`4`/`0`) with `PetSelectionWidget` detail/shop selection could alter shop/reward recipients -> mitigated by keeping `PetSelectionWidget` / `SelectedStorePet` / `ULevelUpRewardWidget` completely independent from `UPetManagerComponent::SelectedSlot`.
  - `BP_PlayerCharacter` CDO edit or `IMC_PlayerInputMappingContext` edit could drop existing mappings -> mitigated by appending only missing mappings in `CreateAndSaveP08TestAssets` and verifying all 10 baseline mappings remain intact.
  - Widget recreation leaking delegates or Guard markers -> mitigated by explicit `UnbindCommandDelegates()` in both `InitializeWidget` and `NativeDestruct`, verified by `T08b`.
- **Rollback Boundary:** Remove only P08 input actions/mappings/handlers, HUD command/marker observation, `UPetDebugComponent` command telemetry, `PetQABatchController` / `PetTest` QA registration, and P08 test fixtures; pre-existing GameQA Dashboard, P01–P07 runtime/test contracts, and shop/detail/reward flows remain intact.
