# P07 Execution Plan — Direct Attack, Guard Checks, and Direct Search Integration

- **Phase:** P07 ([P07_DirectCommands.md](../P07_DirectCommands.md))
- **Branch & Base Snapshot:** `feat/pet-ai-system` @ `dc4c709` (2026-12-07 KST)
- **Worktree Snapshot:** Uncommitted P03–P06 runtime/test/asset/doc changes plus unrelated `D GEMINI.md` and untracked `BornToEndure.zip`, `Docs/Plans/GameQAFramework.md`, `Docs/Plans/PetAIRework/ExecutionPlans/P06_ChangePlan.md`, `Source/BornToEndurePetAITests/PetAISkillExecutionTests.cpp`, `Source/BornToEndurePetAITests/QA/`. Preserve all unrelated/prior edits; edit only approved P07 targets.
- **Approval Status:** **APPROVED** (explicit user approval granted on 2026-12-07 KST)
- **Execution Status:** **COMPLETE** (all approved runtime C++, Editor test C++, assets, GameQA metadata, R2 review fixes, and English living docs synchronized)
- **Verification Status:** **PASSED (R2 CLEARED)** — Editor + Game builds exit 0, `Binaries/Win64/BornToEndure.target` excludes `BornToEndurePetAITests`, `P07.SetupAssets` 1/1 passed, P07 11/11 passed (`P07_Verification_Final.log`), P01/P02/P05/P06 regressions 27/27 passed (`P07_Regressions_Final.log`), `git diff --check` exit 0, R2 independent read-only review cleared (`PASS WITH MINOR NOTES`). Manual Editor PIE `Alt+Q` ImGui check remains a user handoff item.
- **Review Gate:** **R2 CLEARED (2026-12-07 KST)** — Initial review flagged 3 Medium findings (Guard exterior-Pet `ProvenOutside` classification, `StartInteraction`/`StartNormalAttack` arrival-revalidation re-entry, and `T07b.GuardNavUnavailable` Guard setup/anchor); all 3 resolved and re-verified (`PASS WITH MINOR NOTES`).

## 1. Objective and Scope

Connect direct `AttackTarget` execution, Guard one-batch bounded position checks, and direct `InteractTarget` (via a minimal runtime contract and Editor-only test Actor) to the single StateTree executor (`/Game/AI/Pet/ST_PetCommand`), shared movement ownership (`ActiveMove`), normal combat firing authority, and command result lifetimes.

