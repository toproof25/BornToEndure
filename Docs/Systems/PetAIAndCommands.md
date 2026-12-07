# Pet AI and Tactical Commands

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (base `dc4c709`, updated for P07 direct commands on 2026-12-07 KST). `/Game/AI/Pet/ST_PetCommand` (7 leaves under `Autonomous`: `Casting`, `Interacting`, `Returning`, `Approaching`, `Attacking`, `Roaming`, `Idle`) was compiled and saved via official UE 5.8 Editor API (`BornToEndure.PetAI.P07.SetupAssets`). Legacy `BT_Pet`, `BB_Pet`, `DA_Pet_AI_Pilot`, and `BP_PetCompanionAIController` Blueprint graphs remain unverified wherever current inspection evidence is unavailable. See [Development Environment](../Reference/DevelopmentEnvironment.md) for backend capabilities and limitations.

## 1. Purpose and Boundaries

This system governs Pet autonomous combat decision-making, player-issued tactical commands, single-brain AI controller lifecycle (mutually exclusive Behavior Tree vs UE 5.8 StateTree execution), generation-fenced execution keys, and StateTree transition conditions/tasks.

**Responsibilities:**
- Pure, deterministic tactical command state reduction (`ReducePetCommand` in `PetCommandPolicy.{h,cpp}`).
- Player command target selection and multi-slot batch dispatch (`ADefaultPlayerController::SetFocusTarget`/`CaptureFocusTarget`, `UPetManagerComponent::SelectPetSlot`/`SelectAllPetSlots`/`DispatchSelected`).
- Single-brain `AAIController` managing either a legacy Behavior Tree or a `UStateTreeAIComponent` per Pet, fenced by `PossessGeneration` (`APetCompanionAIController`).
- StateTree execution key contract, reevaluation event (`Pet.AI.Event.Reevaluate`), conditions, and leaf tasks (`PetStateTreeTasks.{h,cpp}`).
- Active Behavior Tree services and tasks for `EPetAIExecutorType::BehaviorTree` Pets (`BTService_PetRadar`, `BTService_PetActiveSkill`, `BTTask_MoveToAttackPosition`, `BTTask_PetAttack`).

**Exclusions:**
- Pet roster ownership, stats, items, synergies, and Downed state persistence belong to [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md).
- Basic attack projectile firing and active skill execution/cooldowns belong to [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).
- Player-owned shared enemy cache (`UEnemyDetectorComponent`) belongs to [Player and Progression](./PlayerAndProgression.md).
- Editor-only StateTree test harness (`BornToEndurePetAITests`) belongs to [Testing and Debugging](../Reference/TestingAndDebugging.md).

---

## 2. Structure and Entry Points

