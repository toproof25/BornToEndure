# Enemies and Status Effects

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (base `dc4c709`, updated for P07 `ABaseEnemyCharacter::OnEnemyDeathConfirmed` / `WasGenerationKilled` on 2026-12-07 KST). Blueprint CDO defaults, `DT_EnemyData` rows, `BT_BaseEnemy` / `BB_BaseEnemy` graphs, and `DA_Status_*` asset values are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system governs enemy actor lifecycle, enemy AI activation, damage reception, elemental resistance calculation, receiver-side status effects, melee attacks against players/pets, and death reward emission.

**Responsibilities:**
- Pooled two-stage enemy activation and generation tracking (`ABaseEnemyCharacter`).
- Enemy AI targeting via Blackboard (`ABaseEnemyAIController`).
- Elemental damage mitigation (`UElementCombatComponent`).
- Receiver-side status effect storage, stacking, refresh policy, periodic DoT execution, and stat/stun adjustments (`UCombatStatusEffectComponent` — also attached to `APetCompanionCharacter`; see [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md)).
- Damage attribution (`FPetDamageMap`), death finalization, and `FOnEnemyKilled` reward broadcast.

**Exclusions:**
- Wave timing, difficulty curves, and spawner orchestration belong to [Game Flow and Session](./GameFlowAndSession.md).
- Attack creation, projectile flight, hit dispatch (`FCombatHitResolver`), and weapon effect cascades belong to [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).
- Reward consumption (EXP, Gold, LevelUp, combat damage stats) belongs to [Player and Progression](./PlayerAndProgression.md) and [Game Flow and Session](./GameFlowAndSession.md).

---

## 2. Structure and Entry Points

| Class / File | Role | Source Path |
|---|---|---|
| `ABaseEnemyCharacter` (`ACharacter`, `IPoolable`, `ICombatReceiver`) | Active pooled enemy; damage receiver, reward tracker, melee attacker, confirmed-death notifier, status consumer, and dual skeletal/static-primitive presentation owner (`ActivateActor_Implementation`, `TryInitializeEnemy`, `MarkEnemyCombatReady`, `CanAcceptCombatHit`, `TakeDamage`, `TryApplyWeaponStatus`, `CommitCombatHit`, `WasGenerationKilled`, `OnEnemyDeathConfirmed`, `GetStaticPresentationMesh`, `GetActivePresentationComponent`, `DeactivateActor_Implementation`) | `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h`, `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp` |
| `ABaseEnemyAIController` (`AAIController`) | Runs enemy Behavior Tree once `IsCombatReady()` is true; writes `"TargetActor"` Blackboard key (`OnPossess`, `SetTargetPlayer`) | `Source/BornToEndure/AI/Enemy/BaseEnemyAIController.h`, `Source/BornToEndure/AI/Enemy/BaseEnemyAIController.cpp` |
| `UElementCombatComponent` (`UActorComponent`) | Stores elemental resistances and computes mitigated damage (`InitializeElementResistance`, `CalculateDamageWithElementResistance`) | `Source/BornToEndure/Component/ElementCombatComponent.h`, `Source/BornToEndure/Component/ElementCombatComponent.cpp` |
| `UCombatStatusEffectComponent` (`UActorComponent`) | Single-timer receiver-side status effect runtime and persistent attached `LoopCue` visual lifecycle (`TryApplyStatus`, `ClearAllEffects`, `HasStatus`, `GetActiveLoopComponent`, `GetActiveLoopComponentCount`, `GetStatAdjustment`, `GetMoveSpeedAdjustment`, `GetActiveStatusTiming`, `ProcessDueEffects`) | `Source/BornToEndure/Component/CombatStatusEffectComponent.h`, `Source/BornToEndure/Component/CombatStatusEffectComponent.cpp` |
| `UEnemyDataAsset` (`UPrimaryDataAsset`) | Game-bundle soft references for `PresentationType` (`EEnemyPresentationType::SkeletalMesh` default or `StaticMesh`), `EnemyMesh`, `StaticEnemyMesh`, `EnemyMaterial` (`UMaterialInterface`), optional `bApplyTintColor`/`TintColor`/`TintColorParameterName`, `WalkAnimation`, `SwiftAura` (attached via `UEffectSubsystem::SpawnAttachedNiagara` to `GetActivePresentationComponent()`), and `BonusGoldMesh`. Holds `MeshOffset`, `WalkReferenceSpeed`, `SwiftMeshScale`, unified `FPresentationCue` `HitCue`/`DeathCue`, and legacy fallback `FPrimaryAssetId`s under primary type `EnemyData`. `StaticMesh` enemies bypass skeletal/walk-animation requirements and reset cleanly alongside `GetMesh()` in `ReleasePreparedPresentation()` / `ActivateActor_Implementation()`. `AEnemySpawnDirector` retains a non-blocking `OptionalCueAssets` handle alongside `PreparedAssets` (released on `StopWeaveSpawning`/`EndPlay`). | `Source/BornToEndure/Data/EnemyDataAsset.h`, `Source/BornToEndure/Data/EnemyDataAsset.cpp` |
| `UCombatStatusEffectDataAsset` (`UDataAsset`) | Defines `DisplayName`, `Description`, `FCombatStatusEffectSpec EffectSpec`, and optional `ApplyCue`, `LoopCue`, and `TickCue` (`FPresentationCue`, collected via `AppendOptionalCuePaths`). `ApplyCue` plays on apply/refresh, `LoopCue` attaches persistently to the target while active, and `TickCue` optionally plays on periodic DoT ticks. | `Source/BornToEndure/Data/CombatStatusEffectDataAsset.h` |
| Status & Game Types | Status enums/structs (`FCombatStatusEffectEntry`, `FCombatPeriodicDamageEntry`, `FCombatStatModifierEntry`, `FCombatStatusEffectSpec`) and reward structs (`FEnemyRewardPayload`, `FPetDamageMap`) | `Source/BornToEndure/Data/CombatStatusEffectTypes.h`, `Source/BornToEndure/Data/GameTypes.h` |
| `ABaseEnemy` (`APawn`) | **Legacy prototype** (`Destroy()` on death, hardcoded `DamageAmount -= 5`, commented FX delegates; still referenced by `BTService_DetectEnemy.cpp` and `Test_BTSandBTTask_BP_CPP.h`) | `Source/BornToEndure/Character/Enemy/BaseEnemy.h`, `Source/BornToEndure/Character/Enemy/BaseEnemy.cpp` |