- **Requirements:** `R03`–`R05`, `R07`–`R13`, `D01`–`D02`, `D05`–`D08`, `F02`–`F05`, `H03`–`H07`, `M07`.
- **In Scope:**
  - Direct `AttackTarget` runtime execution with Follow/Free boundary bypass, target retention across nearer enemies, non-reward-conditional kill confirmation (`Completed`) vs. `TargetLost` vs. `PathFailed`, Recall/auto-return replacement, Focus independence, D01 Stop retention, and D08 post-skill resume.
  - Guard one-batch bounded position check per direct `AttackTarget` order (`ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, `NoLineOfSight`), minimal runtime revalidation without opening a second batch, shared generation-keyed backoff, and Guard/anchor/marker preservation on failure.
  - Minimal runtime Pet interaction interface (`IPetInteractable`) with zero dependency on concrete test classes, paired with an Editor-only test Actor (`APetTestInteractionTarget`) in `BornToEndurePetAITests`.
  - Direct `InteractTarget` execution (`Approaching` with D06 boundary bypass -> `Interacting` leaf), reservation acquisition/revalidation/release, cancellable (`Interaction`) vs. non-cancellable protected (`CommittedInteraction`) execution, Pet-only authority revocation on Downed/removal, late-notification fencing, and D05/D07 tactic/Stop retention.
  - Authoring `/Game/AI/Pet/ST_PetCommand` (`Interacting` leaf) and `/Game/Tests/PetAI/L_PetCommands` (P07 Functional Test actors + test target fixture) via official UE 5.8 Editor C++ API (`BornToEndure.PetAI.P07.SetupAssets`), plus shared GameQA ImGui registration.
  - P07 tests (`T07a`–`T07i`), P05/P06/P01/P02 regressions, Editor & Game target builds, R2 independent review, and same-task English living documentation synchronization.
- **Non-Goals:** Production chest/device/pickup/destruction gameplay, actual device damage implementation, EQS activation, player input/HUD bindings (P08), production Pet DA migration (P09), legacy BT/player interaction modification.

## 2. Required Context and Dependencies

Apply repository-root [AGENTS.md](../../../../AGENTS.md) and mandatory routed instructions (`Documentation.md`, `Reporting.md`, `Testing.md`, `TestDevelopment.md`, `CppStandards.md`, `EditorAutomation.md`) before executing in a new session.

- **Governing Plan & Policy:** [P07_DirectCommands.md](../P07_DirectCommands.md), [INDEX.md](../INDEX.md), [Architecture.md](../Architecture.md) (§§6–12), [PetAIReworkPlanning.md](../../../Guides/PetAIReworkPlanning.md), [Validation.md](../Validation.md), [IntegrationAndTraceability.md](../IntegrationAndTraceability.md).
- **Predecessor Output Contracts (Verified Compatible on Live Branch):**
  - [P01_CommandPolicy.md](../P01_CommandPolicy.md#output-contracts): `ReducePetCommand` already implements `Attack`/`Interact`/`Recall`/`EnemySkill`/`SupportSkill`, `Interaction`/`CommittedInteraction` protection, D01–D08, `bBypassBoundary`, and all required outcomes/reasons (**no policy edits required**).
  - [P02_CommandDispatch.md](../P02_CommandDispatch.md#output-contracts): `ADefaultPlayerController` Focus snapshots (`SetFocusTarget`/`ClearFocusTarget`/`CaptureFocusTarget`) are fully decoupled from Pet movement/commands; `UPetManagerComponent::DispatchSelected` provides fixed slots and sequence snapshots (**no Focus/dispatch edits required**).
  - [P03_StateTreeExecutor.md](../P03_StateTreeExecutor.md#output-contracts): Single `UStateTreeAIComponent`, `PossessGeneration` fencing, `FPetAIExecutionKey`, `BornToEndurePetAITests`, `/Game/Tests/PetAI/L_PetCommands`.
  - [P04_MovementAndAnchor.md](../P04_MovementAndAnchor.md#output-contracts): Unified `ActiveMove` (`FPetMoveRequestTracker`), `EPetAIApproachPurpose::{NormalAttack, ActiveSkill, Interaction, Return, Roam}`, `EvaluatePetApproachArrival`, `EvaluatePetGuardBoundary`.
  - [P05_CombatAndRoaming.md](../P05_CombatAndRoaming.md#output-contracts): `GrantNormalAttackAuthority`/`RevokeNormalAttackAuthority`, generation-fixed `CurrentTargetRef`, `ECC_WorldStatic` LOS (`HasLineOfSightToEnemy`), `FPetFailedTargetBackoffTable`.
  - [P06_ActiveSkill.md](../P06_ActiveSkill.md#output-contracts): `Casting` leaf priority, cast protection, `OnActiveSkillCastEnded`, `OnEffectiveActiveSkillChanged`, D02/D03/D07/D08 runtime flow.
- **Canonical System & Reference Docs:** [PetAIAndCommands.md](../../../Systems/PetAIAndCommands.md), [EnemiesAndStatusEffects.md](../../../Systems/EnemiesAndStatusEffects.md), [DelegateIndex.md](../../../Reference/DelegateIndex.md), [TestingAndDebugging.md](../../../Reference/TestingAndDebugging.md), [DevelopmentEnvironment.md](../../../Reference/DevelopmentEnvironment.md).

## 3. Material Technical Decisions and Execution Flow

### 3.1 Direct `AttackTarget`, Confirmed Kill, and Boundary Rules

- Remove the premature `FindNormalAttackPosition` call from `APetCompanionCharacter::BuildCommandEligibility` for `Attack`. That call currently rejects Follow out-of-boundary direct attacks as `ProvenOutside` (`SettingsChanged`) and would cause double-batching in Guard. Keep receipt-time checks to target specification, `ABaseEnemyCharacter` support (`UnsupportedTarget` for generic damageable actors), `EvaluateCombatTargetEligibility` currency, and XY `bNeedsMovement`.
- Distinguish confirmed enemy kill from pool deactivation/Destroy without relying on reward-conditional `OnEnemyKilled`:
  - Record `LastKilledGeneration = DeathGeneration` in `ABaseEnemyCharacter::HandleDeath` regardless of `bGrantPetReward`, expose `WasGenerationKilled(uint32 ExpectedGeneration) const`, and broadcast native `OnEnemyDeathConfirmed(ABaseEnemyCharacter*, uint32 DeathGeneration)` before `OnEnemyKilled` and pool return.
  - `APetCompanionAIController` tracks the active direct `Attack` order `(OrderSequence, LifeGeneration, ActionGeneration)` in `FDirectAttackOrderState` and binds `OnEnemyDeathConfirmed` (unbinding on target change, completion, cancellation, `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`).
  - Terminal mapping: confirmed kill -> `Completed`; target Destroy/deactivation/generation mismatch -> `Failed(TargetLost)`; invalid/unreachable path or Guard failure -> `Failed(PathFailed)`.
- Extend `FindNormalAttackPosition` with `bool bBypassBoundary = false` and optional `int32* OutCandidatesChecked = nullptr` (defaults preserve all P05/P06 callers).
  - Follow and Free direct `Attack` pass `bBypassBoundary = true` (temporary Follow boundary bypass; retain target even when closer enemies appear; suppress autonomous detection while active; reevaluate tactic/anchor/roaming on termination).
  - Valid `AttackTarget` replaces unprotected autonomous `Returning` and explicit `Recall`, cancelling in-flight `ActiveMove` immediately so stale move completions cannot affect the new order.
  - D01: direct normal attack completion preserves `bStop = true`.
  - D08: manual skill interrupting direct `Attack` suspends it into `State.Resume` preserving `OrderSequence`; on resume, `ActionGeneration` increments without emitting `Accepted` again, and `FDirectAttackOrderState` revalidates the resumed execution and emits exactly one terminal result.

### 3.2 Guard One-Batch Check and Failure Preservation (§9, H04)

- Keep geometric impossibility strictly separate from candidate search budget exhaustion:
  - Return `ProvenOutside` only when `Dist2D(EnemyLocation, BoundaryAnchor) > ReturnBoundaryRadius + AttackRange` (consistent with Combat XY range; never convert `MaxAttackPointCandidates` exhaustion into `ProvenOutside`).
  - When Nav is unconfigured/unavailable (`!Navigation || !NavData`) and current position is not valid, return `NavUnavailable`.
  - When radial sampling under `bHasBoundary` runs, orient `BaseDir` from `EnemyLocation` toward `BoundaryAnchor` (fallback to `PetLocation`) to center candidates on the Guard overlap arc while strictly respecting `MaxAttackPointCandidates`. Return `SearchExhausted` when candidate budget is exhausted without geometric proof, `NoLineOfSight` when reachable points lack LOS, and `Unreachable` on path failure.
- Enforce **at most one search batch per Guard direct `Attack` order** (`DirectAttackState.bSearchBatchExecuted`, incrementing `BatchCountForOrder` and `TotalDirectAttackBatchesExecuted`):
  - A new explicit direct `Attack` order always receives one fresh batch even if `FailedTargetBackoff` holds an earlier failure for that target.
  - On batch failure (`ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, `NoLineOfSight`), record failure into shared `FailedTargetBackoff` (so subsequent autonomous redetection honors generation-keyed backoff until Nav/range/Anchor/target changes or expiry), record `LastDirectAttackFailureReason`, and terminate via `FinishDirectCommand(..., Failure, PathFailed)` while preserving Guard tactic, `GuardLocation`, and marker.
  - Once a Guard direct `Attack` order has executed its one batch, runtime checks during `Approaching` or `Attacking` perform minimal validity checks only (current target eligibility, resolved point / current position range + LOS + Guard boundary). If invalidated, record backoff and terminate cleanly without opening a second search batch for the same order.

