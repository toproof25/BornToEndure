# Pet AI and Tactical Commands

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (updated for P08 gameplay Enhanced Input, Focus/Attack isolation, HUD/Guard markers, ImGui command controls, and PetTest QA batching on 2026-12-07 KST). `/Game/AI/Pet/ST_PetCommand` (P07) and P08 Enhanced Input assets (`16` `IA_Pet*` actions, `IMC_PlayerInputMappingContext`, `BP_PlayerCharacter`, and `L_PetCommands` P08 actors) were compiled and saved via official UE 5.8 Editor API (`BornToEndure.PetAI.P08.SetupAssets`). Legacy `BT_Pet`, `BB_Pet`, `DA_Pet_AI_Pilot`, and `BP_PetCompanionAIController` Blueprint graphs remain unverified wherever current inspection evidence is unavailable. See [Development Environment](../Reference/DevelopmentEnvironment.md) for backend capabilities and limitations.

## 1. Purpose and Boundaries

This system governs Pet autonomous combat decision-making, player-issued tactical commands, single-brain AI controller lifecycle (mutually exclusive Behavior Tree vs UE 5.8 StateTree execution), generation-fenced execution keys, and StateTree transition conditions/tasks.

**Responsibilities:**
- Pure, deterministic tactical command state reduction (`ReducePetCommand` in `PetCommandPolicy.{h,cpp}`).
- Player command target selection, gameplay input isolation, and multi-slot batch dispatch (`APlayerCharacter` 16 `Pet*Action` Enhanced Input bindings, `ADefaultPlayerController::CanProcessGameplayPetCommands`/`TryIssuePetFocusTarget`/`TryIssuePetAttackFromCurrentFocus`/`TryIssuePetCombinedFocusAttack`/`TryIssuePetGuardAtLocation`, `UPetManagerComponent::SelectPetSlot`/`SelectAllPetSlots`/`DispatchSelected`).
- Read-only HUD command slot / Focus / result / Guard world marker observation (`UPlayerHUDWidget`) and non-shipping ImGui telemetry/controls (`UPetDebugComponent`). Each basic world overlay shows the Pet's assigned tactic and settings beside the active order and committed executor phase. It matches order, life, and action generations before describing an order as executing, and reads the order's target snapshot. Pending orders and resume candidates appear on a separate line when present.
- Single-brain `AAIController` managing either a legacy Behavior Tree or a `UStateTreeAIComponent` per Pet, fenced by `PossessGeneration` (`APetCompanionAIController`).
- StateTree execution key contract, reevaluation event (`Pet.AI.Event.Reevaluate`), conditions, and leaf tasks (`PetStateTreeTasks.{h,cpp}`).
- Legacy compatibility services and tasks for `EPetAIExecutorType::BehaviorTree` Pets (`BTService_PetRadar`, `BTService_PetActiveSkill`, `BTTask_MoveToAttackPosition`, `BTTask_PetAttack`).

**Exclusions:**
- Pet roster ownership, stats, items, synergies, and Downed state persistence belong to [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md).
- Basic attack projectile firing and active skill execution/cooldowns belong to [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).
- Player-owned shared enemy cache (`UEnemyDetectorComponent`) belongs to [Player and Progression](./PlayerAndProgression.md).
- Editor-only StateTree test harness (`BornToEndurePetAITests`) belongs to [Testing and Debugging](../Reference/TestingAndDebugging.md).

---

