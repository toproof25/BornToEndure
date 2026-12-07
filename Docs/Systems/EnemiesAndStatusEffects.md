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
| `ABaseEnemyCharacter` (`ACharacter`, `IPoolable`) | Active pooled enemy; damage receiver, reward tracker, melee attacker, confirmed-death notifier, and status consumer (`ActivateActor_Implementation`, `TryInitializeEnemy`, `MarkEnemyCombatReady`, `CanAcceptCombatHit`, `TakeDamage`, `TryApplyWeaponStatus`, `HandleDeath`, `WasGenerationKilled`, `OnEnemyDeathConfirmed`, `DeactivateActor_Implementation`) | `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h`, `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp` |
| `ABaseEnemyAIController` (`AAIController`) | Runs enemy Behavior Tree once `IsCombatReady()` is true; writes `"TargetActor"` Blackboard key (`OnPossess`, `SetTargetPlayer`) | `Source/BornToEndure/AI/Enemy/BaseEnemyAIController.h`, `Source/BornToEndure/AI/Enemy/BaseEnemyAIController.cpp` |
| `UElementCombatComponent` (`UActorComponent`) | Stores elemental resistances and computes mitigated damage (`InitializeElementResistance`, `CalculateDamageWithElementResistance`) | `Source/BornToEndure/Component/ElementCombatComponent.h`, `Source/BornToEndure/Component/ElementCombatComponent.cpp` |
| `UCombatStatusEffectComponent` (`UActorComponent`) | Single-timer receiver-side status effect runtime (`TryApplyStatus`, `ClearAllEffects`, `HasStatus`, `GetStatAdjustment`, `GetMoveSpeedAdjustment`, `GetActiveStatusTiming`, `ProcessDueEffects`) | `Source/BornToEndure/Component/CombatStatusEffectComponent.h`, `Source/BornToEndure/Component/CombatStatusEffectComponent.cpp` |
| `UEnemyDataAsset` (`UPrimaryDataAsset`) | Holds soft `EnemyMesh`, `EnemyMaterial` (`AssetBundles = "Game"`), `HitEnemySoundId`, `HitEnemyNiagaraId` (`PrimaryAssetType = "EnemyData"`) | `Source/BornToEndure/Data/EnemyDataAsset.h`, `Source/BornToEndure/Data/EnemyDataAsset.cpp` |
| `UCombatStatusEffectDataAsset` (`UDataAsset`) | Defines `DisplayName`, `Description`, and `FCombatStatusEffectSpec EffectSpec` | `Source/BornToEndure/Data/CombatStatusEffectDataAsset.h` |
| Status & Game Types | Status enums/structs (`FCombatStatusEffectEntry`, `FCombatPeriodicDamageEntry`, `FCombatStatModifierEntry`, `FCombatStatusEffectSpec`) and reward structs (`FEnemyRewardPayload`, `FPetDamageMap`) | `Source/BornToEndure/Data/CombatStatusEffectTypes.h`, `Source/BornToEndure/Data/GameTypes.h` |
| `ABaseEnemy` (`APawn`) | **Legacy prototype** (`Destroy()` on death, hardcoded `DamageAmount -= 5`, commented FX delegates; still referenced by `BTService_DetectEnemy.cpp` and `Test_BTSandBTTask_BP_CPP.h`) | `Source/BornToEndure/Character/Enemy/BaseEnemy.h`, `Source/BornToEndure/Character/Enemy/BaseEnemy.cpp` |

---

## 3. Execution and Data Flow

### 3.1 Pooled Enemy Two-Stage Activation & Deactivation

```mermaid
stateDiagram-v2
    [*] --> Inactive : Pooled & Deactivated
    Inactive --> ActivatedUninitialized : ActivateActor()\n++ActivationGeneration\nbEnemyActive=true, bCombatDataReady=false\nCollision off, AI stopped
    ActivatedUninitialized --> Initialized : TryInitializeEnemy(EnemyData, DifficultyValues)\nFetch UEnemyDataAsset via AssetManager\nStats/Mesh/Resistances/FX IDs set\nbEnemyDataInitialized=true
    ActivatedUninitialized --> Inactive : Init failure -> ReturnPoolActor
    Initialized --> CombatReady : MarkEnemyCombatReady()\nbCombatDataReady=true, Collision on\nRun BT + SetTargetPlayer
    Initialized --> Inactive : MarkReady failure -> ReturnPoolActor
    CombatReady --> Dying : CurrentHealth <= 0 in TakeDamage\nbCombatDataReady=false\nHandleDeath()
    Dying --> Inactive : ReturnPoolActor(this) -> DeactivateActor()\nClear status effects/timers/AI/overlap\nPark at (0,0,-10000), ++ActivationGeneration
```