### 3.3 Runtime Interaction Contract (`IPetInteractable`) and `InteractTarget` (§9, R13, D05–D07)

- Define minimal runtime contract in `Source/BornToEndure/Interface/PetInteractable.h`; keep `Interface/Interactable.h` and `Component/InteractionComponent.cpp` untouched to guarantee zero player/shop regressions.
- Place concrete test Actor `APetTestInteractionTarget` in Editor-only `Source/BornToEndurePetAITests/` to preserve UHT reflection cleanly with zero Runtime-to-Test dependencies and clean Shipping/Cook exclusion.
- `BuildCommandEligibility(Interact)`: unset target -> `InvalidTarget`; Actor without `IPetInteractable` -> `UnsupportedTarget`; ineligible, lifetime token mismatch, wrong world, or destroyed -> `TargetLost`; otherwise compute `bNeedsMovement` from `ApproachLocation` and `InteractionRangeCm`.
- Execution lifecycle in `APetCompanionAIController` and `FPetSTTask_Interacting` (`EPetAIAction::Interacting`):
  - **Suppression & Damage:** From approach through termination, suppress autonomous enemy detection, autonomous normal attacks, and all `AutoSkill`. Incoming damage and `Downed` continue normally.
  - **Approach (D06):** Bypass Follow/Guard boundaries, acquire single-owner reservation (`TryReservePetInteraction`), validate complete path to `ApproachLocation`, and enter `Approaching(Interaction)` (or `Interacting` directly if already in range). If replaced/cancelled/failed during approach, cancel `ActiveMove` and call `ReleasePetReservation`.
  - **Start & Protection:** On entering `Interacting`, stop movement and revoke normal attack authority; revalidate target weak ref, eligibility, lifetime token, arrival range (`EvaluatePetApproachArrival(Interaction)`), and reservation (`HasValidPetReservation`). Allocate monotonic `ExecutionId`, enter policy stage `Interaction`, and invoke `TryStartPetInteraction` once per `ExecutionId` (reconciling synchronous immediate results and delayed callbacks through one single-application path).
  - If `!bIsCancellable`, immediately enter policy stage `CommittedInteraction` (protected interval deferring the newest valid direct order into `State.Pending`).
  - **Cancellable Cancellation:** Invalidate Pet-side movement/execution authority first, then call `TryCancelPetInteraction` so the target confirms safe cancellation and releases reservation.
  - **Non-Cancellable Downed / Removal:** `EnterDowned`, `EndPlay`, `OnUnPossess`, and `StopForDowned` immediately call `RevokePetInteractionAuthority()` which invalidates Pet-side authority/callbacks only; for committed non-cancellable work, do NOT prematurely release the target's reservation. The target retains its reservation until actual execution termination, releases it once, and any late callback is ignored by `(PossessGeneration, OrderSequence, ActionGeneration, ExecutionId, LifetimeToken)` fencing so a new Pet or new intent is unaffected.
  - **Completion / Failure (D05, D07):** Finalize via `FinishDirectCommand` preserving prior tactic and `bStop`, then promote any deferred `Pending` order or reevaluate tactic.