Both starter rows and the default Pet Blueprint use the production `/Game/AI/Pet/ST_PetCommand`. See [P09 acceptance](../Plans/PetAIRework/P09_Migration.md#current-development-and-release-gates) for the StateTree recovery, performance, regression, and release obligations.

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

- **Slot selection, reentrancy, and gameplay input isolation (`APlayerCharacter`, `ADefaultPlayerController`, `UPetManagerComponent`):** `APlayerCharacter` binds 16 Digital `Pet*Action` Enhanced Input actions (`ETriggerEvent::Started`) mapped in `IMC_PlayerInputMappingContext` (`BP_PlayerCharacter` CDO) to `ADefaultPlayerController::HandlePet*Input`, all gated by `CanProcessGameplayPetCommands()` (blocking during Pause, ItemStore, PetDetail, LevelUpReward, Slate text-input focus, and ImGui keyboard capture). `SetFocus` (`TryIssuePetFocusTarget`), `ClearFocus`, and `Attack` (`TryIssuePetAttackFromCurrentFocus`) are independent so Focus-only updates dispatch 0 orders and failed `TryIssuePetCombinedFocusAttack` dispatches 0 orders without reusing stale Focus. `DispatchSelected` allocates a monotonic `OrderSequence = ++LastOrderSequence`, deduplicates via `LastRecordedDispatchSequence`, and broadcasts `OnPetCommandDispatched` / `OnPetCommandSelectionChanged` for `UPlayerHUDWidget`. Before delivering to each Pet, it re-verifies `!bEndingPlay`, world/owner authority, slot `PetId` match, `PetList` membership, and `FollowPawn == Owner`.
- **Executor eligibility:** `APetCompanionCharacter::ReceivePetCommand` rejects legacy BehaviorTree Pets with `EPetCommandReason::UnsupportedExecutor` (`SupportsPetCommands()` requires `UsesStateTreeExecutor()` or test override `bSupportsPetCommandsForTest`).
- **Saved production routing:** `DT_Pet` selects `DA_Pet_AI_Pilot` for `Pet_01` and `DA_Pet_Test_02` for `Pet_02`. Both select `ST_PetCommand`. `BP_PetCompanionCharacter2` defaults to `DA_Pet_Test_01`, which also selects `ST_PetCommand`. The shared AI Controller Blueprint retains its legacy BT default. The possessed Pet's DA selects the running Brain.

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
- **Explicit Guard entry:** An accepted Guard assignment uses the new anchor and horizontal combat boundary. A Pet outside returns toward that anchor. On entry it aborts any remaining assignment movement and evaluates combat in the same AI evaluation. A Pet already inside evaluates combat immediately in place. Stop blocks autonomous combat after entry. Protected actions keep their existing priority. A newer order or possession invalidates stale movement completion. Later autonomous Guard recovery uses the same horizontal start boundary and its existing arrival threshold.
- **Attack-point supply, LOS, and generation-keyed backoff:** `FindNormalAttackPosition` accepts `bBypassBoundary` and optional `OutCandidatesChecked`. It first checks the current Pet position via `EvaluatePetApproachArrival(NormalAttack, ...)` (XY range, `ECC_WorldStatic` object-type LOS via `LineTraceSingleByObjectType`, and Guard/Follow boundary when `!bBypassBoundary`). Otherwise it checks geometric impossibility against `ReturnBoundaryRadius + AttackRange` (`ProvenOutside` when bounded), then samples up to `CombatSettings.MaxAttackPointCandidates` radial points around the enemy (oriented toward the Guard anchor when bounded) at `~AttackRange * 0.85f` verified via `ResolveReachablePoint` and LOS. Budget exhaustion returns `SearchExhausted` (never converted to `ProvenOutside`). Failures (`ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, `NoLineOfSight`, `TargetLost`) are tracked per `(Actor, ActivationGeneration)` in `FPetFailedTargetBackoffTable` so retries are suppressed until backoff expiry, relevant anchor/range/target/Nav change, or pool reactivation generation change.
- **Direct `AttackTarget` execution & Guard one-batch invariant:**
  - `APetCompanionCharacter::BuildCommandEligibility` checks explicit target presence (`InvalidTarget`), Enemy-side `ICombatReceiver` capability (`UnsupportedTarget` for generic damageable actors), and the current combat generation (`TargetLost`) before Guard search. P02 verified real manager dispatch of Attack and EnemySkill to an independent receiver, prop rejection, and three named PIE controls. See [P02 evidence](../Plans/EnemyCombatRework/ExecutionPlans/P02_ChangePlan.md#final-p02-build-and-focused-evidence).
  - Under `Follow` and `Free`, direct `AttackTarget` sets `bBypassBoundary = true` (retaining the commanded target even if closer enemies appear) and reevaluates the latest tactic/boundary upon termination (returning inside Follow boundary or resuming Free roaming; preserving `Stop` per D01).
  - Under `Guard`, `APetCompanionAIController` enforces strictly **one** bounded `FindNormalAttackPosition` batch per `(OrderSequence, ActionGeneration)` (`FDirectAttackOrderState`). On `ProvenOutside`, `SearchExhausted`, `NavUnavailable`, `Unreachable`, or `NoLineOfSight`, the order finishes with `Failed(PathFailed)` while preserving the Guard tactic, anchor, and marker and recording shared generation-keyed backoff. During active approach/attack, runtime checks perform minimal validity checks (target current, arrival/LOS/boundary) without opening a second search batch for the same order; a new explicit `AttackTarget` order receives one fresh batch.
  - Confirmed target death maps to `Completed` via the receiver's generation history. `ABaseEnemyCharacter::OnEnemyDeathConfirmed` supplies the immediate ordinary Enemy signal. Despawn and reuse map to `TargetLost`, and path failure to `PathFailed`. Combat Focus captures an Enemy-side receiver's generation. Actor-only Focus remains available for interaction.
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

- **StateTree & gameplay command integration scope:** The StateTree infrastructure (`APetCompanionAIController`, `ReducePetCommand` in `PetCommandPolicy.{h,cpp}`, `IPetInteractable`, `FPetAIExecutionKey`, `FPetSTCondition_*`, `FPetSTTask_Idle`, `FPetSTTask_ReturnAwareIdle`, `FPetSTTask_Returning`, `FPetSTTask_Approaching`, `FPetSTTask_Attacking`, `FPetSTTask_Roaming`, `FPetSTTask_Casting`, `FPetSTTask_Interacting`, `/Game/AI/Pet/ST_PetCommand`), gameplay Enhanced Input & HUD/Guard marker & non-shipping ImGui command integration (P08), plus `BornToEndurePetAITests` probe, interaction, and native named Functional Tests in `L_PetCommands` are operational for P01–P08. The normal lobby's `Pet_01` starter is the development target for ongoing StateTree work. The saved `DT_Pet.Pet_01` row selects `DA_Pet_AI_Pilot` with `ST_PetCommand`. `Pet_02` selects the migrated `DA_Pet_Test_02` with `ST_PetCommand`. P09 has saved the rollout and tracks the remaining integration and legacy retirement decisions. Production interactive world actors implementing `IPetInteractable` remain unwired. See the [starter route readback](../Plans/QARework/Q06_Integration.md#attended-shipping-smoke-and-starter-identity).
- **BehaviorTree Blackboard contract (for `EPetAIExecutorType::BehaviorTree` Pets):** `OwnerActor`, `TargetEnemy`, `bIsTooFar`, `bInAttackRange`, `MoveTargetLocation`. `UBTService_PetRadar` queries `UEnemyDetectorComponent::GetCachedEnemies()` on the player pawn (default `MaxDistanceToOwner = 1000.f`).
- **Observed legacy reference:** `UBTService_DetectEnemy` still casts actors to legacy `ABaseEnemy` rather than `ABaseEnemyCharacter`.

---

## 5. Delegates and Events

This system owns **`FOnPetInteractionFinished`** (`IPetInteractable`) and **`ADefaultPlayerController::FOnPetCommandFocusChanged`** (canonical 9-field contracts below), and participates in cross-system command/lifecycle events reconciled in [Delegate Index](../Reference/DelegateIndex.md):

### `ADefaultPlayerController::FOnPetCommandFocusChanged` / `OnPetCommandFocusChanged`
- **Identity and type:** Native multicast delegate, type `ADefaultPlayerController::FOnPetCommandFocusChanged`, member `OnPetCommandFocusChanged`.
- **Declaration and owner:** `Source/BornToEndure/Core/DefaultPlayerController.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `ADefaultPlayerController`.
- **Exact signature:** `void(const TOptional<FPetCommandFocus>&)`
- **Purpose:** Notifies read-only HUD observers when the player's tactical Focus target is set, replaced, or cleared. Combat Focus carries the Enemy-side receiver generation.
- **Emission/invocation:** `ADefaultPlayerController::SetFocusTarget` and `ClearFocusTarget` (`Core/DefaultPlayerController.cpp`).
- **Binding and receiver:** `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::HandleFocusChanged)`.
- **Unbinding and lifetime:** `UPlayerHUDWidget::UnbindCommandDelegates()` removes its handle in `InitializeWidget` and `NativeDestruct`.
- **Downstream effect:** Refreshes `DisplayedFocusSummary` and `PetFocusStatusText` (or fallback text) in `UPlayerHUDWidget`.
- **Evidence/status:** Source-confirmed and verified in P08 automated/PIE tests (`T08b`, `T08c`, `T08g`).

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
- **Emitted by `UPetManagerComponent` & `APetCompanionCharacter`:** `UPetManagerComponent::OnPetCommandSelectionChanged` / `OnPetCommandDispatched` and `APetCompanionCharacter::OnPetCommandResults` / `OnPetLifeStateChanged` are observed by `UPlayerHUDWidget` (read-only command HUD & Guard markers) and `#if !UE_BUILD_SHIPPING UPetDebugComponent` (`OnPetCommandResults` telemetry log). See [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md#5-delegates-and-events).
- **Subscribed by `APetCompanionAIController`:**
  - `UPetCombatComponent::OnActiveSkillCastEnded` and `UPetCombatComponent::OnEffectiveActiveSkillChanged` (bound in `BindCombatDelegates` on StateTree start; explicitly unbound in `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`). See [Combat, Weapons, and Active Skills](./CombatWeaponsAndSkills.md#5-delegates-and-events).
  - `ABaseEnemyCharacter::OnEnemyDeathConfirmed` (bound via `BindDirectAttackDeathDelegate` while tracking an active direct `AttackTarget` enemy; consumes the committed object identity and generation even if the weak live target has been invalidated; explicitly unbound via `UnbindDirectAttackDeathDelegate` on target switch, direct-attack end, `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`). See [Enemies and Status Effects](./EnemiesAndStatusEffects.md#fonenemydeathconfirmed--abaseenemycharacteronenemydeathconfirmed).
- **Editor-only QA subscription:** `APetCommandsFunctionalTest` listens to the owning `FAutomationTestFramework::OnTestEndEvent` while a native attempt is active. The actor detaches on terminal and EndPlay. See the [test delegate contract](../Reference/TestingAndDebugging.md#5-delegates-and-events-in-tests-and-debug-tools).
- **StateTree Event Tag:** `"Pet.AI.Event.Reevaluate"` (`GetPetAIReevaluateEventTag()`), sent via `UStateTreeAIComponent::SendStateTreeEvent` from `APetCompanionAIController::RequestStateTreeReevaluation`.

---

## 6. Validation and Limitations

- **Automated & Functional tests:** `PetCommandPolicyTests.cpp` (6 pure reducer suites), `PetCommandDispatchTests.cpp` (5 isolated-world slot/dispatch/focus/reentrancy suites), `PetAINavigationTests.cpp` (4 P04 pure suites), `PetAITargetTests.cpp` (5 P05 suites + 2 P07 suites: `T07c.TargetLossAndStalePath`, `T07f.UnsupportedAttackTarget`), and Editor module `Source/BornToEndurePetAITests/` (`PetStateTreeExecutionTests.cpp` 6 suites + `PetAISkillExecutionTests.cpp` 5 P06 suites + `PetAIDirectCommandTests.cpp` 2 P07 World Automation suites + `PetAIInputAndQATests.cpp` 4 retained P08 Automation suites + `PetTestInteractionTarget.{h,cpp}` + `PetAIWorldScenario.cpp` native PIE scenarios and Q01/Q05 contract tests + `APetCommandsFunctionalTest` / `L_PetCommands`).
  - **P07 verification (2026-12-07 KST):** `BornToEndureEditor` / `BornToEndure` builds passed, P07 `SetupAssets` passed 1/1, P07 suite passed **11/11** (`Saved/Logs/P07_Verification_Final.log`), designated regressions passed **27/27** (`Saved/Logs/P07_Regressions_Final.log`).
  - **Historical P08 verification (2026-12-07 KST, `UnrealEditor-Cmd.exe -NullRHI`):** `BornToEndureEditor Win64 Development` and `BornToEndure Win64 Development` builds succeeded (`Binaries/Win64/BornToEndure.target` verified to exclude `BornToEndurePetAITests`), `BornToEndure.PetAI.P08.SetupAssets` passed **1/1** (`Saved/Logs/P08_SetupAssets.log`, creating 16 `IA_Pet*` assets and updating `IMC_PlayerInputMappingContext`, `BP_PlayerCharacter`, `L_PetCommands`), P08 suite passed **11/11** (`Saved/Logs/P08_Tests.log`: 5 Automation + 6 PIE), and designated regressions (`QA.Foundation`, `CommandPolicy`, `CommandDispatch`, `P01.Lifecycle`, `P02.ItemTransaction`, `P07.T07`, `P07.PIE`) passed **27/27** (`Saved/Logs/P08_Regressions.log`). Interactive Editor PIE verification (`PetTest` and `L_PetCommands` live keyboard shortcuts, viewport HUD/Guard markers with ImGui OFF, shop/detail/reward selection regression, `Alt+Q` ImGui) was confirmed complete by the user on 2026-12-07 KST (`-NullRHI` alone does not verify rendering or live ImGui/keyboard input); P08 R1 review gate remains before P09.
- **Native QA interface:** Q05 uses named Functional Tests in `/Game/Tests/PetAI/L_PetCommands`. `/Game/Maps/PetTest` provides attended gameplay and manual ImGui. See [Testing and Debugging](../Reference/TestingAndDebugging.md) for the native group, execution and evidence contracts.
- **Named native QA route:** `APetCommandsFunctionalTest` requests gameplay PIE for the exact `L_PetCommands` actor selected in Unreal Automation. Scenario execution validates the world, saved actor and readiness before using the same assertions as the legacy routes. The runner releases test-owned fixtures before success and blocks further starts in a PIE world with failed cleanup. Verify both the runner terminal result and the actual native verdict. See the [Q01 verification record](../Plans/QARework/Q01_NativeWorld.md#progress-record) for qualified cases, blocked cases and manual checks.
- **Asset inspection limitations:** Live Blueprint graph inspection for legacy BT/BP assets remains pending wherever current inspection evidence is unavailable. See `Docs/Reference/DevelopmentEnvironment.md` for MCP capabilities and verification constraints.