- **Generation guard (`ActivationGeneration`):** Captured in `FCombatTargetRef` by attackers and status effects. Incremented on both `ActivateActor_Implementation` and `DeactivateActor_Implementation` so stale projectiles, delayed AoE ticks, or status DoTs targeting a recycled pool instance are rejected.
- **Net-startup exception:** Enemies placed directly in a level (net-startup actors) auto-mark combat-ready during `BeginPlay`.
- **Melee attack loop:** `ActivateActor` binds `AttackRangeCollision->OnComponentBeginOverlap` (`DelegateBindng`) to `OnAttackBeginOverlap`; `DeactivateActor` unbinds it (`DelegateUnbinding`). `OnAttackBeginOverlap` schedules `ResetAttack` for next tick (`SetTimerForNextTick`), which calls `TryAttackNearestTarget` (applying hardcoded `10.f` melee damage and arming `AttackTimerHandle` for `AttackCooldown`, default `3.0f` s); `UpdateStunState()` pauses/resumes `AttackTimerHandle` while stunned.

### 3.2 Damage Reception, Elemental Mitigation, and Death

Entry point: `FCombatHitResolver::ResolveHit` (see [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md#32-hit-resolution-and-weapon-effect-cascade)) or `UCombatStatusEffectComponent::ProcessDueEffects` (with `Origin = DamageOverTime`) calls `ABaseEnemyCharacter::TakeDamage`.

1. **Guards & deduplication:**
   - Requires `IsCombatReady()`, `CanBeDamaged()`, `!bDamageInProgress`, finite `DamageAmount > 0`.
   - When `DamageEvent.IsOfType(FCombatDamageEvent::ClassID)`: validates `CanAcceptCombatHit(Target, AttackId)` (`!bDamageInProgress`, valid `AttackId`, `Target.Actor == this`, `Target.IsCurrent()` generation match, and `!AppliedAttackIds.Contains(AttackId)`), records `AttackId` in `AppliedAttackIds`, and sets `CapturedResult->bAcceptedHit = true` (when `CapturedResult != nullptr`; DoT calls pass `nullptr`). Plain `FDamageEvent` calls bypass `AttackId` deduplication and default the element tag to `Combat.Element.Normal`.
   - Acquires `TGuardValue<bool> DamageGuard(bDamageInProgress, true)` to block reentrant damage.
2. **Elemental resistance (`UElementCombatComponent`):**
   - `CalculateDamageWithElementResistance` accepts six whitelisted combat element tags (`Combat.Element.Normal`, `Fire`, `Water`, `Ice`, `Poison`, `Bleed`); any unrecognized tag falls back to `Normal`.
   - Computes `BaseDamage * (1.f - Resistance)` with `Resistance` clamped to `[0.f, 1.f]`.
3. **Health mutation & damage attribution:**
   - Clamps applied damage to `FMath::Min(CurrentHealth, Resolved)`. If `Applied <= 0.f` (e.g., 100% resistance), returns `0.f` early (after `AttackId` recording and `bAcceptedHit = true`), skipping `Super::TakeDamage`, hit FX, attribution, and death.
   - Subtracts `Applied` from `CurrentHealth` and writes `CapturedResult->AppliedDamage = Applied` (when non-null).
   - If the attack has valid `SourcePetInstanceId` and non-`None` `SourcePetRowName`, calls `EnemyRewardPayload.RegisterDamage(SourcePetRowName, Applied)`.
   - If lethal (`CurrentHealth <= 0.f`), immediately sets `bCombatDataReady = false` and stores `EnemyRewardPayload.KillerPetId`.
4. **Feedback & death finalization:**
   - Calls `Super::TakeDamage`, re-checks `ActivationGeneration == DamageGeneration && !IsActorBeingDestroyed()`, and executes `OnEnemyHitSound` / `OnEnemyHitNiagara` (gated by `HitEnemySoundId.IsValid()` / `HitEnemyNiagaraId.IsValid()`).
   - If lethal on the same generation, `HandleDeath(bPetSource, CapturedResult)` snapshots `EnemyRewardPayload`, sets `bDeathHandled = true`, records `LastKilledGeneration = DeathGeneration`, clears `AttackTimerHandle`, disables collision, marks `CapturedResult->bKilled = true`, broadcasts `OnEnemyDeathConfirmed(this, DeathGeneration)` **unconditionally regardless of reward eligibility**, broadcasts `OnEnemyKilled(RewardSnapshot)` **only when `bGrantPetReward` is true**, and returns the actor via `UObjectPoolSubsystem::ReturnPoolActor(this)` (see [Object Pooling and Effect Streaming](./PoolingAndEffects.md)). `WasGenerationKilled(ExpectedGeneration)` allows polling whether a given non-zero activation generation ended via confirmed kill rather than plain deactivation/destruction.

### 3.3 Status Effect Runtime (`UCombatStatusEffectComponent`)

1. **Application (`TryApplyStatus`):**
   - Rejects when `!HasAuthority()`, owner mismatch, `!IsStatusTargetCurrent`, `Origin == DamageOverTime` (prevents DoT-from-DoT loops), invalid `Spec`, or refresh policy `Ignore` / mismatched `CompareScriptStruct` on existing active tag.
   - Reads polymorphic `Spec.Effects` (`FInstancedStruct` of `FCombatPeriodicDamageEntry` / `FCombatStatModifierEntry`), falling back to legacy `Spec.PeriodicDamage` / `Spec.MoveSpeed` when `Effects` is empty.
   - Updates stacks/expiration according to `ECombatStatusStackPolicy` and broadcasts `OnStatusChanged(Spec.StatusTag, Stacks)`.
2. **Single-timer scheduling (`ScheduleNextEvent` / `ProcessDueEffects`):**
   - Uses one `FTimerHandle` scheduled for the earliest timestamp across all active `ExpiresAt` and `NextDamageAt` entries.
   - If `Delay <= 0` (e.g., `bExecuteOnApply` DoT), uses `SetTimerForNextTick` so damage runs outside `TakeDamage`'s `bDamageInProgress` reentrancy guard.
   - `ProcessDueEffects` snapshots due events, orders expirations before DoTs (then timestamp, tag lexical order, periodic index), verifies `Revision` against mid-loop mutations, removes expired/stale entries (`OnStatusChanged(Tag, 0)`), advances `NextDamageAt` modulo interval (no missed-tick catch-up), enforces `MaxDamageExecutionsPerCallback = 8`, and invokes `Target->TakeDamage` with `Origin = DamageOverTime` and a fresh `AttackId`.
3. **Enemy reaction (`ABaseEnemyCharacter::HandleStatusChanged`):**
   - On `Combat.Status.Stunned`: pauses/resumes `UBrainComponent`, stops movement, pauses/resumes `AttackTimerHandle`, and sets `MaxWalkSpeed = 0` while stunned.
   - Recomputes `MaxWalkSpeed` from `UCombatStatusEffectComponent::GetStatAdjustment(ECombatStatusStat::MoveSpeed, ...)`.

---

## 4. Contracts, Ownership, and Observed Limitations

- **Ownership:** `ABaseEnemyCharacter` owns `UElementCombatComponent`, `UCombatStatusEffectComponent`, `AttackRangeCollision`, and `FEnemyRewardPayload` (note: `TObjectPtr<UEnemyDataAsset> CurrentEnemyDataAsset` in `BaseEnemyCharacter.h` is not marked `UPROPERTY()`). Pooled enemy actors are spawned and owned by the world via `UObjectPoolSubsystem`.
- **Key numeric constants (source-confirmed):**
  - `MaxDamageExecutionsPerCallback = 8` (`CombatStatusEffectComponent.cpp`).
  - `FCombatPeriodicDamageSpec::IntervalSeconds` minimum `0.001f` s (`CombatStatusEffectTypes.h`).
  - `ABaseEnemyCharacter` defaults: `MaxHealth = 100.f`, `MoveSpeed = 300.f`, `AttackCooldown = 3.0f` s, pool park location `(0, 0, -10000)`.
- **Observed implementation caveats (read-only facts, not modified):**
  - **Non-MoveSpeed enemy status modifiers are log-only:** `HandleStatusChanged` logs `AttackPower`, `Defense`, and `AttackSpeed` adjustments, but `TryAttackNearestTarget` applies hardcoded `10.f` damage (ignoring `EnemyData.AttackPower` and status modifiers) and `TakeDamage` does not apply defense modifiers.
  - **Non-pet killing blow suppresses reward broadcast:** `OnEnemyKilled.Broadcast(RewardSnapshot)` is gated on `bGrantPetReward` (the killing hit being pet-sourced), even if pets contributed earlier damage. Non-reward-conditional confirmed kill tracking uses `OnEnemyDeathConfirmed` and `WasGenerationKilled(ExpectedGeneration)`.
  - **Hit FX preload/unload asymmetry:** `BeginPlay` preloads default `HitEnemySoundId`/`HitEnemyNiagaraId` wrapped in hardcoded `SoundDataAsset`/`NiagaraDataAsset` types; `TryInitializeEnemy` overwrites and preloads the raw `FPrimaryAssetId`s directly without unloading previous ones; `EndPlay` unloads only the final IDs (re-wrapped in hardcoded types).
  - **Missing generation check in `GetActiveStatusTiming`:** Unlike `HasStatus` and `GetStatAdjustment`, `GetActiveStatusTiming` checks `ExpiresAt` without `IsStatusTargetCurrent`.
  - **Null-owner guard:** `UCombatStatusEffectComponent::TryApplyStatus` calls `GetOwner()->HasAuthority()` without first checking `GetOwner()`.

---

## 5. Delegates and Events

Canonical 9-field contracts for all delegates owned by this system. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `FOnEnemyDeathConfirmed` / `ABaseEnemyCharacter::OnEnemyDeathConfirmed`
- **Identity and type:** Native multicast delegate, type `FOnEnemyDeathConfirmed`, member `ABaseEnemyCharacter::OnEnemyDeathConfirmed`.
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(ABaseEnemyCharacter*, uint32 /*DeathGeneration*/)`
- **Purpose:** Notifies runtime observers (such as Pet direct `AttackTarget` execution) that a specific pooled `ActivationGeneration` ended via confirmed death, independently of reward eligibility (`bGrantPetReward`) and before pool return increments `ActivationGeneration`.
- **Emission/invocation:** `ABaseEnemyCharacter::HandleDeath` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`), immediately after setting `bDeathHandled = true`, recording `LastKilledGeneration = DeathGeneration`, and disabling collision—before `OnEnemyKilled` and `ReturnPoolActor(this)`.
- **Binding and receiver:** `APetCompanionAIController::BindDirectAttackDeathDelegate` (`Source/BornToEndure/Character/Pet/PetCompanionAIController.cpp`) binds `APetCompanionAIController::HandleDirectAttackEnemyDeathConfirmed` via `AddUObject` while tracking an active direct `AttackTarget` enemy.
- **Unbinding and lifetime:** `APetCompanionAIController::UnbindDirectAttackDeathDelegate` removes the handle on target switch, direct-attack end, `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`. `ABaseEnemyCharacter::EndPlay` calls `OnEnemyDeathConfirmed.Clear()`.
- **Downstream effect:** Marks the direct `AttackTarget` order's target as confirmed-killed (`Completed`) rather than generic `TargetLost`, enabling accurate Pet command completion even when the killing blow is non-pet-sourced. See [Pet AI and Tactical Commands](./PetAIAndCommands.md#33-returning-autonomous-normal-combat-direct-commands-free-roaming-and-unified-movement-ownership).
- **Evidence/status:** Source-confirmed and verified in P07 Automation/PIE tests (`T07a`, `T07c`, `T07d`, `T07e`) on 2026-12-07 KST.

### `FOnEnemyKilled` / `ABaseEnemyCharacter::OnEnemyKilled`
- **Identity and type:** Dynamic multicast delegate (`BlueprintAssignable`), type `FOnEnemyKilled`, member `ABaseEnemyCharacter::OnEnemyKilled`.
- **Declaration and owner:** Type declared in `Source/BornToEndure/Data/GameTypes.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`); member declared on `ABaseEnemyCharacter` in `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h`.
- **Exact signature:** `void(const FEnemyRewardPayload& EnemyRewardPayload)`
- **Purpose:** Delivers accumulated EXP, Gold, killer Pet row name, and per-Pet damage map when an enemy dies from a Pet-sourced killing blow.
- **Emission/invocation:** `ABaseEnemyCharacter::HandleDeath` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`), guarded by `if (bGrantPetReward)` after `bDeathHandled = true` and generation validation.
- **Binding and receiver:** `UPlayerExperienceComponent::RegisterEnemyPayload` (`Source/BornToEndure/Component/PlayerExperienceComponent.cpp`) binds `UPlayerExperienceComponent::OnEnemyKilledHandler` via `RemoveDynamic` + `AddDynamic` (called by `AEnemySpawner` when spawning pooled enemies). Blueprint bindings via `BlueprintAssignable` are **unverified (UE-MCP unavailable during the original inspection)**.
- **Unbinding and lifetime:** `UPlayerExperienceComponent` calls `RemoveDynamic` before re-binding on spawn reuse. `ABaseEnemyCharacter` **never clears or unbinds** `OnEnemyKilled` in `DeactivateActor_Implementation` or `EndPlay`.
- **Downstream effect:** `UPlayerExperienceComponent::OnEnemyKilledHandler` grants EXP/Gold, checks level-up, and forwards `KillerPetId` / `PetDamageMap` / `TotalDamageReceiced` to `ACombatPlayerState::UpdateDamageStats`. See [Player and Progression](./PlayerAndProgression.md) and [Game Flow and Session](./GameFlowAndSession.md).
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
- **Emission/invocation:** `ABaseEnemyCharacter::TakeDamage` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.cpp`), after `Super::TakeDamage` if generation still matches and actor is not being destroyed.
- **Binding and receiver:** `ABaseEnemyCharacter::BeginPlay` (`BaseEnemyCharacter.cpp`) binds `UEffectSubsystem::SpawnSoundAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `DeactivateActor_Implementation` or `EndPlay`; safe against destroyed `UEffectSubsystem` because `BindUObject` holds a weak UObject reference.
- **Downstream effect:** Invokes `UEffectSubsystem::SpawnSoundAtLocation` with `HitEnemySoundId.PrimaryAssetName` and actor location. See [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- **Evidence/status:** Source-confirmed (active on `ABaseEnemyCharacter`; commented-out legacy copy on `ABaseEnemy`).

### `FOnEnemyHitNiagara` / `ABaseEnemyCharacter::OnEnemyHitNiagara`
- **Identity and type:** Native single-cast delegate, type `FOnEnemyHitNiagara`, member `ABaseEnemyCharacter::OnEnemyHitNiagara`. *(Commented-out legacy declaration/member also exists in `Source/BornToEndure/Character/Enemy/BaseEnemy.h`.)*
- **Declaration and owner:** `Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseEnemyCharacter`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Triggers enemy hit Niagara VFX playback via `UEffectSubsystem`.
- **Emission/invocation:** `ABaseEnemyCharacter::TakeDamage` (`BaseEnemyCharacter.cpp`), immediately after `OnEnemyHitSound.ExecuteIfBound`.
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

- **Automated tests:** `Source/BornToEndure/Tests/PetDamageTests.cpp`, `PetStatusEffectTests.cpp`, and `WeaponEffectTests.cpp` test elemental resistance, generation guards, `AttackId` deduplication, status stacking/DoT/expiration, and enemy death reward gating. P07 `PetAITargetTests.cpp` (`T07c.TargetLossAndStalePath`) and `PetAIWorldScenario.cpp` (`T07a`, `T07d`, `T07e`) verify `OnEnemyDeathConfirmed` / `WasGenerationKilled` kill confirmation vs pool reuse/destruction (`Saved/Logs/P07_Verification_Final.log`, 2026-12-07 KST). See [Testing and Debugging](../Reference/TestingAndDebugging.md).
- **Unverified (UE-MCP unavailable during the original inspection):** `DT_EnemyData` balance values, `DA_Status_*` effect definitions, `BT_BaseEnemy` behavior tree structure, and any Blueprint `OnEnemyKilled` / `OnEnemyDeactivated` bindings.