### 3.4 Deviations and No-Change Confirmations

- `AI/Pet/PetCommandPolicy.h/.cpp`: Verified already complete for P07 requirements; keep untouched.
- `Core/DefaultPlayerController.h/.cpp`: Verified Focus isolation already complete; keep untouched.
- `Interface/Interactable.h`, `Component/InteractionComponent.cpp`: Keep untouched.
- `Character/Enemy/BaseEnemyCharacter.h/.cpp`: Added to scope for reliable non-reward-conditional kill confirmation required by P07.
- **Editor/MCP Backend Selection:** Direct Epic Unreal MCP (`unreal-mcp`) exposes `StateTreeTools` as inspection-only (`DevelopmentEnvironment.md`). Use the verified official UE 5.8 C++ Editor API route via `UnrealEditor-Cmd.exe` (`BornToEndure.PetAI.P07.SetupAssets`) to recompile/save `/Game/AI/Pet/ST_PetCommand` and update `/Game/Tests/PetAI/L_PetCommands`, consistent with P04–P06. Verify Unreal Editor is closed before full UBT builds.

## 4. Approval-Relevant Contracts

### `Source/BornToEndure/Interface/PetInteractable.h` (New)

```cpp
UENUM(BlueprintType)
enum class EPetInteractionResultKind : uint8
{
    Succeeded = 0,
    Failed,
    TargetLost,
    Cancelled
};

struct BORNTOENDURE_API FPetInteractionQuery
{
    bool bEligible = false;
    uint64 LifetimeToken = 0;
    FVector ApproachLocation = FVector::ZeroVector;
    float InteractionRangeCm = 120.f;
    bool bCancellableAfterStart = true;
};

struct BORNTOENDURE_API FPetInteractionResult
{
    uint64 ExecutionId = 0;
    uint64 LifetimeToken = 0;
    FGuid PetId;
    EPetInteractionResultKind Kind = EPetInteractionResultKind::Failed;
    EPetCommandReason Reason = EPetCommandReason::EffectFailed;
};

DECLARE_DELEGATE_OneParam(FOnPetInteractionFinished, const FPetInteractionResult&);

UINTERFACE(MinimalAPI)
class UPetInteractable : public UInterface
{
    GENERATED_BODY()
};

class BORNTOENDURE_API IPetInteractable
{
    GENERATED_BODY()
public:
    virtual bool QueryPetInteraction(const APetCompanionCharacter* Pet, FPetInteractionQuery& OutQuery) const = 0;
    virtual bool TryReservePetInteraction(const APetCompanionCharacter* Pet, uint64 ExpectedLifetimeToken, uint64& OutReservationId) = 0;
    virtual bool HasValidPetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken) const = 0;
    virtual bool TryStartPetInteraction(APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken,
        uint64 ExecutionId, const FOnPetInteractionFinished& OnFinished, bool& bOutIsCancellable,
        TOptional<FPetInteractionResult>& OutImmediateResult) = 0;
    virtual bool TryCancelPetInteraction(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExecutionId) = 0;
    virtual void ReleasePetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId) = 0;
};
```

### Runtime Class Contract Additions

