# Pet AI and Tactical Commands

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted StateTree executor, `ReducePetCommand` (`PetCommandPolicy`), `PetStateTreeTasks`, P04 Return/Navigation, and `ADefaultPlayerController` Focus changes in the current worktree). `BT_Pet`, `BB_Pet`, `ST_PetCommand`, `ST_PetTransitionProbe`, `DA_Pet_AI_Pilot`, and `BP_PetCompanionAIController` asset graphs are **unverified (UE-MCP unavailable)**.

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
| `APetCompanionAIController` (`AAIController`) | Single-brain AI controller (`bStartAILogicOnPossess = false`); manages BT vs StateTree startup (`TryStartPetAI`, `SetAndRunBehaviorTree`, `StopForDowned`), `PossessGeneration` fencing, execution key transitions (`NotifyCommandStateChanged`, `SetDesiredExecutionKey`, `RequestStateTreeReevaluation`, `CommitActiveExecutionKey`, `ClearActiveExecutionKey`), return move tracking (`FPetMoveRequestTracker`, `StartReturn`, `UpdateReturn`, `StopReturn`), and bounded roam candidate lookup (`FindBoundedRoamPoint`) | `Source/BornToEndure/Character/Pet/PetCompanionAIController.h`, `Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp` |
| `ReducePetCommand()` & Policy Types | Pure command reducer (`EPetCommandKind`, `EPetTactic`, `EPetCommandStage`, `EPetCommandSignal`, `EPetCommandOutcome`, `EPetCommandReason`, `FPetCommand`, `FPetCommandState`, `FPetCommandContext`, `FPetCommandDecision`) | `Source/BornToEndure/AI/Pet/PetCommandPolicy.h`, `Source/BornToEndure/AI/Pet/PetCommandPolicy.cpp` |
| `PetStateTreeTasks` | `EPetAIAction` (`Idle`, `ProbeA`, `ProbeB`, `Returning`), `EPetAIApproachPurpose`, `FPetAIExecutionKey`, `FPetMoveRequestTracker`, `FPetArrivalCheckInput`, `EvaluatePetApproachArrival`, `EvaluatePetGuardBoundary`, `GetPetAIReevaluateEventTag()` (`"Pet.AI.Event.Reevaluate"`), `FPetSTCondition_PetAlive`, `FPetSTCondition_ExecutionKeyChanged`, `FPetSTCondition_DesiredAction`, `FPetSTTask_Idle`, `FPetSTTask_ReturnAwareIdle`, `FPetSTTask_Returning` | `Source/BornToEndure/AI/Pet/PetStateTreeTasks.h`, `Source/BornToEndure/AI/Pet/PetStateTreeTasks.cpp` |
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

### 3.3 Returning and movement ownership

The runtime StateTree uses a return-aware Idle leaf and a Returning leaf. The transition probe uses its original Idle and probe tasks. The controller reevaluates the current Player or Guard anchor on a bounded interval and when the command state changes.

- **Follow:** The controller reads the registered Pet's fixed slot from the owner Manager and applies its offset in the Player's yaw frame. It tries the projected formation point, then the projected Player anchor if necessary. The candidate must be reachable on a complete path and lie within the arrival radius. Entering that radius does not interrupt an in-flight path to the formation point.
- **Guard:** The Character validates and projects the submitted point using the currently possessed Pet's navigation agent before committing the command. An unreachable point produces a rejected result with `PathFailed` and preserves the previous Guard anchor and tactic.
- **Free and Stop:** Free has no automatic return. Stop retains Follow or Guard anchor maintenance. Recall uses a temporary Player anchor regardless of the underlying tactic and preserves tactic, Guard, Stop, and AutoSkill.
- **Request lifetime:** The controller delegates single-request ownership to `FPetMoveRequestTracker` bound to the execution key, destination revision, and possession generation. `OnMoveCompleted(FAIRequestID, const FPathFollowingResult&)` records synchronous completions before `MoveTo` returns and matches them by the returned request ID. Replacement or teardown invalidates the tracker via `ResetAndExtractInFlightRequest()` before aborting the specific request, preventing synchronous Abort callbacks or late `ExitState` calls from cancelling a newer move. Autonomous failure enters a bounded retry interval and maintains the return boundary. Recall completes once or reports `PathFailed` after three failed attempts through the Character's existing command-results delegate.
- **Purpose-specific arrival & bounded roam lookup:** `EvaluatePetApproachArrival` separates arrival criteria across `NormalAttack` (XY range + LOS + Guard boundary), `ActiveSkill` (3D cast range + sight + readiness + Guard boundary), `Interaction` (3D range + eligibility), `Return` (arrival radius + complete path), and `Roam` (acceptance radius + complete path). `EvaluatePetGuardBoundary` permits outside-to-inside `Return` while restricting ordinary `NormalAttack` movement inside Guard. `APetCompanionAIController::FindBoundedRoamPoint` queries `GetRandomReachablePointInRadius` with complete-path and `MinRoamDistance` verification up to `FPetRoamSettings::MaxRoamAttempts` (configured on `UPetBaseDataAsset::RoamSettings`).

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