| Class / Struct / Function | Role | Source Path |
|---|---|---|
| `APetCompanionAIController` (`AAIController`) | Single-brain AI controller (`bStartAILogicOnPossess = false`); manages BT vs StateTree startup (`TryStartPetAI`, `SetAndRunBehaviorTree`, `StopForDowned`), `PossessGeneration` fencing, execution key transitions (`NotifyCommandStateChanged`, `SetDesiredExecutionKey`, `RequestStateTreeReevaluation`, `CommitActiveExecutionKey`, `ClearActiveExecutionKey`), unified single movement tracker (`ActiveMove` via `FPetMoveRequestTracker` across `Returning`/`Approaching`/`Roaming`), slot-staggered Pet-centered `ECC_GameTraceChannel3` enemy detection (`DetectCombatCandidates`), target retention, Guard/Follow/Free normal attack position supply (`FindNormalAttackPosition` with `bBypassBoundary` and candidate counting + `ECC_WorldStatic` object-type LOS + `FPetFailedTargetBackoffTable`), direct `AttackTarget` execution with Guard one-batch enforcement, minimal runtime revalidation, confirmed enemy death tracking (`OnEnemyDeathConfirmed` / `WasGenerationKilled`), and diagnostic getters (`GetLastDirectAttackBatchCount`, `GetTotalDirectAttackBatchCount`, `GetLastDirectAttackFailureReason`), single normal-attack authority token handoff (`StartNormalAttack`/`UpdateNormalAttack`/`StopNormalAttack`), direct `InteractTarget` lifecycle (`StartInteraction`/`UpdateInteraction`/`StopInteraction`/`RevokePetInteractionAuthority`, `GetActiveInteractionExecutionId`, single-owner reservation, cancellable vs `CommittedInteraction`, late-callback fencing), and Free roaming lifecycle (`FindBoundedRoamPoint`, `StartRoam`/`UpdateRoam`/`StopRoam`) | `Source/BornToEndure/Character/Pet/PetCompanionAIController.h`, `Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp` |
| `IPetInteractable` (`UPetInteractable`) | Minimal runtime Pet interaction contract decoupling `APetCompanionCharacter`/`APetCompanionAIController` from concrete content or Editor test actors (`EPetInteractionResultKind`, `FPetInteractionQuery`, `FPetInteractionResult`, `FOnPetInteractionFinished`, `QueryPetInteraction`, `TryReservePetInteraction`, `HasValidPetReservation`, `TryStartPetInteraction`, `TryCancelPetInteraction`, `ReleasePetReservation`) | `Source/BornToEndure/Interface/PetInteractable.h` |
| `ReducePetCommand()` & Policy Types | Pure command reducer (`EPetCommandKind`, `EPetTactic`, `EPetCommandStage`, `EPetCommandSignal`, `EPetCommandOutcome`, `EPetCommandReason`, `FPetCommand`, `FPetCommandState`, `FPetCommandContext`, `FPetCommandDecision`) | `Source/BornToEndure/AI/Pet/PetCommandPolicy.h`, `Source/BornToEndure/AI/Pet/PetCommandPolicy.cpp` |
| `PetStateTreeTasks` | `EPetAIAction` (`Idle`, `ProbeA`, `ProbeB`, `Returning`, `Approaching`, `Attacking`, `Roaming`, `Casting`, `Interacting`), `EPetAIApproachPurpose`, `EPetAttackPointFailureReason`, `EPetAutonomousChoice`, `FPetAutonomousPriorityInput`, `EvaluatePetAutonomousPriority`, `FPetFailedTargetBackoff`, `FPetFailedTargetBackoffTable`, `FPetAIExecutionKey`, `FPetMoveRequestTracker`, `FPetArrivalCheckInput`, `EvaluatePetApproachArrival`, `EvaluatePetGuardBoundary`, `GetPetAIReevaluateEventTag()` (`"Pet.AI.Event.Reevaluate"`), `FPetSTCondition_PetAlive`, `FPetSTCondition_ExecutionKeyChanged`, `FPetSTCondition_DesiredAction`, `FPetSTTask_Idle`, `FPetSTTask_ReturnAwareIdle`, `FPetSTTask_Returning`, `FPetSTTask_Approaching`, `FPetSTTask_Attacking`, `FPetSTTask_Roaming`, `FPetSTTask_Casting`, `FPetSTTask_Interacting` | `Source/BornToEndure/AI/Pet/PetStateTreeTasks.h`, `Source/BornToEndure/AI/Pet/PetStateTreeTasks.cpp` |
| `UBTService_PetRadar` | Reads player's `UEnemyDetectorComponent` cache, updates Blackboard (`TargetEnemy`, `bIsTooFar`, `bInAttackRange`, `MoveTargetLocation`) | `Source/BornToEndure/AI/Pet/BTService_PetRadar.h`, `Source/BornToEndure/AI/Pet/BTService_PetRadar.cpp` |
| `UBTService_PetActiveSkill` | Reads radar target & `bIsTooFar` and requests `UPetCombatComponent::TryUseActiveSkill` | `Source/BornToEndure/AI/Pet/BTService_PetActiveSkill.h`, `Source/BornToEndure/AI/Pet/BTService_PetActiveSkill.cpp` |
| `UBTTask_MoveToAttackPosition` | Issues/refreshes `MoveTo(MoveTargetLocation)` with `AcceptanceRadius` (`60cm`) until path-following is `Idle` (`OwnerActorKey` and `MaxDistanceToOwner` are declared in `.h` but unused in `.cpp`; leash checks run in `UBTService_PetRadar`) | `Source/BornToEndure/AI/Pet/BTTask_MoveToAttackPosition.h`, `Source/BornToEndure/AI/Pet/BTTask_MoveToAttackPosition.cpp` |
| `UBTTask_PetAttack` | Validates `TargetEnemy` via `UPetCombatComponent::IsValidAttackTarget` and drives `SetAttackTarget` / `ClearAttackTarget` (does not call `StartAttack` / `StopAttack`; `bFaceTargetBeforeAttack` in `.h` is unused in `.cpp`) | `Source/BornToEndure/AI/Pet/BTTask_PetAttack.h`, `Source/BornToEndure/AI/Pet/BTTask_PetAttack.cpp` |
| `UBTService_DetectEnemy` | **Legacy** BT service casting enemies to legacy `ABaseEnemy` | `Source/BornToEndure/AI/Pet/BTService_DetectEnemy.h`, `Source/BornToEndure/AI/Pet/BTService_DetectEnemy.cpp` |