- **`ABaseEnemyCharacter`** (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h`):
  - `DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEnemyDeathConfirmed, ABaseEnemyCharacter*, uint32 /*DeathGeneration*/);`
  - `FOnEnemyDeathConfirmed OnEnemyDeathConfirmed;`
  - `bool WasGenerationKilled(uint32 ExpectedGeneration) const;`
- **`APetCompanionCharacter`** (`Source/BornToEndure/Character/Pet/PetCompanionCharacter.h`):
  - `bool EnterDirectCommandStage(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration, EPetCommandStage NewStage);`
  - `void FinishDirectCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration, EPetCommandKind ExpectedKind, EPetCommandSignal Signal, EPetCommandReason Reason);`
- **`PetStateTreeTasks`** (`Source/BornToEndure/AI/Pet/PetStateTreeTasks.h`):
  - Append `Interacting` to `EPetAIAction`.
  - Add `FPetSTTask_Interacting : public FPetSTTask_Idle` (`DisplayName = "Pet Interacting"`, `bShouldCallTick = true`).
- **`APetCompanionAIController`** (`Source/BornToEndure/Character/Pet/PetCompanionAIController.h`):
  - `EPetAttackPointFailureReason FindNormalAttackPosition(const FCombatTargetRef& TargetRef, FVector& OutLocation, bool& bOutAlreadyInAttackPosition, bool bBypassBoundary = false, int32* OutCandidatesChecked = nullptr) const;`
  - `bool StartInteraction(const FPetAIExecutionKey& Key, uint64 Generation);`
  - `EStateTreeRunStatus UpdateInteraction(const FPetAIExecutionKey& Key, uint64 Generation);`
  - `void StopInteraction(const FPetAIExecutionKey& Key, uint64 Generation);`
  - `void RevokePetInteractionAuthority();`
  - Diagnostic getters: `GetLastDirectAttackBatchCount()`, `GetTotalDirectAttackBatchCount()`, `GetLastDirectAttackFailureReason()`, `GetActiveInteractionExecutionId()`.

## 5. Exact Change Targets

| Action | Path (Repo-Relative or Unreal Path) | Method / Route | Concrete Purpose |
|---|---|---|---|
| Add | `Source/BornToEndure/Interface/PetInteractable.h` | New C++ header | Minimal runtime Pet interaction contract (`IPetInteractable`, query/result/callback) |
| Modify | `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h/.cpp` | Existing C++ edit | Non-reward-conditional `LastKilledGeneration`, `WasGenerationKilled`, `OnEnemyDeathConfirmed` |
| Modify | `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h/.cpp` | Existing C++ edit | Fix `BuildCommandEligibility` for `Attack`/`Interact`, add `EnterDirectCommandStage`/`FinishDirectCommand`, revoke interaction authority on Downed/EndPlay |
| Modify | `Source/BornToEndure/AI/Pet/PetStateTreeTasks.h/.cpp` | Existing C++ edit | Add `EPetAIAction::Interacting` and `FPetSTTask_Interacting` |
| Modify | `Source/BornToEndure/Character/Pet/PetCompanionAIController.h/.cpp` | Existing C++ edit | Direct `AttackTarget` execution & death tracking, Guard 1-batch check & minimal runtime revalidation, Follow bypass, `InteractTarget` approach/reservation/execution/cancellation/committed protection/fencing |
| Keep | `Source/BornToEndure/Interface/Interactable.h`, `Source/BornToEndure/Component/InteractionComponent.cpp`, `Source/BornToEndure/AI/Pet/PetCommandPolicy.h/.cpp`, `Source/BornToEndure/Core/DefaultPlayerController.h/.cpp` | Verified read-only | Preserve player/shop interaction, P01 policy, and P02 Focus contracts untouched |
| Add | `Source/BornToEndurePetAITests/PetTestInteractionTarget.h/.cpp` | New Editor test C++ | `APetTestInteractionTarget` implementing `IPetInteractable` with instrumented approach point, range, lifetime token, single-owner reservation, execution ID dedup, cancellable/non-cancellable & late-callback injection |
| Modify | `Source/BornToEndure/Tests/PetAITargetTests.cpp` | Existing test C++ edit | Add World Automation `T07c` (`TargetLossAndStalePath`) and `T07f` (`UnsupportedAttackTarget`) |
| Add | `Source/BornToEndurePetAITests/PetAIDirectCommandTests.cpp` | New Editor test C++ | Add World Automation `T07b` (`GuardNavUnavailable`) and `T07h` (`InteractionLifecycle` with 2 Pets) |
| Modify | `Source/BornToEndurePetAITests/PetAIWorldScenario.h/.cpp` | Existing test C++ edit | Add `Interacting` leaf to `ST_PetCommand` builder, add P07 PIE Functional scenarios (`T07a`, `T07b`, `T07d`, `T07e`, `T07g`, `T07h`, `T07i`), and add `CreateAndSaveP07TestAssets` (`BornToEndure.PetAI.P07.SetupAssets`) |
| Modify | `Source/BornToEndurePetAITests/BornToEndurePetAITestsModule.cpp` | Existing test UI edit | Register P07 scenario metadata & stage mappings in shared GameQA `Pet AI 시험` ImGui panel |
| Modify | `/Game/AI/Pet/ST_PetCommand` | Official UE 5.8 API (`BornToEndure.PetAI.P07.SetupAssets`) | Add `Interacting` leaf under `Autonomous` (immediately after `Casting`), compile, and save |
| Modify | `/Game/Tests/PetAI/L_PetCommands` | Official UE 5.8 API (`BornToEndure.PetAI.P07.SetupAssets`) | Place 7 P07 `APetCommandsFunctionalTest` actors and `APetTestInteractionTarget` fixture while preserving P03–P06 actors and terrain fixtures |
| Modify | `Docs/Systems/PetAIAndCommands.md`, `Docs/Systems/EnemiesAndStatusEffects.md`, `Docs/Reference/DelegateIndex.md`, `Docs/Reference/TestingAndDebugging.md`, `Docs/Plans/PetAIRework/P07_DirectCommands.md`, `Docs/Plans/PetAIRework/INDEX.md` | English living doc sync | Synchronize P07 runtime contracts, exhaustive delegates (`OnEnemyDeathConfirmed`, `FOnPetInteractionFinished`), test/ImGui coverage, Progress Record, Output Contracts, and R2 gate status |

## 6. Validation Plan and Acceptance Criteria

### P07 Test Matrix (`T07a`–`T07i`)

| Test ID | Layer & Exact Automation Path | Key Assertions |
|---|---|---|
| `T07a` | PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.PIE.T07a_DirectAttackTactics` | Follow direct `AttackTarget` B outside boundary -> closer C appears -> actual firing/damage kills B (`Completed`) -> Follow returns inside boundary; Free resumes roaming after termination |
| `T07b` | PIE Functional (`L_PetCommands`) + World Automation: `BornToEndure.PetAI.P07.PIE.T07b_GuardDirectAttackBatch`, `BornToEndure.PetAI.P07.T07b.GuardNavUnavailable` | Internal valid point attacks; geometric non-overlap (`ProvenOutside`), candidate exhaustion (`SearchExhausted`, not `ProvenOutside`), unconfigured Nav (`NavUnavailable`) each run exactly 1 batch per order, retain Guard/anchor/marker, apply shared backoff to same-generation autonomous redetection, clear on Nav/range change, grant 1 fresh batch on new explicit order |
| `T07c` | World Automation (`PetAITargetTests.cpp`): `BornToEndure.PetAI.P07.T07c.TargetLossAndStalePath` | Pending attack during cast, pool reuse during movement, Destroy/reactivate/disconnect, stale move completion after new order -> old-target damage 0, distinguish `TargetLost`/`PathFailed`/`Completed`, new order continues |
| `T07d` | PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.PIE.T07d_RecallReplacementAndSkill` | Stop + Recall -> Focus change retains Recall (0 transitions) -> `AttackTarget A` replaces Recall -> `UseSkill B` completes (D02/D08 evaluated, A resumes & completes); separate run completes `AttackTarget A` alone and retains Stop (D01) |
| `T07e` | PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.PIE.T07e_AttackDuringAutoReturn` | Follow Pet auto-returning from outside boundary -> `AttackTarget B` cancels return & invalidates injected stale return completion -> B killed -> Follow boundary reevaluated and Pet returns inside |
| `T07f` | World Automation (`PetAITargetTests.cpp`): `BornToEndure.PetAI.P07.T07f.UnsupportedAttackTarget` | Autonomous detection selects `ABaseEnemyCharacter` only; explicit `AttackTarget` and `InteractTarget` on generic damageable `AActor` return `Rejected(UnsupportedTarget)`; attacks/interactions on generic Actor = 0 |
| `T07g` | PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.PIE.T07g_DirectInteractionPriority` | `InteractTarget` outside Follow/Guard with nearby enemies & Stop -> revokes existing attack, bypasses boundary (D06), applies incoming damage normally during approach, starts/completes once, 0 automatic skills / 0 new autonomous shots, retains prior tactic & Stop (D05) |
| `T07h` | World Automation (`PetAIDirectCommandTests.cpp`) + PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.T07h.InteractionLifecycle`, `BornToEndure.PetAI.P07.PIE.T07h_InteractionCancellation` | Two Pets + `APetTestInteractionTarget`: approach replacement frees reservation; cancellable start cancels with target confirmation & reservation release; non-cancellable start defers new direct order; Downed/removal revokes Pet authority immediately while target holds reservation until actual termination (2nd Pet denied until actual termination, then succeeds); target loss & late completion produce 0 effects on new Pet/intent |
| `T07i` | PIE Functional (`L_PetCommands`): `BornToEndure.PetAI.P07.PIE.T07i_SkillGuardInteractCrossover` | Guard + Stop: `InteractTarget` during protected `Casting` is deferred, suppresses older D02 Follow override, runs after cast and preserves Guard+Stop; skill approach failure preserves Guard+Stop (D07); prior direct `Attack` resumes after skill only if still valid (else `TargetLost`) |