---

## 3. Execution and Data Flow

### 3.1 Pooled Enemy Two-Stage Activation & Deactivation

```mermaid
stateDiagram-v2
    [*] --> Inactive : Pooled & Deactivated
    Inactive --> ActivatedUninitialized : ActivateActor()\n++ActivationGeneration\nbEnemyActive=true, bCombatDataReady=false\nCollision off, AI stopped
    ActivatedUninitialized --> Initialized : TryInitializePreparedEnemy\nRetain bundle, apply stats and reset appearance\nbEnemyDataInitialized=true
    ActivatedUninitialized --> Inactive : Init failure -> ReturnPoolActor
    Initialized --> CombatReady : MarkEnemyCombatReady()\nbCombatDataReady=true, Collision on\nSchedule single pursuit and contact owners
    Initialized --> Inactive : MarkReady failure -> ReturnPoolActor
    CombatReady --> Dying : Lethal commit\nHP and death generation fixed
    Dying --> Inactive : ReturnPoolActor(this) -> DeactivateActor()\nClear status, timers, pursuit, claim and bundle\nPark at (0,0,-10000), ++ActivationGeneration
```

- **Generation guard (`ActivationGeneration`):** Captured in `FCombatTargetRef` by attackers and status effects. Incremented on both `ActivateActor_Implementation` and `DeactivateActor_Implementation` so stale projectiles, delayed AoE ticks, or status DoTs targeting a recycled pool instance are rejected.
- **Net-startup exception:** Enemies placed directly in a level (net-startup actors) auto-mark combat-ready during `BeginPlay`.
- **Prepared pursuit:** One native `MoveToActor` goal tracks the Player. A staggered timer recovers from a stale goal or a failed path. Stun clears the request and the native timer. Legacy initialization retains the configured Behavior Tree.
- **Prepared contact:** Begin overlap schedules an evaluation, and end overlap clears the timer when the list empties. Candidates must pass capsule reach, vertical separation, line-of-sight and receiver readiness. The nearest candidate uses an actor-name tie-break. The Enemy reserves its local deadline before invoking the receiver and retries temporary rejection while overlaps persist. Attack-speed changes and stun preserve the remaining cooldown fraction. Legacy contact retains the 10 Normal damage and 3 s local cooldown.