---

## 3. Execution and Data Flow

### 3.1 Command Dispatch Pipeline (Controller → Manager → Character → Reducer → AI)

```mermaid
flowchart TD
    Focus["ADefaultPlayerController\nSetFocusTarget / CaptureFocusTarget\n(FPetCommandFocus: Actor + FCombatTargetRef)"] -.->|"Optional target snapshot"| Dispatch
    Select["UPetManagerComponent\nSelectPetSlot(1..4) / SelectAllPetSlots"] --> Dispatch["DispatchSelected(CommandTemplate)\nAllocate monotonic OrderSequence\nSnapshot selected slots 1..4"]
    Dispatch -->|"Revalidate per slot"| Recv["APetCompanionCharacter::ReceivePetCommand\nCheck authority, ownership, PetId, Alive, Ready,\nSupportsPetCommands (StateTree only)"]
    Recv --> Reduce["ReducePetCommand(CommandState, Event, Context)\n(Pure deterministic state transition)"]
    Reduce --> Commit["Commit CommandState = Decision.NextState"]
    Commit -->|"If UsesStateTreeExecutor()"| NotifyAI["AI->NotifyCommandStateChanged()\nBuild FPetAIExecutionKey -> Send Pet.AI.Event.Reevaluate\n(only when DesiredExecutionKey changes)"]
    NotifyAI --> Broadcast["OnPetCommandResults.Broadcast(Decision.Results)"]
```

- **Slot selection & reentrancy (`UPetManagerComponent`):** `DispatchSelected` allocates a monotonic `OrderSequence = ++LastOrderSequence` and pre-populates results (`{Rejected, Gone}`) for all selected occupied slots. Before delivering to each Pet, it re-verifies `!bEndingPlay`, world/owner authority, slot `PetId` match, `PetList` membership, and `FollowPawn == Owner` so synchronous removals or reentrant dispatches inside `OnPetCommandResults` cannot corrupt later recipients.
- **Executor eligibility:** `APetCompanionCharacter::ReceivePetCommand` rejects legacy BehaviorTree Pets with `EPetCommandReason::UnsupportedExecutor` (`SupportsPetCommands()` requires `UsesStateTreeExecutor()` or test override `bSupportsPetCommandsForTest`).

### 3.2 Pure Command Policy (`ReducePetCommand`)

- **Lifetime & sequence guards:** Requires valid matching `PetId`, matching `LifeGeneration`, and strictly increasing `OrderSequence` (`==` → `Duplicate`, `<` → `Stale`). `Downed` and `Removed` signals cancel `Active`, `Pending`, and `Resume` with `Downed` / `Gone` (`Gone` dominates) and block future submissions.
- **Settings commands (`ApplySetting` — immediate `Accepted` + `Completed`):**
  - `SetAutoSkill`: toggles `bAutoSkill` without interrupting active commands.
  - `SetTactic`: updates `Tactic` (`Follow`, `Guard`, `Free`) and `GuardLocation`; cancels `Pending`, `Resume`, and non-protected `Active` (`SettingsChanged`).
  - `SetStop`: updates `bStop`; if `true`, cancels `Pending`, `Resume`, and non-protected `Active`.
  - `Reset`: sets `Follow`, clears `GuardLocation`, sets `bStop = false` (preserves `bAutoSkill`), and cancels `Pending`, `Resume`, and non-protected `Active`.
- **Protected stages & single-slot deferral:**
  - `Casting` and `CommittedInteraction` cannot be preempted by new direct commands or settings changes.
  - A new direct command arriving during a protected stage supersedes any existing `Pending` (`Superseded`/`Replaced`), stores itself in `Pending` (recording `bPendingIssuedUnderStop`), and returns `Deferred`.
- **Preemption & Attack suspension:**
  - Incoming direct commands supersede `Resume`.
  - If non-protected `Active` is `Attack` and incoming is `EnemySkill` or `SupportSkill`, `Active` is suspended into `Resume` (preserving its `OrderSequence`) and the skill executes immediately with a new `ActionGeneration`.
  - Otherwise, non-protected `Active` is superseded and the incoming command begins immediately.