### Designated Regressions (Exclude All `SetupAssets`)

- `BornToEndure.Pet.CommandPolicy` (`T01a`–`T01m`)
- `BornToEndure.Pet.CommandDispatch` (`T02a`–`T02e`)
- `BornToEndure.PetAI.P05.*` (`T05c`, `T05d`, `T05f`, `T05g`, `T05m`, `PIE.TargetRetention`, `PIE.GuardCombat`, `PIE.FreeRoam`)
- `BornToEndure.PetAI.P06.*` (`T06a`, `T06c`, `T06d`, `T06e`, `T06f`, `PIE.T06b_CastProtection`, `PIE.T06e_StopSkillTactics`, `PIE.T06g_SkillApproachInvalidation`)

### Acceptance Criteria

- Guard checks strictly 1 batch per direct `Attack` order; Guard/Anchor/marker preserved on every failure.
- Focus-only `SetFocusTarget`/`ClearFocusTarget` causes 0 movement or attack transitions.
- Stale movement request IDs / old generations affect new requests 0 times.
- Autonomous firing and automatic skills during direct `InteractTarget` = 0; incoming damage/Downed remain functional; reservation released once on actual termination or confirmed safe cancellation; late results have 0 effect on new Pets.
- Record candidate batch count, target generation, prior Abort, and result IDs per scenario in test logs.
- `BornToEndure Win64 Development` builds cleanly with `BornToEndurePetAITests` excluded from `Binaries/Win64/BornToEndure.target`.