### 3.2 Damage Reception, Elemental Mitigation, and Death

The editor-only manual target uses the existing enemy Blueprint and normal damage, target generation, and status handling. It starts at 99,999 HP with zero experience and gold rewards. It keeps the body collision channels used for enemy detection, aiming, and projectiles. The debug spawn disables autonomous movement and melee collision. Positive applied damage contributes to the target's displayed hit count. See [the PetTest Enemy tab](../Reference/TestingAndDebugging.md#manual-enemy-target-in-pettest).

Raw UE and combat requests enter the shared [receiver contract](./CombatWeaponsAndSkills.md#32-hit-resolution-and-weapon-effect-cascade). Direct and periodic damage read the exact registered elemental resistance and current Defense. Defense uses the activated row and the existing Defense status adjustment. Accepted zero damage consumes the request and emits no UE damage or hit cues.

1. Commit actual HP loss and attribute it to a valid Pet GUID, row, and granular damage source (`Weapon` / `ActiveSkill` / `WeaponEffect` / `StatusEffect` via `FEnemyRewardPayload::RegisterInstanceDamage`), when present. A lethal commit sets readiness false, records the killed generation and `KillerPetInstanceId`, clears the attack timer, and captures the terminal subscriptions and eligible reward payload before callbacks.
2. A prepared lethal commit closes attacks and collision before the UE damage bundle. `OnEnemyDeathConfirmed(this, DeathGeneration)` broadcasts once before an eligible `OnEnemyKilled`. A prepared life snapshots Player or owned Pet credit against its registered recipient, while the legacy path preserves its Pet-only eligibility. The progression listener and post-broadcast fallback consume the same staged claim. Detached death cues use the committed location.
3. Complete return only after notifications and deactivation. No reentrant hit can change HP, and no pool acquisition can expose the held Enemy to a new generation. `WasCombatGenerationKilled(Generation)` and the existing `WasGenerationKilled` query the last confirmed death generation.

### 3.3 Status Effect Runtime (`UCombatStatusEffectComponent`)

1. **Application (`TryApplyStatus`):**
   - Rejects when `!World`, `!IsValid(Owner)`, `!Owner->HasAuthority()`, owner mismatch, `!IsStatusTargetCurrent`, `Origin == DamageOverTime` (prevents DoT-from-DoT loops), invalid `Spec`, or refresh policy `Ignore` / mismatched `CompareScriptStruct` on existing active tag.
   - Reads polymorphic `Spec.Effects` (`FInstancedStruct` of `FCombatPeriodicDamageEntry` / `FCombatStatModifierEntry`), falling back to legacy `Spec.PeriodicDamage` / `Spec.MoveSpeed` when `Effects` is empty.
   - `/Game/Data/Status/DA_Status_Burning` uses one enabled `Fixed` Fire periodic entry with magnitude 5, an interval of 1 second, and no tick on application. Its legacy `PeriodicDamage` fallback matches the entry. Burning lasts 5 seconds with one stack. A successful refresh keeps the next tick time and updates the damage source to the latest successful applier.
   - Updates stacks/expiration according to `ECombatStatusStackPolicy`, synchronizes optional persistent `LoopCue` visuals (received alongside optional `TickCue` through `ICombatReceiver::TryApplyCombatStatusWithCues` without altering `FCombatStatusEffectSpec`) into GC-safe `UPROPERTY(Transient) ActiveLoopComponents` before broadcasting `OnStatusChanged(Spec.StatusTag, Stacks)`.
   - **Persistent `LoopCue` & optional `TickCue` lifecycle:** Attaches loaded `LoopCue.Niagara` to `ACharacter::GetMesh()` (fallback `Owner->GetRootComponent()`) via `UEffectSubsystem::SpawnAttachedNiagara(..., bAutoDestroy = false)` with `LocationOffset` and `NiagaraScale`. Same-status refresh/stacking reuses the live `UNiagaraComponent` when the system matches (preventing component leaks) and replaces cleanly when the system differs; `LoopCue.Sound` plays at most on initial apply. `UEffectSubsystem::AreCombatCuesEnabled` suppresses `LoopCue`/`TickCue` playback without affecting status gameplay, DoT, or stat modifiers. Managed loop components are immediately torn down (`DeactivateImmediate()` + `DestroyComponent()`) on expiration/stale-target removal in `ProcessDueEffects`, `ClearAllEffects()` (pooled enemy `DeactivateActor`/`ActivateActor`, non-pooled enemy lethal `FinishCombatHit`, Pet `NotifyDowned`), and `EndPlay()`.
2. **Single-timer scheduling (`ScheduleNextEvent` / `ProcessDueEffects`):**
   - Uses one `FTimerHandle` scheduled for the earliest timestamp across all active `ExpiresAt` and `NextDamageAt` entries.
   - If `Delay <= 0` (e.g., `bExecuteOnApply` DoT), uses `SetTimerForNextTick` so damage runs after the synchronous receiver transaction.
   - `ProcessDueEffects` snapshots due events, orders expirations before DoTs (then timestamp, tag lexical order, periodic index), verifies `Revision` against mid-loop mutations, removes expired/stale entries and destroys only that tag's loop visual before `OnStatusChanged(Tag, 0)`, advances `NextDamageAt` modulo interval (no missed-tick catch-up), enforces `MaxDamageExecutionsPerCallback = 8`, issues a terminal `DamageOverTime` request through `FCombatHitResolver`, and plays `TickCue` via `UEffectSubsystem::PlayCueAtLocation` when loaded and the target remains current. A callback that removes or recycles the owner stops that generation's remaining work.
3. **Enemy reaction (`ABaseEnemyCharacter::HandleStatusChanged`):**
   - On `Combat.Status.Stunned`, prepared lives stop native pursuit and suspend the contact clock with its remaining cooldown fraction. Legacy lives pause or resume `UBrainComponent` and `AttackTimerHandle`. Both set `MaxWalkSpeed = 0` while stunned.
   - Recomputes `MaxWalkSpeed` from `UCombatStatusEffectComponent::GetStatAdjustment(ECombatStatusStat::MoveSpeed, ...)`.

---

## 4. Contracts, Ownership, and Observed Limitations

- **Ownership:** `ABaseEnemyCharacter` owns `UElementCombatComponent`, `UCombatStatusEffectComponent`, `AttackRangeCollision`, and `FEnemyRewardPayload` (note: `TObjectPtr<UEnemyDataAsset> CurrentEnemyDataAsset` in `BaseEnemyCharacter.h` is not marked `UPROPERTY()`). Pooled enemy actors are spawned and owned by the world via `UObjectPoolSubsystem`.
- **Key numeric constants (source-confirmed):**
  - `MaxDamageExecutionsPerCallback = 8` (`CombatStatusEffectComponent.cpp`).
  - `FCombatPeriodicDamageSpec::IntervalSeconds` minimum `0.001f` s (`CombatStatusEffectTypes.h`).
  - `ABaseEnemyCharacter` defaults: `MaxHealth = 100.f`, `MoveSpeed = 300.f`, `AttackCooldown = 3.0f` s, pool park location `(0, 0, -10000)`.
- **Observed implementation caveats (read-only facts, not modified):**
  - **Hit FX preload/unload asymmetry:** `BeginPlay` preloads default `HitEnemySoundId`/`HitEnemyNiagaraId` wrapped in hardcoded `SoundDataAsset`/`NiagaraDataAsset` types; `TryInitializeEnemy` overwrites and preloads the raw `FPrimaryAssetId`s directly without unloading previous ones; `EndPlay` unloads only the final IDs (re-wrapped in hardcoded types).
  - **Missing generation check in `GetActiveStatusTiming`:** Unlike `HasStatus` and `GetStatAdjustment`, `GetActiveStatusTiming` checks `ExpiresAt` without `IsStatusTargetCurrent`.

---

## 5. Delegates and Events

Canonical 9-field contracts for all delegates owned by this system. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `FOnEnemyDeathConfirmed` / `ABaseEnemyCharacter::OnEnemyDeathConfirmed`
- **Identity and type:** Native multicast delegate, type `FOnEnemyDeathConfirmed`, member `ABaseEnemyCharacter::OnEnemyDeathConfirmed`.
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(ABaseEnemyCharacter*, uint32 /*DeathGeneration*/)`
- **Purpose:** Notifies runtime observers (such as Pet direct `AttackTarget` execution) that a specific pooled `ActivationGeneration` ended via confirmed death, independently of reward eligibility and before pool return increments `ActivationGeneration`.
- **Emission/invocation:** `ABaseEnemyCharacter::CommitCombatHit` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`) captures the bindings at the lethal commit. It broadcasts after UE damage feedback and collision handling, before the eligible reward and return. The receiver pointer conveys historical identity alongside the confirmed generation.
- **Binding and receiver:** `APetCompanionAIController::BindDirectAttackDeathDelegate` (`Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp`) binds `APetCompanionAIController::HandleDirectAttackEnemyDeathConfirmed` via `AddUObject` while tracking an active direct `AttackTarget` enemy.
- **Unbinding and lifetime:** `APetCompanionAIController::UnbindDirectAttackDeathDelegate` removes the handle on target switch, direct-attack end, `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`. `ABaseEnemyCharacter::EndPlay` clears live bindings. The in-progress lethal commit holds the captured listeners until its terminal notification.
- **Downstream effect:** Marks the direct `AttackTarget` order's target as confirmed-killed (`Completed`) rather than generic `TargetLost`, enabling accurate Pet command completion even when the killing blow is non-pet-sourced. See [Pet AI and Tactical Commands](./PetAIAndCommands.md#33-returning-autonomous-normal-combat-direct-commands-free-roaming-and-unified-movement-ownership).
- **Evidence/status:** Source-confirmed and verified in P07 Automation/PIE tests (`T07a`, `T07c`, `T07d`, `T07e`) on 2026-12-07 KST.