- **Stage transitions & completion:**
  - `EnterStage` enforces `Approach → {Casting, Attack, Interaction}` and `Interaction → CommittedInteraction`, strictly matched by `(OrderSequence, ActionGeneration)`.
  - Completing `EnemySkill` that was issued under `Stop` (when `LastDirectSequence == Sequence && LastResetSequence < Sequence`) restores each field independently: `LastTacticSequence < Sequence` restores `Tactic = Follow` and clears `GuardLocation`, while `LastStopSequence < Sequence` restores `bStop = false`.
  - `ContinueAfterEnd` promotes `Pending` first, then `Resume`, re-validating against `Context.Pending` / `Context.Resume`.
- **Autonomous permission flags (`FPetCommandDecision`):**
  - `bAllowAutonomousCombat = bIdle && !bStop`
  - `bAllowAutoSkill = bAllowAutonomousCombat && bAutoSkill`
  - `bMaintainAnchor = bIdle && !bPlayerOwnsMovement && Tactic != Free`
  - `bAllowRoaming = bAllowAutonomousCombat && !bPlayerOwnsMovement && Tactic == Free`
  - `bBypassBoundary` (when active): true for `Interact`, `Recall`, `Attack` under `Follow`, or `EnemySkill` issued under `Stop` while in `Guard`.

### 3.3 Returning, Autonomous Normal Combat, Direct Commands, Free Roaming, and Unified Movement Ownership

The runtime StateTree (`/Game/AI/Pet/ST_PetCommand`) evaluates seven leaves under `Root -> Alive -> Autonomous`: `Casting`, `Interacting`, `Returning`, `Approaching`, `Attacking`, `Roaming`, and `Idle`. `Casting` holds highest priority (P06) and `Interacting` immediately follows `Casting` (P07). The transition probe (`/Game/Tests/PetAI/ST_PetTransitionProbe`) retains its original `ProbeA`/`ProbeB`/`Idle` tasks.

The `Idle` leaf uses `FPetSTTask_ReturnAwareIdle` to evaluate autonomous behavior via `EvaluateAutonomousBehavior()`.