### Verification Checklist

- **Agent-Executed Checks (After Implementation Approval):**
  - [x] `git diff --check` passes with 0 whitespace/line-ending errors.
  - [x] `Build.bat` builds `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` (exit 0); verify `Binaries/Win64/BornToEndure.target` excludes `BornToEndurePetAITests`.
  - [x] `UnrealEditor-Cmd.exe` runs `BornToEndure.PetAI.P07.SetupAssets` cleanly; verify `/Game/AI/Pet/ST_PetCommand` (`Interacting` leaf) and `/Game/Tests/PetAI/L_PetCommands` (7 P07 test actors + fixture, preserving P03–P06) compile and save.
  - [x] All 4 P07 World Automation tests pass (`T07b.GuardNavUnavailable`, `T07c`, `T07f`, `T07h.InteractionLifecycle`).
  - [x] All 7 P07 PIE Functional tests pass in `L_PetCommands` (`T07a`, `T07b`, `T07d`, `T07e`, `T07g`, `T07h`, `T07i`) with batch count, generation, prior Abort, and result ID evidence logged.
  - [x] All designated P01/P02/P05/P06 regression tests pass (`SetupAssets` excluded).
  - [x] R2 independent read-only review executed against actual diff, affected tests, and verification logs (or explicitly reported as outstanding if unavailable).
- **User / Manual Editor Checks (Post-Completion Handoff):**
  - [ ] Open `/Game/Tests/PetAI/L_PetCommands` in Unreal Editor PIE, open `Alt+Q` shared `Pet AI 시험` ImGui panel, and visually confirm P07 scenario discovery, individual/batch execution, diagnostics, and cleanup.

## 7. Risks and Rollback Boundary

- **Candidate Exhaustion vs. Geometric Impossibility:** Never convert `MaxAttackPointCandidates` exhaustion into `ProvenOutside`; keep budget exhaustion as `SearchExhausted` (unknown/bounded retry).
- **Non-Cancellable Reservation Leakage / Premature Transfer:** On Downed/removal during `CommittedInteraction`, revoke only Pet-side authority and callbacks; leave reservation release strictly to the target's actual execution end so a second Pet cannot steal an active external side effect.
- **P05/P06 Compatibility:** Preserve `FindNormalAttackPosition` default parameter behavior, `Casting` highest priority in `ST_PetCommand`, and all P05/P06 combat/skill invariants.
- **Rollback Boundary:** Removing `PetInteractable.h`, `FPetSTTask_Interacting` (`ST_PetCommand` `Interacting` leaf), Controller direct attack/interaction tracking, `ABaseEnemyCharacter::OnEnemyDeathConfirmed`, and P07 test files/actors restores the verified P05/P06 baseline cleanly.