### `FOnEnemyKilled` / `ABaseEnemyCharacter::OnEnemyKilled`
- **Identity and type:** Dynamic multicast delegate (`BlueprintAssignable`), type `FOnEnemyKilled`, member `ABaseEnemyCharacter::OnEnemyKilled`.
- **Declaration and owner:** Type declared in `Source/BornToEndure/Data/GameTypes.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`); member declared on `ABaseEnemyCharacter` in `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h`.
- **Exact signature:** `void(const FEnemyRewardPayload& EnemyRewardPayload)`
- **Purpose:** Delivers accumulated EXP, Gold, killer Pet row name, and per-Pet damage map when an enemy dies from a Pet-sourced killing blow.
- **Emission/invocation:** `ABaseEnemyCharacter::CommitCombatHit` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`) captures the eligible prepared Player/owned Pet reward or legacy Pet reward and bindings at the lethal commit. It broadcasts after `OnEnemyDeathConfirmed`, before releasing the held Enemy.
- **Binding and receiver:** `UPlayerExperienceComponent::RegisterEnemyPayload` (`Source/BornToEndure/Component/PlayerExperienceComponent.cpp`) binds `UPlayerExperienceComponent::OnEnemyKilledHandler` via `RemoveDynamic` + `AddDynamic` (called by `RegisterPreparedReward` after successful placement, and directly by legacy fixtures). Blueprint bindings via `BlueprintAssignable` are **unverified (UE-MCP unavailable during the original inspection)**.
- **Unbinding and lifetime:** `UPlayerExperienceComponent` calls `RemoveDynamic` before re-binding on spawn reuse. `DiscardPreparedReward` removes the prepared progression binding on pool return and EndPlay. The same component also discards an open claim. Legacy bindings keep their existing reuse behavior.
- **Downstream effect:** `UPlayerExperienceComponent::OnEnemyKilledHandler` grants EXP/Gold, checks level-up, and forwards `FEnemyRewardPayload` (`PetInstanceContributions`, `KillerPetInstanceId`, and legacy `KillerPetId` / `PetDamageMap` / `TotalDamageReceiced`) to `ACombatPlayerState::RecordEnemyRewardStats` (which also preserves legacy `PetDamageStats`). See [Player and Progression](./PlayerAndProgression.md) and [Game Flow and Session](./GameFlowAndSession.md).
- **Evidence/status:** Source-confirmed (C++); Blueprint dynamic bindings unverified.

### `FOnEnemyDeactivated` / `ABaseEnemyCharacter::OnEnemyDeactivated`
- **Identity and type:** Dynamic multicast delegate (`BlueprintAssignable`), type `FOnEnemyDeactivated`, member `ABaseEnemyCharacter::OnEnemyDeactivated`.
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(ABaseEnemyCharacter* Enemy)`
- **Purpose:** Intended *(inferred from name/declaration)* to notify observers when a pooled enemy deactivates.
- **Emission/invocation:** None confirmed in C++ source.
- **Binding and receiver:** None confirmed in C++ source; Blueprint bindings unverified (UE-MCP unavailable during the original inspection).
- **Unbinding and lifetime:** N/A (never bound/emitted in C++).
- **Downstream effect:** None in C++.
- **Evidence/status:** Source-confirmed **unused** in C++; Blueprint usage unverified.