- **Unified movement owner (`ActiveMove`):** A single `FPetMoveRequestTracker ActiveMove` on `APetCompanionAIController` owns all in-flight movement requests across `Returning`, `Approaching`, and `Roaming`, preserving `PossessGeneration`, `FPetAIExecutionKey`, callback-before-return reconciliation, and synchronous-Abort isolation.
- **Priority order outside protected execution stages:** Explicit `Recall` > non-Recall direct orders (`Attack`, `EnemySkill`, `SupportSkill`, `Interact`; suppress autonomous actions) > autonomous `Return` (`Follow`/`Guard` anchor maintenance, active even during `Stop`) > `Stop` gate (suppresses autonomous combat and roaming) > autonomous `Combat` (`Approaching`/`Attacking`) > `FutureInteraction` (evaluated in `EvaluatePetAutonomousPriority`) > `Roam` (`Free` only) > `Idle`. Protected `Casting` and `CommittedInteraction` stages follow the P01/P06/P07 single-slot deferral contract and cannot be preempted by incoming direct orders or settings changes.
- **Follow & Guard Return:** `Follow` applies fixed-slot offsets in the Player's yaw frame (falling back to the projected Player anchor); `Guard` validates and preserves the Guard anchor on invalid commands. `Recall` uses a temporary Player anchor regardless of tactic and reports `Completed` or `PathFailed` (after 3 failed attempts) via `FinishRecall`. Unprotected automatic `Returning` and active `Recall` are superseded cleanly by newer valid direct orders (e.g., `AttackTarget`), cancelling prior movement and fencing stale completion callbacks.
- **Pet-centered detection & target retention:** `DetectCombatCandidates` queries `OverlapMultiByObjectType` on `ECC_GameTraceChannel3` centered on the Pet with radius `max(CombatSettings.DetectionRadius, AttackRange)` at slot-staggered `DetectionInterval` phases, filtering via `UPetCombatComponent::EvaluateCombatTargetEligibility` (excluding generic damageable non-Enemy actors as `UnsupportedTarget`) and sorting deterministically by `DistSquaredXY` then `GetPathName()`. A valid `RetainedCombatTarget` is retained across nearer enemies while `IsCurrent()`, within detection radius, and a valid attack/approach point exists; on invalidation, firing authority is revoked before evaluating remaining candidates once.
- **Attack-point supply, LOS, and generation-keyed backoff:** `FindNormalAttackPosition` accepts `bBypassBoundary` and optional `OutCandidatesChecked`. It first checks the current Pet position via `EvaluatePetApproachArrival(NormalAttack, ...)` (XY range, `ECC_WorldStatic` object-type LOS via `LineTraceSingleByObjectType`, and Guard/Follow boundary when `!bBypassBoundary`). Otherwise it checks geometric impossibility against `ReturnBoundaryRadius + AttackRange` (`ProvenOutside` when bounded), then samples up to `CombatSettings.MaxAttackPointCandidates` radial points around the enemy (oriented toward the Guard anchor when bounded) at `~AttackRange * 0.85f` verified via `ResolveReachablePoint` and LOS. Budget exhaustion returns `SearchExhausted` (never converted to `ProvenOutside`). Failures (`ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, `NoLineOfSight`, `TargetLost`) are tracked per `(Actor, ActivationGeneration)` in `FPetFailedTargetBackoffTable` so retries are suppressed until backoff expiry, relevant anchor/range/target/Nav change, or pool reactivation generation change.
- **Direct `AttackTarget` execution & Guard one-batch invariant:**
  - `APetCompanionCharacter::BuildCommandEligibility(Attack)` validates explicit target presence (`InvalidTarget`), `ABaseEnemyCharacter` eligibility (`UnsupportedTarget` for generic damageable actors), and live generation (`TargetLost`) without prematurely invoking Guard search at admission time.
  - Under `Follow` and `Free`, direct `AttackTarget` sets `bBypassBoundary = true` (retaining the commanded target even if closer enemies appear) and reevaluates the latest tactic/boundary upon termination (returning inside Follow boundary or resuming Free roaming; preserving `Stop` per D01).
  - Under `Guard`, `APetCompanionAIController` enforces strictly **one** bounded `FindNormalAttackPosition` batch per `(OrderSequence, ActionGeneration)` (`FDirectAttackOrderState`). On `ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, or `NoLineOfSight`, the order finishes with `Failed(PathFailed)` while preserving the Guard tactic, anchor, and marker and recording shared generation-keyed backoff. During active approach/attack, runtime checks perform minimal validity checks (target current, arrival/LOS/boundary) without opening a second search batch for the same order; a new explicit `AttackTarget` order receives one fresh batch.
  - Confirmed target death is tracked non-reward-conditionally via `ABaseEnemyCharacter::OnEnemyDeathConfirmed` and `WasGenerationKilled(TargetGeneration)` (mapping to `Completed`), cleanly separated from `Destroy`/pool reactivation (`TargetLost`) and path failure (`PathFailed`). Focus-only changes (`SetFocusTarget`/`ClearFocusTarget`) cause 0 movement or attack transitions.
- **Direct `InteractTarget` execution (`IPetInteractable`):**
  - `APetCompanionCharacter::BuildCommandEligibility(Interact)` queries `IPetInteractable::QueryPetInteraction` (rejecting missing targets as `InvalidTarget`, non-`IPetInteractable` actors as `UnsupportedTarget`, and ineligible targets as `TargetLost`).
  - Approach uses `EPetAIApproachPurpose::Interaction` with D06 boundary bypass, acquires a single-owner reservation via `TryReservePetInteraction`, revokes any prior normal attack, and blocks all autonomous enemy combat and automatic skills from approach through termination while keeping incoming damage and `Downed` active.
  - On arrival, `FPetSTTask_Interacting` (`StartInteraction`/`UpdateInteraction`/`StopInteraction`) revalidates target, lifetime token, arrival range, and `HasValidPetReservation`, allocates a globally monotonic `ExecutionId` (`GNextPetInteractionExecutionId`), and invokes `TryStartPetInteraction` once per `ExecutionId`.
  - Cancellable interactions enter `EPetCommandStage::Interaction` and confirm safe target-side cancellation + reservation release via `TryCancelPetInteraction` on preemption. Non-cancellable interactions enter protected `EPetCommandStage::CommittedInteraction` (deferring incoming direct commands via single-slot `Pending`).
  - On `Downed` or `EndPlay`, `APetCompanionCharacter` calls `APetCompanionAIController::RevokePetInteractionAuthority()`, immediately clearing Pet-side execution state and fencing late callbacks (`PossessGeneration`, `OrderSequence`, `LifeGeneration`, `ActionGeneration`, `ExecutionId`, `LifetimeToken`) while leaving non-cancellable reservation release strictly to the target's actual execution termination so a second Pet cannot take over an in-flight side effect. Upon completion, prior tactic and `Stop` are preserved (D05/D07).
- **Free roaming lifecycle:** In `Free` without `Stop`, direct orders, or combat candidates, `FindBoundedRoamPoint` (bounded by `FPetRoamSettings::MaxRoamAttempts`) supplies a complete-path destination at least `MinRoamDistance` away and enters `Roaming`. Detecting a valid enemy cancels roam and preempts into combat, resuming roam eligibility after combat ends. `Stop`, `Recall`, direct orders, tactic changes, or `Downed` immediately revoke roam movement; exhausting `MaxRoamAttempts` enters `Idle` for `RoamRetryInterval`.

### 3.4 Single-Brain BT vs StateTree Lifecycle (`APetCompanionAIController`)

```mermaid
stateDiagram-v2
    [*] --> WaitingForReady : OnPossess (++PossessGeneration)\nbStartAILogicOnPossess = false
    WaitingForReady --> RunningBT : TryStartPetAI() [BehaviorTree]\nValidate BT + Blackboard -> RunBehaviorTree
    WaitingForReady --> RunningST : TryStartPetAI() [StateTree]\nEnsure UStateTreeAIComponent (BrainComponent)\nValidate Schema & IsReadyToRun -> StartLogic
    WaitingForReady --> StoppedDowned : TryStartPetAI() [Ready & Initial HP=0]\nReturn true, keep Brain stopped
    RunningBT --> StoppedDowned : StopForDowned() (++PossessGeneration)
    RunningST --> StoppedDowned : StopForDowned() (++PossessGeneration)
    RunningBT --> WaitingForReady : OnUnPossess (++PossessGeneration, StopActiveBrain)
    RunningST --> WaitingForReady : OnUnPossess (++PossessGeneration, StopActiveBrain)
```

- **Strict mutual exclusion:** BehaviorTree Pets never create `UStateTreeAIComponent`; StateTree Pets never require a Blackboard, and `SetAndRunBehaviorTree` explicitly rejects calls when the possessed Pet uses StateTree.
- **Idempotent start:** `TryStartPetAI()` checks `(StartedPawn, StartedPossessGeneration, StartedTree/StartedStateTree, BrainComponent->IsRunning())` to avoid restarting a healthy brain.
- **`PossessGeneration` fencing & `FPetAIExecutionKey`:**
  - `PossessGeneration` increments on `OnPossess`, `OnUnPossess`, `EndPlay`, `StopForDowned`, and unready `SetPlayerTarget`. Stale `ExpectedPossessGeneration` calls to `SetDesiredExecutionKey`, `RequestStateTreeReevaluation`, `CommitActiveExecutionKey`, and `ClearActiveExecutionKey` are rejected.
  - `FPetAIExecutionKey` (`Action`, `ApproachPurpose`, `OrderSequence`, `LifeGeneration`, `ActionGeneration`, `DestinationRevision`, `TargetActor`, `TargetGeneration`) drives StateTree transitions:
    - `SetDesiredExecutionKey` updates `DesiredExecutionKey` and sends `Pet.AI.Event.Reevaluate` to `StateTreeAIComp`.
    - `FPetSTCondition_ExecutionKeyChanged` checks `DesiredExecutionKey != ActiveExecutionKey` on `OnEvent` transitions (preventing redundant re-entry on identical keys while forcing re-entry when any key field changes, even into the same leaf).
    - Leaf tasks (`FPetSTTask_Idle`, test probe `FPetSTTask_TransitionProbe`) store `{CommittedKey, CommittedPossessGeneration}` in per-instance data, committing on `EnterState` and clearing on `ExitState` only when both key and generation match.

---

## 4. Contracts, Dependencies, and Observed Status

- **StateTree implementation scope:** The StateTree infrastructure (`APetCompanionAIController`, `ReducePetCommand` in `PetCommandPolicy.{h,cpp}`, `IPetInteractable`, `FPetAIExecutionKey`, `FPetSTCondition_*`, `FPetSTTask_Idle`, `FPetSTTask_ReturnAwareIdle`, `FPetSTTask_Returning`, `FPetSTTask_Approaching`, `FPetSTTask_Attacking`, `FPetSTTask_Roaming`, `FPetSTTask_Casting`, `FPetSTTask_Interacting`, `/Game/AI/Pet/ST_PetCommand`, plus `BornToEndurePetAITests` probe and interaction test actors) is operational for P01–P07: pilot/transition lifecycle, Follow/Guard/Recall return, Pet-centered autonomous normal combat, Free roaming, manual skill approach (`EPetAIApproachPurpose::ActiveSkill` via 3D `CastRangeCm` + `ECC_WorldStatic` LOS), protected `Casting` leaf (highest priority under `Autonomous`), `EPetCommandReason::InvalidTarget` unset-Focus differentiation (`FPetCommandEligibility::bTargetSpecified`), D01–D08 runtime handling, `AutoSkill` reevaluation, direct `AttackTarget` execution with Guard one-batch bounded checks and non-reward-conditional death tracking, and direct `InteractTarget` execution (`Interacting` leaf) with single-owner reservation, cancellable vs protected `CommittedInteraction`, and late-callback fencing. Remaining unwired boundaries: player input/HUD command bindings (P08), production Pet DA migration (P09), and production interactive world actors implementing `IPetInteractable` (player `IInteractable` / `UInteractionComponent` remains untouched).
- **BehaviorTree Blackboard contract (for `EPetAIExecutorType::BehaviorTree` Pets):** `OwnerActor`, `TargetEnemy`, `bIsTooFar`, `bInAttackRange`, `MoveTargetLocation`. `UBTService_PetRadar` queries `UEnemyDetectorComponent::GetCachedEnemies()` on the player pawn (default `MaxDistanceToOwner = 1000.f`).
- **Observed legacy reference:** `UBTService_DetectEnemy` still casts actors to legacy `ABaseEnemy` rather than `ABaseEnemyCharacter`.

---

## 5. Delegates and Events

This system declares **1 custom single-cast callback delegate** (`FOnPetInteractionFinished`, canonical contract below) and participates in the following cross-system events (reconciled in [Delegate Index](../Reference/DelegateIndex.md)):

### `FOnPetInteractionFinished` / `IPetInteractable::TryStartPetInteraction`
- **Identity and type:** Native single-cast delegate, type `FOnPetInteractionFinished` (passed by `const FOnPetInteractionFinished&` callback parameter to `IPetInteractable::TryStartPetInteraction`).
- **Declaration and owner:** `Source/BornToEndure/Interface/PetInteractable.h` (`DECLARE_DELEGATE_OneParam`), owned by the Pet interaction interface contract (`IPetInteractable`).
- **Exact signature:** `void(const FPetInteractionResult&)`
- **Purpose:** Delivers fenced asynchronous completion, failure, target-loss, or cancellation results from an `IPetInteractable` target back to `APetCompanionAIController` for a specific `(ExecutionId, LifetimeToken, PetId)` execution.
- **Emission/invocation:** Invoked once by `IPetInteractable` implementations on delayed completion or injected late notification (currently implemented in Editor test target `APetTestInteractionTarget::CompleteActiveExecution` and `InjectLateCallback` in `Source/BornToEndurePetAITests/PetTestInteractionTarget.cpp`; `InvalidateLifetimeToken` unbinds the callback while `APetCompanionAIController::UpdateInteraction` detects token loss via `HasValidPetReservation` and synthesizes `TargetLost`; no production interactive world actor implements `IPetInteractable` yet). Synchronous targets instead populate `OutImmediateResult`.
- **Binding and receiver:** Created via `FOnPetInteractionFinished::CreateWeakLambda(this, ...)` in `APetCompanionAIController::StartInteraction` (`Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp`), forwarding to `APetCompanionAIController::HandleInteractionFinished`.
- **Unbinding and lifetime:** Uses weak controller capture (`CreateWeakLambda`) plus strict multi-key fencing (`PossessGeneration`, `OrderSequence`, `LifeGeneration`, `ActionGeneration`, `ExecutionId`, `LifetimeToken`) in `HandleInteractionFinished`. `RevokePetInteractionAuthority()` clears controller-side active state on `Downed`/`EndPlay`/`StopForDowned`/`OnUnPossess`/`StopActiveBrain` so any late callback produces zero state or command mutation.
- **Downstream effect:** Releases active interaction tracking and finalizes the direct `Interact` command (`Completed` / `Failed` / `Cancelled` with `TargetLost` or `EffectFailed`) via `APetCompanionCharacter::FinishDirectCommand`, triggering `ReducePetCommand` promotion (`Pending` / `Resume`) and tactic reevaluation.
- **Evidence/status:** Source-confirmed and verified in P07 World Automation (`T07h.InteractionLifecycle`) and PIE Functional (`T07g`, `T07h`, `T07i`) tests on 2026-12-07 KST; production world actor consumers pending future content work.

### Cross-System Event Participation
- **Emitted indirectly via `APetCompanionCharacter`:** `APetCompanionCharacter::OnPetCommandResults` carries `FPetCommandDecision::Results` produced by `ReducePetCommand` (including `EnterActiveSkillCasting`, `FinishActiveSkillCommand`, `EnterDirectCommandStage`, and `FinishDirectCommand` transitions). See [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md#5-delegates-and-events).
- **Subscribed by `APetCompanionAIController`:**
  - `UPetCombatComponent::OnActiveSkillCastEnded` and `UPetCombatComponent::OnEffectiveActiveSkillChanged` (bound in `BindCombatDelegates` on StateTree start; explicitly unbound in `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`). See [Combat, Weapons, and Active Skills](./CombatWeaponsAndSkills.md#5-delegates-and-events).
  - `ABaseEnemyCharacter::OnEnemyDeathConfirmed` (bound via `BindDirectAttackDeathDelegate` while tracking an active direct `AttackTarget` enemy; explicitly unbound via `UnbindDirectAttackDeathDelegate` on target switch, direct-attack end, `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`). See [Enemies and Status Effects](./EnemiesAndStatusEffects.md#fonenemydeathconfirmed--abaseenemycharacteronenemydeathconfirmed).
- **StateTree Event Tag:** `"Pet.AI.Event.Reevaluate"` (`GetPetAIReevaluateEventTag()`), sent via `UStateTreeAIComponent::SendStateTreeEvent` from `APetCompanionAIController::RequestStateTreeReevaluation`.

---

## 6. Validation and Limitations

- **Automated & Functional tests:** `PetCommandPolicyTests.cpp` (6 pure reducer suites), `PetCommandDispatchTests.cpp` (5 isolated-world slot/dispatch/focus/reentrancy suites), `PetAINavigationTests.cpp` (4 P04 pure suites), `PetAITargetTests.cpp` (5 P05 suites + 2 P07 suites: `T07c.TargetLossAndStalePath`, `T07f.UnsupportedAttackTarget`), and Editor module `Source/BornToEndurePetAITests/` (`PetStateTreeExecutionTests.cpp` 6 suites + `PetAISkillExecutionTests.cpp` 5 P06 suites + `PetAIDirectCommandTests.cpp` 2 P07 World Automation suites + `PetTestInteractionTarget.{h,cpp}` + `PetAIWorldScenario.cpp` P04/P05/P06/P07 PIE scenarios + `APetCommandsFunctionalTest` / `L_PetCommands`).
  - **P07 verification (2026-12-07 KST):** `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` builds succeeded (`Binaries/Win64/BornToEndure.target` verified to exclude `BornToEndurePetAITests`), `BornToEndure.PetAI.P07.SetupAssets` updated and saved `ST_PetCommand` + `L_PetCommands`, P07 suite passed **11/11** (`Saved/Logs/P07_Verification_Final.log`), designated P01/P02/P05/P06 regressions passed **27/27** (`Saved/Logs/P07_Regressions_Final.log`) via `UnrealEditor-Cmd.exe -NullRHI`, and the independent read-only R2 review gate cleared (`PASS WITH MINOR NOTES`). Manual interactive Editor PIE `Alt+Q` ImGui verification remains a user handoff check (see [Testing and Debugging](../Reference/TestingAndDebugging.md)).
- **Shared QA interface:** Pet Functional Tests (including all 7 P07 PIE scenarios) use the common GameQA Dashboard for presentation and execution requests. Pet-specific scenario execution, Functional Testing integration and orchestration remain within `BornToEndurePetAITests`. See [Testing and Debugging](../Reference/TestingAndDebugging.md) for scenario registration, shared QA contracts and verification procedures.
- **Asset inspection limitations:** Live Blueprint graph inspection for legacy BT/BP assets remains pending wherever current inspection evidence is unavailable. See `Docs/Reference/DevelopmentEnvironment.md` for MCP capabilities and verification constraints.