## 8. Execution and Completion Record (2026-12-07 KST)

- **Builds (`D:\EpicGames\UE_5.8\Engine\Build\BatchFiles\Build.bat`):**
  - `BornToEndureEditor Win64 Development`: **Succeeded (exit 0)** after final R2 fixes.
  - `BornToEndure Win64 Development`: **Succeeded (exit 0)** after final R2 fixes; `Binaries/Win64/BornToEndure.target` verified to contain **0** references to `BornToEndurePetAITests`.
- **Asset Authoring (`UnrealEditor-Cmd.exe -unattended -nop4 -nosplash -NullRHI`):**
  - `BornToEndure.PetAI.P07.SetupAssets`: **1/1 Passed (exit 0)** (`Saved/Logs/BornToEndure.log`); recompiled & saved `/Game/AI/Pet/ST_PetCommand` (`Interacting` leaf immediately after `Casting`) and `/Game/Tests/PetAI/L_PetCommands` (7 P07 `APetCommandsFunctionalTest` actors + `PetAI_P07Fixture_InteractionTarget`, preserving P03–P06).
- **P07 Verification Suite (`Saved/Logs/P07_Verification_Final.log`):**
  - Filter: `BornToEndure.PetAI.P07.T07+BornToEndure.PetAI.P07.PIE.` (`SetupAssets` excluded).
  - Result: **11/11 Passed (exit 0)** — `T07a_DirectAttackTactics` (`OrderB=2 GenB=1 OrderD=4`), `T07b_GuardDirectAttackBatch` (`총배치=4 마지막배치=1 마지막사유=2 대상세대=1 결과ID=6`), `T07b.GuardNavUnavailable` (`Seq1=1 Seq2=2 세대=1 총배치=2 마지막배치=1 사유=3`, `Guard=1`), `T07c.TargetLossAndStalePath` (`ReuseSeq=3 KillSeq=4 FarSeq=5 NextSeq=6`), `T07d_RecallReplacementAndSkill` (`SkillSeq=5 AttackASeq=4 D01Seq=7 시전=1`), `T07e_AttackDuringAutoReturn` (`PriorAbortMoveId=6 OrderB=2 GenB=1`), `T07f.UnsupportedAttackTarget`, `T07g_DirectInteractionPriority` (`Order=4 Token=1 시작=1 자동스킬=0`), `T07h_InteractionCancellation` (`시작=3 취소=1 거부=1 해제=4 Pet2Seq=10`), `T07h.InteractionLifecycle` (`시작=6 취소=1 예약거부=1 예약해제=6`), `T07i_SkillGuardInteractCrossover` (`SkillSeq=10 InvalidAttackSeq=9 시전=2`).
- **Designated Regressions (`Saved/Logs/P07_Regressions_Final.log`):**
  - Filter: `BornToEndure.Pet.CommandPolicy+BornToEndure.Pet.CommandDispatch+BornToEndure.PetAI.P05.T05+BornToEndure.PetAI.P05.PIE.+BornToEndure.PetAI.P06.T06+BornToEndure.PetAI.P06.PIE.` (`SetupAssets` excluded).
  - Result: **27/27 Passed (exit 0)** (P01 6, P02 5, P05 8, P06 8).
- **R2 Independent Read-Only Review Gate:**
  - Initial review flagged 3 Medium defects (Guard exterior-Pet `ProvenOutside` misclassification, `StartInteraction`/`StartNormalAttack` arrival-revalidation loop, `T07b.GuardNavUnavailable` Guard setup & Follow `BoundaryAnchor`) and Low cleanups. All fixes were applied, rebuilt across Editor & Game targets, re-tested (11/11 P07 + 27/27 regressions), and re-verified as **`PASS WITH MINOR NOTES`** (non-blocking notes carried to P08 awareness: `NotifyCommandStateChanged()` broadcast ordering before `OnPetCommandResults.Broadcast`, plus optional extra edge-case test coverage).
- **Out-of-Scope / Worktree Preservation:**
  - Verified untouched: `Interface/Interactable.h`, `Component/InteractionComponent.cpp`, `AI/Pet/PetCommandPolicy.h/.cpp`, `Core/DefaultPlayerController.h/.cpp`, and unrelated untracked `Docs/Plans/BornToEndure_QA_Astra_Optimized_Prompt.md`.
- **Pending Manual Editor Handoff:**
  - Open `/Game/Tests/PetAI/L_PetCommands` in Unreal Editor PIE, toggle `Alt+Q` shared `Pet QA | Compact v3` (`Pet AI 시험`) ImGui panel, and visually confirm P07 discovery, execution, diagnostics, and cleanup.