### `FOnEnemyHitSound` / `ABaseEnemyCharacter::OnEnemyHitSound`
- **Identity and type:** Native single-cast delegate, type `FOnEnemyHitSound`, member `ABaseEnemyCharacter::OnEnemyHitSound`. *(Commented-out legacy declaration/member also exists in `Source/BornToEndure/Character/Enemy/BaseEnemy.h`.)*
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Triggers enemy hit sound playback via `UEffectSubsystem` without direct runtime coupling inside `TakeDamage`.
- **Emission/invocation:** `ABaseEnemyCharacter::CommitCombatHit` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`), after `Super::TakeDamage` on the same usable generation.
- **Binding and receiver:** `ABaseEnemyCharacter::BeginPlay` (`BaseEnemyCharacter.cpp`) binds `UEffectSubsystem::SpawnSoundAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `DeactivateActor_Implementation` or `EndPlay`; safe against destroyed `UEffectSubsystem` because `BindUObject` holds a weak UObject reference.
- **Downstream effect:** Invokes `UEffectSubsystem::SpawnSoundAtLocation` with `HitEnemySoundId.PrimaryAssetName` and actor location. See [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- **Evidence/status:** Source-confirmed (active on `ABaseEnemyCharacter`; commented-out legacy copy on `ABaseEnemy`).

### `FOnEnemyHitNiagara` / `ABaseEnemyCharacter::OnEnemyHitNiagara`
- **Identity and type:** Native single-cast delegate, type `FOnEnemyHitNiagara`, member `ABaseEnemyCharacter::OnEnemyHitNiagara`. *(Commented-out legacy declaration/member also exists in `Source/BornToEndure/Character/Enemy/BaseEnemy.h`.)*
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Triggers enemy hit Niagara VFX playback via `UEffectSubsystem`.
- **Emission/invocation:** `ABaseEnemyCharacter::CommitCombatHit` (`BaseEnemyCharacter.cpp`), after hit sound if the same generation remains usable.
- **Binding and receiver:** `ABaseEnemyCharacter::BeginPlay` (`BaseEnemyCharacter.cpp`) binds `UEffectSubsystem::SpawnNiagaraAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `DeactivateActor_Implementation` or `EndPlay`; relies on `BindUObject` weak reference and actor destruction.
- **Downstream effect:** Invokes `UEffectSubsystem::SpawnNiagaraAtLocation` with `HitEnemyNiagaraId.PrimaryAssetName` and actor location. See [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- **Evidence/status:** Source-confirmed (active on `ABaseEnemyCharacter`; commented-out legacy copy on `ABaseEnemy`).

### `FOnCombatStatusChanged` / `UCombatStatusEffectComponent::OnStatusChanged`
- **Identity and type:** Native multicast delegate, type `FOnCombatStatusChanged`, member `UCombatStatusEffectComponent::OnStatusChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/CombatStatusEffectComponent.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `UCombatStatusEffectComponent`.
- **Exact signature:** `void(FGameplayTag, int32)` *(status tag, new stack count; `0` on expiration or clear)*.
- **Purpose:** Notifies the owning actor when a status effect is applied, refreshed/stacked, expired, or cleared.
- **Emission/invocation:** `Source/BornToEndure/Component/CombatStatusEffectComponent.cpp`:
  - `TryApplyStatus` (broadcasts `Spec.StatusTag, Stacks`).
  - `ProcessDueEffects` (broadcasts `Due.Tag, 0` on expiration or stale-target removal).
  - `ClearAllEffects` (broadcasts `Tag, 0` for each cleared tag).
- **Binding and receiver:**
  - `ABaseEnemyCharacter::ABaseEnemyCharacter` (`BaseEnemyCharacter.cpp`) via `AddUObject(this, &ABaseEnemyCharacter::HandleStatusChanged)`.
  - `APetCompanionCharacter::APetCompanionCharacter` (`Source/BornToEndure/Character/Pet/PetCompanionCharacter.cpp`) via `AddUObject(this, &APetCompanionCharacter::HandleStatusChanged)`.
  - Test subscriber in `Source/BornToEndure/Tests/WeaponEffectTests.cpp` via `AddLambda` (stored in `FDelegateHandle StatusHandle`).
- **Unbinding and lifetime:**
  - `ABaseEnemyCharacter::EndPlay` calls `StatusEffectComp->OnStatusChanged.RemoveAll(this)`.
  - `APetCompanionCharacter::EndPlay` calls `StatusEffectComp->OnStatusChanged.RemoveAll(this)`.
  - `WeaponEffectTests.cpp` unbinds via `ON_SCOPE_EXIT { Status->OnStatusChanged.Remove(StatusHandle); }`.
- **Downstream effect:** Updates enemy stun/AI/movement speed (`ABaseEnemyCharacter::HandleStatusChanged`) or Pet status reactions (`APetCompanionCharacter::HandleStatusChanged`, see [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md)).
- **Evidence/status:** Source-confirmed.

### Engine Delegate Usages in This System
- `AttackRangeCollision->OnComponentBeginOverlap` (`ABaseEnemyCharacter`): Bound via `AddUniqueDynamic` in `DelegateBindng()` (called from `ActivateActor_Implementation`) and unbound via `RemoveDynamic` in `DelegateUnbinding()` (called from `DeactivateActor_Implementation`; not called in `EndPlay`).

---

## 6. Validation and Limitations

The isolated enemy combat fixture uses `/Game/Tests/Enemies/L_EnemyCombat` and the gameplay GameMode. See the [native Functional procedure](../Reference/TestingAndDebugging.md#enemy-combat-functional-world) and [enemy authoring guide](../Guides/EnemyAuthoring.md). The [P04 progress record](../Plans/EnemyCombatRework/P04_AssetMigration.md#progress-record) tracks saved-map verification, PIE evidence and attended presentation checks.

- **Automated tests:** `Source/BornToEndure/Tests/PetDamageTests.cpp`, `PetStatusEffectTests.cpp`, and `WeaponEffectTests.cpp` test elemental resistance, generation guards, `AttackId` deduplication, status stacking/DoT/expiration, and enemy death reward gating. P07 `PetAITargetTests.cpp` (`T07c.TargetLossAndStalePath`) and `PetAIWorldScenario.cpp` (`T07a`, `T07d`, `T07e`) verify `OnEnemyDeathConfirmed` / `WasGenerationKilled` kill confirmation vs pool reuse/destruction (`Saved/Logs/P07_Verification_Final.log`, 2026-12-07 KST). See [Testing and Debugging](../Reference/TestingAndDebugging.md).
- **Unverified (UE-MCP unavailable during the original inspection):** `DT_EnemyData` balance values, `DA_Status_*` effect definitions, `BT_BaseEnemy` behavior tree structure, and any Blueprint `OnEnemyKilled` / `OnEnemyDeactivated` bindings.