- **StateTree implementation scope:** The StateTree infrastructure (`APetCompanionAIController`, `ReducePetCommand` in `PetCommandPolicy.{h,cpp}`, `FPetAIExecutionKey`, `FPetSTCondition_*`, `FPetSTTask_Idle`, `FPetSTTask_ReturnAwareIdle`, `FPetSTTask_Returning`, `/Game/AI/Pet/ST_PetCommand`, plus `BornToEndurePetAITests` probe tasks) is operational for P01–P04 pilot, transition, and Follow/Guard/Recall return contracts. Remaining unwired/stub boundaries: `EPetCommandKind::Interact` currently sets `Context.Incoming.bSupportedTarget = false` in `APetCompanionCharacter::ReceivePetCommand`; only `Submit`, `Downed`, `Removed`, and Recall completion/failure (`FinishRecall`) currently drive `ReducePetCommand` in runtime (other `EnterStage`/`Success`/`Failure`/`Cancel`/`Expire` signals are exercised in unit tests); full gameplay StateTree combat, skill-approach, roaming, and interaction leaf tasks and player input bindings for `ADefaultPlayerController::SetFocusTarget` / `UPetManagerComponent::DispatchSelected` are not yet wired.
- **BehaviorTree Blackboard contract (for `EPetAIExecutorType::BehaviorTree` Pets):** `OwnerActor`, `TargetEnemy`, `bIsTooFar`, `bInAttackRange`, `MoveTargetLocation`. `UBTService_PetRadar` queries `UEnemyDetectorComponent::GetCachedEnemies()` on the player pawn (default `MaxDistanceToOwner = 1000.f`).
- **Observed legacy reference:** `UBTService_DetectEnemy` still casts actors to legacy `ABaseEnemy` rather than `ABaseEnemyCharacter`.

---

## 5. Delegates and Events

This system declares **no custom delegates**. It participates in the following events (reconciled in [Delegate Index](../Reference/DelegateIndex.md)):
- **Emitted indirectly via `APetCompanionCharacter`:** `APetCompanionCharacter::OnPetCommandResults` carries `FPetCommandDecision::Results` produced by `ReducePetCommand`. See [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md#5-delegates-and-events).
- **StateTree Event Tag:** `"Pet.AI.Event.Reevaluate"` (`GetPetAIReevaluateEventTag()`), sent via `UStateTreeAIComponent::SendStateTreeEvent` from `APetCompanionAIController::RequestStateTreeReevaluation`.

---

## 6. Validation and Limitations

- **Automated & Functional tests:** `PetCommandPolicyTests.cpp` (6 pure reducer suites), `PetCommandDispatchTests.cpp` (5 isolated-world slot/dispatch/focus/reentrancy suites), `PetAINavigationTests.cpp` (`T04d.ReturnSettings`), and Editor module `Source/BornToEndurePetAITests/` (`PetStateTreeExecutionTests.cpp` 6 suites + `PetAIWorldScenario.cpp` `P04.SetupAssets`/`P04.PIE.Return` + `APetCommandsFunctionalTest` / `L_PetCommands`). See [Testing and Debugging](../Reference/TestingAndDebugging.md). **Not executed in this documentation pass.**
- **Unverified (UE-MCP unavailable):** `BT_Pet`, `BB_Pet`, `ST_PetCommand`, `ST_PetTransitionProbe`, `DA_Pet_AI_Pilot`, and `BP_PetCompanionAIController` asset graphs and default values.
