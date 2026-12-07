# Combat, Weapons, and Active Skills

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`). Blueprint weapon/projectile subclasses (`BP_RifleWeapon*`, `BP_BulletProjectile`, `BP_ArrowProjectile`) and DataAsset values (`DA_Weapon_*`, `DA_WeaponEffect_*`, `DA_Skill_*`) are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system executes Pet basic attacks, Pet active skills, weapon and projectile delivery, synchronous hit resolution, pre-/post-damage weapon effects (damage multipliers, status applications, explosions, persistent damage areas), healing zones, cascade recursion budgeting, and async asset preloading/leasing.

**Responsibilities:**
- Weapon preparation, transactional swap, basic attack timer loop, and active skill casting/cooldowns (`UPetCombatComponent`).
- Weapon and projectile actor delivery (`ABaseWeapon`, `AFireWeapon`, `ABaseProjectile`, `ABulletProjectile`, `APetSkillProjectile`).
- Unified hit resolution and effect cascade execution (`FCombatHitResolver`, `FWeaponEffectExecutor`, `FRootAttackRuntimeState`, `FCombatCascadeBudget`).
- World-budgeted persistent weapon damage areas (`UWeaponAreaSubsystem`, `AWeaponAreaActor`) and allied healing areas (`APetSkillHealingAreaActor`).
- Async dependency discovery and `FStreamableHandle` lifetime leasing for weapons and active skills (`FWeaponEffectAssetPreloader`, `FPetActiveSkillAssetPreloader`).

**Exclusions:**
- Enemy damage reception, elemental resistance math, status effect runtime ticks, and death rewards belong to [Enemies and Status Effects](./EnemiesAndStatusEffects.md).
- Pet stat aggregation, item inventory, synergy evaluation, and Downed state transitions belong to [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md).
- Target selection and skill-use opportunity decisions belong to [Pet AI and Commands](./PetAIAndCommands.md).
- Underlying actor pool storage and Niagara/Sound PrimaryAsset streaming belong to [Object Pooling and Effect Streaming](./PoolingAndEffects.md).

---

## 2. Structure and Entry Points

| Class / Struct | Role | Source Path |
|---|---|---|
| `UPetCombatComponent` (`UActorComponent`) | Per-Pet combat hub: transactional weapon equip (`PrepareWeapon`, `CommitPreparedWeapon`, `DiscardPreparedWeapon`, `UnequipWeapon`, `ShutdownCombat`), target eligibility separation (`EPetTargetEligibility`, `EvaluateCombatTargetEligibility`, `IsValidAttackTargetRef`), generation-fixed basic attack loop with single firing authority (`GrantNormalAttackAuthority`, `RevokeNormalAttackAuthority`, `HasNormalAttackAuthority`, `SetAttackTarget`, `StartAttack`, `ExecuteAttack`, `BuildAttackInfo`, `OnStatChanged`), and active skills (`InitializeActiveSkill`, `SetActiveSkillOverride`, `CanUseActiveSkill`, `TryUseActiveSkill`, `CompleteActiveSkillCast`, `CancelActiveSkill`, `ClearActiveSkillEffects`) | `Source/BornToEndure/Component/PetCombatComponent.h`, `Source/BornToEndure/Component/PetCombatComponent.cpp` |
| `FCombatHitResolver` / `FCombatHitRequest` | Synchronous hit dispatcher (`ResolveHit(Request, AttackSpec, State)`) | `Source/BornToEndure/Combat/CombatHitResolver.h`, `Source/BornToEndure/Combat/CombatHitResolver.cpp` |
| `FWeaponEffectExecutor` / `FAreaTickResult` | Pre-damage modifiers (`ApplyBeforeDamage`), post-hit procs (`HandleResolvedHit`, `MatchesHitTrigger`), explosions (`ExecuteExplosion`), area ticks (`ExecuteAreaTick`, `ExecuteSkillAreaHit`) | `Source/BornToEndure/Combat/WeaponEffectExecutor.h`, `Source/BornToEndure/Combat/WeaponEffectExecutor.cpp` |
| `FRootAttackRuntimeState` / `FWeaponProcKey` / `FWeaponCooldownState` | Per-root-attack deterministic `FRandomStream`, `PerAttack` proc cache, one-shot execution guard, shared `PerWeaponCooldown` table, owns `FCombatCascadeBudget` | `Source/BornToEndure/Combat/RootAttackRuntimeState.h`, `Source/BornToEndure/Combat/RootAttackRuntimeState.cpp` |
| `FCombatCascadeBudget` / `FCombatCascadeLimits` | Enforces recursion depth, derived spec count, hit request count, and area query target cap | `Source/BornToEndure/Combat/CombatCascadeBudget.h`, `Source/BornToEndure/Combat/CombatCascadeBudget.cpp` |
| `UWeaponAreaSubsystem` (`UWorldSubsystem`) | World-wide area slot reservation and pool lifecycle (`CanReserveArea`, `TryActivateArea`, `ReleaseArea`, `GetActiveAreas`) | `Source/BornToEndure/Subsystem/WeaponAreaSubsystem.h`, `Source/BornToEndure/Subsystem/WeaponAreaSubsystem.cpp` |
| `AWeaponAreaActor` (`AActor`, `IPoolable`, `NotBlueprintable`) | Pooled persistent damage zone (`InitializeArea`, `ProcessAttackTick`, `ResetArea`) | `Source/BornToEndure/Combat/WeaponAreaActor.h`, `Source/BornToEndure/Combat/WeaponAreaActor.cpp` |
| `APetSkillProjectile` (`ABaseProjectile`) | Skill-specific pooled projectile (`TryFireSkillProjectile`) | `Source/BornToEndure/Combat/PetSkillProjectile.h`, `Source/BornToEndure/Combat/PetSkillProjectile.cpp` |
| `APetSkillHealingAreaActor` (`AActor`) | Non-pooled healing field (`InitializeArea`, `ProcessHealTick`, `StopArea`) | `Source/BornToEndure/Combat/PetSkillHealingAreaActor.h`, `Source/BornToEndure/Combat/PetSkillHealingAreaActor.cpp` |
| `FWeaponEffectAssetPreloader` / `FWeaponEffectAssetLease` | Iterative async weapon + effect graph preloader and streamable lease (`Request`, `Cancel`) | `Source/BornToEndure/Combat/WeaponEffectAssetPreloader.h`, `Source/BornToEndure/Combat/WeaponEffectAssetPreloader.cpp` |
| `FPetActiveSkillAssetPreloader` / `FPetActiveSkillAssetLease` | Iterative async active-skill + projectile/effect graph preloader and lease (`Request`, `Cancel`) | `Source/BornToEndure/Combat/PetActiveSkillAssetPreloader.h`, `Source/BornToEndure/Combat/PetActiveSkillAssetPreloader.cpp` |
| `ABaseWeapon` / `AFireWeapon` / `ARifleWeapon` | Weapon actor base (`Abstract`), pooled-projectile fire weapon, and incomplete `ARifleWeapon` stub | `Source/BornToEndure/Item/Weapon/BaseWeapon.{h,cpp}`, `FireWeapon.{h,cpp}`, `RifleWeapon.{h,cpp}` |
| `ABaseProjectile` / `ABulletProjectile` | Pooled projectile base (`Abstract`, `IPoolable`) and thin concrete subclass | `Source/BornToEndure/Item/Projectile/BaseProjectile.{h,cpp}`, `BulletProjectile.{h,cpp}` |
| Combat/Effect/Skill Data | `FCombatDamageEvent` (`ClassID = 0x42544503`), `FCombatTargetRef`, `FCombatAttackSpec`, `FPetAttackInfo`, `FWeaponEffectBinding`, `UWeaponEffectDataAsset` subclasses, `UPetActiveSkillDataAsset` & 5 `FPetActiveSkillEffect` structs | `Source/BornToEndure/Data/CombatDamageEvent.{h,cpp}`, `CombatTypes.h`, `WeaponEffectTypes.h`, `WeaponEffectDataAsset.{h,cpp}`, `PetActiveSkillDataAsset.{h,cpp}`, `PetActiveSkillEffectTypes.h`, `PetWeaponActiveSkillEffectDataAsset.{h,cpp}` |

---

## 3. Execution and Data Flow

### 3.1 Basic Attack and Active Skill Execution

1. **Basic Attack (`UPetCombatComponent`):**
   - **Target eligibility & generation-fixed firing authority:** `EvaluateCombatTargetEligibility(TargetRef, World)` separates enemy eligibility (`Eligible`, `UnsupportedTarget`, `InvalidOrDestroyed`, `StaleGeneration`, `NotCombatReady`, `WrongWorld`, `CannotBeDamaged`) from range (`IsValidAttackTargetRef`). StateTree Pets acquire firing authority exclusively via `GrantNormalAttackAuthority(TargetRef, AuthorityToken)` and revoke it via `RevokeNormalAttackAuthority(ExpectedToken)`; legacy BehaviorTree Pets (`!UsesStateTreeExecutor()`) retain `SetAttackTarget(AActor*)` (capturing `FCombatTargetRef` at call time) and `ClearAttackTarget()`.
   - **Single firing authority gate:** `StartAttack`, `ExecuteAttack`, `OnAttack`, `CommitPreparedWeapon`, `CompleteActiveSkillCast`, `CancelActiveSkill`, and `OnStatChanged` all verify `HasNormalAttackAuthority()` and `IsValidAttackTargetRef(CurrentTargetRef)` before starting/refreshing `AttackTimerHandle` or spawning weapons. `GetCurrentTarget()` returns `nullptr` once `CurrentTargetRef.IsCurrent()` becomes false (blocking stale/reactivated pool generations). Revoking authority / `StopAttack()` blocks all new shots without altering already-in-flight `ABaseProjectile` lifetimes or pool returns.
   - `BuildAttackInfo()` creates an immutable snapshot (`FPetAttackInfo`):
     - Generates `RootAttackId`, `ProcAttackScopeId = RootAttackId`, `CascadeId`.
     - Captures Pet identity (`SourceActor`, `SourceController`, `SourcePetRowName`, `SourcePetInstanceId`), weapon `AttackElement`, `bGuaranteeEligibleHitEffects`, and assigns `DamageContext.Target = CurrentTargetRef` directly (never re-capturing `CurrentTarget` at fire time).
     - Copies `OnHitEffects` and `BeforeDamage`-filtered `EventEffects` from `EffectAssetLease->GetWeapon()`, allocates `FRootAttackRuntimeState` (binding `WeaponCooldownState`) **only when** `EffectAssetLease->GetWeapon()` has non-empty `OnHitEffects` or `BeforeDamageEffects`, and computes `DamageBeforeTargetModifiers = AttackPower * (bIsCritical ? CriticalDamage : 1.f) * (1.0f + ElementBonus)`. (A direct single-shot `OnAttack(TargetLocation)` entry also exists via `APetCompanionCharacter`.)
   - `AFireWeapon::OnAttack` requests a pooled `ABaseProjectile` from `UObjectPoolSubsystem`, sets transform/scale/owner/instigator, invokes `TryFireProjectile` (assigns `AttackInstanceId`, sets velocity, ignores source and source owner, arms `LifeSpanTimerHandle`, enables `QueryAndPhysics` collision, activates Niagara/Audio), and plays weapon attack VFX/SFX.
2. **Active Skill (`UPetCombatComponent`):**
   - `TryUseActiveSkill(Target)` validates `CanUseActiveSkill`, snapshots `FActiveSkillCast` (`FCombatAttackSpec` + `EffectiveActiveSkillLease`), sets `ActiveSkillReadyAt = Now + CooldownSeconds` (cooldown persists across synergy-driven skill overrides), stops basic attacks (`StopAttack()`), and either arms `ActiveSkillCastTimer` (`CastSeconds > 0`) or calls `CompleteActiveSkillCast` immediately.
   - `CompleteActiveSkillCast` re-validates Pet/world/target and dispatches on `Skill->Effects[0]`:
     - **`FPetSkillProjectileEffect`**: Registers `ProjectileClass` with `UObjectPoolSubsystem::InitializePoolForClass(Class, 1)`, pops `APetSkillProjectile`, fires via `TryFireSkillProjectile` with a fresh `FRootAttackRuntimeState`, returns on failure, then calls `Pool->RemovePoolActor(ProjectileClass)` (because `APetSkillProjectile` inherits `ABaseProjectile`, `UObjectPoolSubsystem` moves the class into `RetiringPoolClasses` so the in-flight projectile finishes and cleans up on return).
     - **`FPetSkillAreaDamageEffect`**: Sets `Origin = Area`, new `AttackInstanceId`, and calls `FWeaponEffectExecutor::ExecuteSkillAreaHit`.
     - **`FPetSkillHealingAreaEffect`**: Spawns `APetSkillHealingAreaActor` at capsule floor (stopping prior `ActiveHealingArea`), passing `CastState.AssetLease` directly; `ProcessHealTick` heals all alive allied Pets in `UPetManagerComponent::GetPetList()` within `RadiusCm` (only cast eligibility in `CanUseActiveSkill` checks `CurrentHealth < MaxHealth`).
     - **`FPetSkillSelfStatEffect`**: Appends `FTimedSkillEffect`, applies via `UPetStatComponent::ReplaceModifiersForSource`, and schedules `ExpireTimedSkillEffect` → `RemoveModifiersForSource`.
     - **`FPetSkillGuaranteedHitEffects`**: Appends `FTimedSkillEffect` (`bGuaranteesHitEffects = true`) for `DurationSeconds`; causes `RollBinding` to promote `0 < Chance < 1` to `1.f` for eligible `OnHitEffects`.

### 3.2 Hit Resolution and Weapon Effect Cascade

```mermaid
flowchart TD
    Impact["ABaseProjectile::OnProjectileHit\n(Guard active & !bImpactHandled;\nmove Spec/State/Lease to stack)"] --> Resolve["FCombatHitResolver::ResolveHit"]
    SkillArea["UPetCombatComponent::CompleteActiveSkillCast\n-> FWeaponEffectExecutor::ExecuteSkillAreaHit"] --> Resolve
    AreaTick["AWeaponAreaActor::ProcessAttackTick\n-> FWeaponEffectExecutor::ExecuteAreaTick\n(New independent CascadeId per tick)"] --> Resolve

    Resolve --> PreGuard{"Enemy valid, BaseDamage > 0,\nCanAcceptCombatHit (AttackId dedupe),\nCascadeBudget.TryConsumeHitRequest?"}
    PreGuard -- No --> Reject["Return unaccepted FCombatHitResult"]
    PreGuard -- Yes --> ReadyPre{"bRuntimeReady\n(State != nullptr)?"}
    ReadyPre -- Yes --> BeforeDmg["FWeaponEffectExecutor::ApplyBeforeDamage\n(UWeaponDamageModifierEffectDataAsset)"]
    ReadyPre -- No --> TakeDmg
    BeforeDmg --> TakeDmg["Enemy->TakeDamage(Damage, FCombatDamageEvent)\n(See EnemiesAndStatusEffects.md)"]
    TakeDmg --> PostCheck{"bAcceptedHit && bRuntimeReady &&\nOrigin != DamageOverTime?"}
    PostCheck -- No --> ReturnRes["Return FCombatHitResult"]
    PostCheck -- Yes --> OnHit["FWeaponEffectExecutor::HandleResolvedHit\n(MatchesHitTrigger: OnHitConfirmed /\nOnDamageApplied / OnKill)"]

    OnHit --> StatusEff["UStatusWeaponEffectDataAsset\n(Requires Hit.Target.IsCurrent())\n-> Enemy->TryApplyWeaponStatus"]
    OnHit --> ExplEff["UExplosionWeaponEffectDataAsset\n(TryBeginDerivedSpec(Depth+1),\nSphere ECC_GameTraceChannel3,\nOptional ECC_WorldStatic LOS)"]
    ExplEff -->|"Derived EffectChild (Depth + 1)\n-> post-ResolveHit 2D LaunchCharacter\nif AppliedDamage > 0 && !bKilled"| Resolve
    OnHit --> AreaEff["UAreaWeaponEffectDataAsset\n(Floor trace +10..-500cm,\nCanReserveArea -> TryActivateArea)"]
    AreaEff -.->|"Async FTimerManager ticks"| AreaTick
```

- **Attack lineage & duplicate-hit prevention (`AttackId`):** Each root shot/cast creates a `RootAttackId`, each projectile/area instance creates an `AttackInstanceId`, and each target hit mints a distinct `FCombatHitRequest::AttackId = FGuid::NewGuid()` (`BaseProjectile.cpp`, `WeaponEffectExecutor.cpp`). `FCombatHitResolver::ResolveHit` checks `Enemy->CanAcceptCombatHit(Target, AttackId)`, and `ABaseEnemyCharacter::TakeDamage` rejects duplicate or reentrant hits (`bDamageInProgress`, `!Target.IsCurrent()`, or `AppliedAttackIds.Contains(AttackId)`) before recording `AttackId` per `ActivationGeneration`.
- **Target ordering & determinism:** `CollectAreaTargets` (`ECC_GameTraceChannel3` sphere overlap) deduplicates enemies and sorts deterministically by `DistSquared`, then case-sensitive `ActorPath`. Callers (`ExecuteExplosion`, `ExecuteSkillAreaHit`, `ExecuteAreaTick`) stop once *accepted* hits reach `MaxTargetsPerAreaQuery = 64` (rejected or LOS-blocked candidates do not consume the cap).
- **Explosion recursion & area isolation:** Explosions spawn derived `EffectChild` specs at `EffectDepth + 1` sharing `RootAttackId` and `CascadeId` (bounded by `FCombatCascadeBudget`) and apply 2D horizontal `LaunchCharacter` sequentially after each target's `ResolveHit` returns (`AppliedDamage > 0 && !bKilled && IsCurrent()`). Persistent `AWeaponAreaActor` ticks run asynchronously via `FTimerManager` at `EffectDepth = 1` with `Origin = AreaTick`, clear `BeforeDamageEffects`, and start a **new independent** `CascadeId` and `FRootAttackRuntimeState` per tick (skipping missed ticks without burst replay).

### 3.3 Async Asset Preloading and Lease Ownership

- **`FWeaponEffectAssetPreloader` & `FWeaponEffectAssetLease`:**
  - Invoked via `Request(WeaponPath, AdditionalPaths, OnComplete)` (game-thread checked; always completes asynchronously via `AsyncTask(ENamedThreads::GameThread)`).
  - **Caller retention & cancellation:** Both `AsyncTask` and `RequestAsyncLoad` capture only `TWeakPtr<FWeaponEffectAssetPreloader>`. Callers **must retain** the returned `TSharedPtr` (e.g., `UPetItemComponent`, `UPetManagerComponent`), or loading aborts silently without invoking `OnComplete`. `Cancel()` cancels only handles where `IsLoadingInProgress()` is true before resetting `LoadHandles`.
  - Iteratively discovers and async-loads (`bStartStalled = true` → `StartStalledHandle()`) `WeaponStaticMesh`, recursive `OnHitEffects` / `EventEffects`, `WeaponPrimaryAssetIds`, `ProjectileClass->AppendImpactEffectAssetIds`, `StatusDefinition`, Niagara/Sound assets, and `ActiveSkillOverride`, capped at `MaxPreparationPaths = 256`.
  - On validation success, hands all `FStreamableHandle`s to `TSharedPtr<const FWeaponEffectAssetLease>`, which flows from `ABaseWeapon` → `FPetAttackInfo` → stack local in `OnProjectileHit` → `FCombatHitRequest` → `AWeaponAreaActor` so weapon unequip/destruction never unloads assets still used by in-flight projectiles or active zones.
- **`FPetActiveSkillAssetPreloader` & `FPetActiveSkillAssetLease`:**
  - Discovers `UPetActiveSkillDataAsset` + effect Niagara/Sound + `APetSkillProjectile` subclass + recursive `OnHitEffects`.
  - **Self-retention & cancellation asymmetry:** Uses `TWeakPtr` on the initial `AsyncTask`, then switches to strong `FStreamableDelegate::CreateSP(AsShared(), ...)` in `LoadBatch` (self-retaining through `Lease->LoadHandles` until batch completion or explicit `Cancel()`, which unconditionally calls `CancelHandle()` on all handles). Unlike `FWeaponEffectAssetPreloader::OnBatchLoaded`, `FPetActiveSkillAssetPreloader::OnBatchLoaded` does not verify that optional Niagara/Sound soft assets resolved.
  - Stored in `UPetCombatComponent::EffectiveActiveSkillLease` (guarded by `ActiveSkillLoadGeneration`, cancelling prior requests on override change; falls back to `DefaultActiveSkill` if an override fails to load) and propagated through `FActiveSkillCast` → `FCombatAttackSpec` → `APetSkillProjectile`, explosions, and `AWeaponAreaActor` (and directly from `FActiveSkillCast::AssetLease` into `APetSkillHealingAreaActor`).

---

## 4. Contracts, Budgets, Lifecycle, and Observed Caveats

### Transactional Weapon Equip & Lifecycle
- `UPetCombatComponent::PrepareWeapon` spawns/initializes a candidate into `PreparedWeapon` without disrupting the active `DefaultWeaponClassTest`.
- `CommitPreparedWeapon` stops basic attacks, swaps active weapon, destroys the previous weapon, and restarts attack if a target is active. `DiscardPreparedWeapon` destroys only the candidate.
- `ShutdownCombat` is idempotent (`bShuttingDown`), clears timers/effects, unbinds FX delegates, and cleans up weapons.
- **Active skill cast termination & authority-gated resume (`UPetCombatComponent`):** `TryUseActiveSkillWithGeneration` returns the assigned `CastGeneration` and optional synchronous `FPetActiveSkillCastResult` (`CastSeconds <= 0`). `CompleteActiveSkillCastInternal` and `CancelActiveSkill` clear `ActiveSkillCast` and `ActiveSkillCastTimer` *before* broadcasting `OnActiveSkillCastEnded(Result)` (separating `bEffectSucceeded` from generic VFX spawning so `FPetSkillHealingAreaEffect` reports `Completed` when initialized), and call `StartAttack()` afterward only when `!bShuttingDown && bHasNormalAttackAuthority && !ActiveSkillCast.IsSet()` (preserving legacy BT Pets while preventing unrequested normal-attack restarts on StateTree Pets). `IsActiveSkillTargetEligibleIgnoringRange` and `HasActiveTimedEffectForSkill` expose read-only eligibility checks; `HealingArea` resolves `UPetManagerComponent` via `FollowTarget->FindComponentByClass<UPetManagerComponent>()`.
- `UWeaponAreaSubsystem::TryActivateArea` inserts the slot *before* calling `RequestPoolActor` (preventing reentrant over-allocation) and rolls back via `ReleaseArea` + `ReturnPoolActor` on failure. `Deinitialize` returns all active areas and removes the `AWeaponAreaActor` pool.

### Verified Constants & Budget Limits

| Constant / Limit | Value | Source |
|---|---|---|
| `FCombatCascadeLimits::MaxCascadeDepth` | `4` | `Combat/CombatCascadeBudget.h` |
| `FCombatCascadeLimits::MaxDerivedAttackSpecsPerCascade` | `32` | `Combat/CombatCascadeBudget.h` |
| `FCombatCascadeLimits::MaxHitRequestsPerCascade` | `128` *(blocks derived hits only; non-derived hits at `EffectDepth == 0` preserved)* | `Combat/CombatCascadeBudget.h`, `.cpp` |
| `FCombatCascadeLimits::MaxTargetsPerAreaQuery` | `64` | `Combat/CombatCascadeBudget.h` |
| `UWeaponAreaSubsystem::MaxActiveAreaActorsWorld` | `48` | `Subsystem/WeaponAreaSubsystem.h` |
| `UAreaWeaponEffectDataAsset::MaxActivePerSourceAndEffect` | `3` (defaults: Duration `30.f`s, TickInterval `1.f`s) | `Data/WeaponEffectDataAsset.h` |
| `MaxPreparationPaths` (weapon preloader) | `256` | `Combat/WeaponEffectAssetPreloader.cpp` |
| Area floor line trace | `+10cm` to `-500cm` (`ECC_WorldStatic`, `!bStartPenetrating && ImpactNormal.Z > 0`) | `Combat/WeaponEffectExecutor.cpp` |
| `AFireWeapon` projectile pool size | `20` | `Item/Weapon/FireWeapon.cpp` |
| `ABaseProjectile` defaults | `InitialSpeed`/`MaxSpeed = 3000.f`, `SphereRadius = 5.0f`, `HomingAccelerationMagnitude = 50000.f` | `Item/Projectile/BaseProjectile.cpp` |
| `APetSkillProjectile` defaults | Object `ECC_GameTraceChannel2`, blocks `ECC_GameTraceChannel3`/`WorldStatic`/`WorldDynamic`, lifespan `3.f`s | `Combat/PetSkillProjectile.cpp` |
| `FCombatDamageEvent::ClassID` | `0x42544503` | `Data/CombatDamageEvent.h` |

### Observed Implementation Caveats (Read-Only Facts)
- **Nested explosion/area effects silently skip:** `ExecuteExplosion` and `ExecuteAreaTick` do not populate `Request.ImpactPoint` or `Request.AssetLease` on child `FCombatHitRequest`s, so nested explosions/areas inside explosion/area `OnHitEffects` skip at runtime even though asset validation allows them.
- **Unbound `WeaponCooldownState` on skill/area paths:** `FPetSkillProjectileEffect`, `ExecuteSkillAreaHit`, and `ExecuteAreaTick` construct `FRootAttackRuntimeState` without `BindWeaponCooldownState`, causing `PerWeaponCooldown` bindings on those paths to always return `false`.
- **`AFireWeapon::OnAttack` ignores `ProjectileData.ProjectileCount`:** Always fires 1 projectile and directly writes `AttackProjectile->Owner = GetOwner()` instead of `SetOwner()`.
- **Legacy/dead weapon members:** `ARifleWeapon` is an incomplete stub (empty `OnAttack`, missing `OnInitalizeWeapon` override); `ABaseWeapon` hardcodes `WeaponType = EWeaponType::Fire`, leaves `SoundDelegate`/`NiagaraDelegate` unused, and in `EndPlay` calls `UnloadEffectAssets` when `!EffectAssetLease` for 4 IDs it did not preload.
- **Teardown & safety gaps:** `ABaseProjectile::EndPlay` calls `GetWorld()->GetTimerManager()` and `check(world)`/`check(EffectSubsystem)` without null checks; `AWeaponAreaActor::ProcessAttackTick` calls `Pool->ReturnPoolActor(this)` without checking `Pool`; `AWeaponAreaActor` does not increment `ActivationGeneration` on `DeactivateActor`/`EndPlay`; `FPetActiveSkillAssetPreloader` lacks `MaxPreparationPaths`, game-thread `check`, and `ProjectileClass` impact FX preloading; `EPetActiveSkillTarget::OwnerPlayer` is rejected by validation; `UPetWeaponActiveSkillEffectDataAsset` omits `BORNTOENDURE_API`.

---

## 5. Delegates and Events

Canonical 9-field contracts for all delegates and callback aliases owned by this system. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `UPetCombatComponent::FSpawnSoundAtLocation` / `SoundDelegate`
- **Identity and type:** Native single-cast delegate (class-scoped), type `UPetCombatComponent::FSpawnSoundAtLocation`, member `UPetCombatComponent::SoundDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetCombatComponent.h` (`DECLARE_DELEGATE_TwoParams`), owned by `UPetCombatComponent`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Legacy attack-sound hook forwarding to `UEffectSubsystem::SpawnSoundAtLocation`.
- **Emission/invocation:** None active (only call site `UPetCombatComponent::OnAttackSound` in `PetCombatComponent.cpp` is commented out).
- **Binding and receiver:** `UPetCombatComponent::BeginPlay` (`PetCombatComponent.cpp`) binds `UEffectSubsystem::SpawnSoundAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** Unbound via `SoundDelegate.Unbind()` in `UPetCombatComponent::ShutdownCombat`.
- **Downstream effect:** None at runtime (never executed).
- **Evidence/status:** Source-confirmed **bound but never invoked** (dead call site).

### `UPetCombatComponent::FSpawnNiagaraAtLocation` / `NiagaraDelegate`
- **Identity and type:** Native single-cast delegate (class-scoped), type `UPetCombatComponent::FSpawnNiagaraAtLocation`, member `UPetCombatComponent::NiagaraDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetCombatComponent.h` (`DECLARE_DELEGATE_TwoParams`), owned by `UPetCombatComponent`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Legacy attack-Niagara hook forwarding to `UEffectSubsystem::SpawnNiagaraAtLocation`.
- **Emission/invocation:** None active (only call site `UPetCombatComponent::OnAttackNiagara` is commented out).
- **Binding and receiver:** `UPetCombatComponent::BeginPlay` binds `UEffectSubsystem::SpawnNiagaraAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** Unbound via `NiagaraDelegate.Unbind()` in `UPetCombatComponent::ShutdownCombat`.
- **Downstream effect:** None at runtime (never executed).
- **Evidence/status:** Source-confirmed **bound but never invoked**.

### `FOnActiveSkillCastEnded` / `UPetCombatComponent::OnActiveSkillCastEnded`
- **Identity and type:** Native multicast delegate (global scope), type `FOnActiveSkillCastEnded`, member `UPetCombatComponent::OnActiveSkillCastEnded`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetCombatComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetCombatComponent`.
- **Exact signature:** `void(const FPetActiveSkillCastResult&)`
- **Purpose:** Notifies subscribers exactly once per cast generation after shared cast cleanup (`ActiveSkillCast.Reset()`, `ClearTimer(ActiveSkillCastTimer)`) with `CastGeneration`, `SkillId`, `EPetActiveSkillCastEndReason` (`Completed`, `EffectFailed`, `TargetLost`, `Cancelled`, `InvalidState`), and `bWasSynchronous`.
- **Emission/invocation:** `UPetCombatComponent::FinalizeActiveSkillCastEnd` (`PetCombatComponent.cpp`), called from `CompleteActiveSkillCastInternal` (0s sync and delayed timer completion) and `CancelActiveSkill`.
- **Binding and receiver:** `APetCompanionAIController::BindCombatDelegates` binds `APetCompanionAIController::HandleActiveSkillCastEnded` via `AddUObject` (also subscribed by P06 tests).
- **Unbinding and lifetime:** Explicitly removed in `APetCompanionAIController::UnbindCombatDelegates` from `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`.
- **Downstream effect:** Reconciles 0s synchronous and delayed cast completion exactly once in `APetCompanionAIController::FinalizeTrackedSkillCast`, finalizing manual commands (`APetCompanionCharacter::FinishActiveSkillCommand`) or resuming autonomous behavior/D08 combat targets.
- **Evidence/status:** Source-confirmed and verified in P06 Automation & PIE tests (2026-12-07 KST).

### `FOnEffectiveActiveSkillChanged` / `UPetCombatComponent::OnEffectiveActiveSkillChanged`
- **Identity and type:** Native multicast delegate (global scope), type `FOnEffectiveActiveSkillChanged`, member `UPetCombatComponent::OnEffectiveActiveSkillChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetCombatComponent.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `UPetCombatComponent`.
- **Exact signature:** `void(const UPetActiveSkillDataAsset*, uint32)`
- **Purpose:** Notifies subscribers when `EffectiveActiveSkill` is cleared, replaced after async preload completion, or fails to load (paired with `ActiveSkillLoadGeneration`).
- **Emission/invocation:** `UPetCombatComponent::RefreshActiveSkillLoad` (`PetCombatComponent.cpp`), guarded by `!bShuttingDown` and matching `ActiveSkillLoadGeneration`.
- **Binding and receiver:** `APetCompanionAIController::BindCombatDelegates` binds `APetCompanionAIController::HandleEffectiveActiveSkillChanged` via `AddUObject`.
- **Unbinding and lifetime:** Explicitly removed in `APetCompanionAIController::UnbindCombatDelegates` from `StopForDowned`, `OnUnPossess`, `EndPlay`, and `StopActiveBrain`.
- **Downstream effect:** Triggers `APetCompanionAIController::EvaluateAutonomousBehavior` to invalidate stale pre-cast `ActiveSkill` approaches (`SkillUnavailable`) or reevaluate autonomous `AutoSkill`.
- **Evidence/status:** Source-confirmed and verified in P06 Automation & PIE tests (2026-12-07 KST).

### `::FSpawnSoundAtLocation` / `ABaseWeapon::SoundDelegate`
- **Identity and type:** Native single-cast delegate (global scope; note name collision with `UPetCombatComponent::FSpawnSoundAtLocation`), type `FSpawnSoundAtLocation`, member `ABaseWeapon::SoundDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Item/Weapon/BaseWeapon.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseWeapon`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Intended *(inferred)* to trigger weapon sound effects via `UEffectSubsystem`, superseded by direct `EffectSubsystem` calls in `OnSpawnSoundAndNiagara` / `OnAttackSoundAndNiagara`.
- **Emission/invocation:** None confirmed.
- **Binding and receiver:** `ABaseWeapon::BeginPlay` (`Source/BornToEndure/Item/Weapon/BaseWeapon.cpp`) binds `UEffectSubsystem::SpawnSoundAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `EndPlay`.
- **Downstream effect:** None at runtime.
- **Evidence/status:** Source-confirmed **bound but never invoked**.

### `::FSpawnNiagaraAtLocation` / `ABaseWeapon::NiagaraDelegate`
- **Identity and type:** Native single-cast delegate (global scope), type `FSpawnNiagaraAtLocation`, member `ABaseWeapon::NiagaraDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Item/Weapon/BaseWeapon.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseWeapon`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Intended *(inferred)* to trigger weapon Niagara effects via `UEffectSubsystem`, superseded by direct calls.
- **Emission/invocation:** None confirmed.
- **Binding and receiver:** `ABaseWeapon::BeginPlay` (`BaseWeapon.cpp`) binds `UEffectSubsystem::SpawnNiagaraAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `EndPlay`.
- **Downstream effect:** None at runtime.
- **Evidence/status:** Source-confirmed **bound but never invoked**.

### `FOnProjectileHitSound` / `ABaseProjectile::OnProjectileHitSound`
- **Identity and type:** Native single-cast delegate, type `FOnProjectileHitSound`, member `ABaseProjectile::OnProjectileHitSound`.
- **Declaration and owner:** `Source/BornToEndure/Item/Projectile/BaseProjectile.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseProjectile`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Plays projectile impact sound via `UEffectSubsystem` after resolving hit.
- **Emission/invocation:** `ABaseProjectile::OnProjectileHit` (`Source/BornToEndure/Item/Projectile/BaseProjectile.cpp`), on any blocking hit (including non-enemy impacts where `ResolveHit` is skipped) if projectile generation still matches and `HitSoundId.IsValid()`.
- **Binding and receiver:** `ABaseProjectile::BeginPlay` (`BaseProjectile.cpp`) binds `UEffectSubsystem::SpawnSoundAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `DeactivateActor_Implementation` or `EndPlay`; relies on `BindUObject` weak UObject pointer.
- **Downstream effect:** Invokes `UEffectSubsystem::SpawnSoundAtLocation(HitSoundId.PrimaryAssetName, ImpactLocation)`. See [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- **Evidence/status:** Source-confirmed.

### `FOnProjectileHitNiagara` / `ABaseProjectile::OnProjectileHitNiagara`
- **Identity and type:** Native single-cast delegate, type `FOnProjectileHitNiagara`, member `ABaseProjectile::OnProjectileHitNiagara`.
- **Declaration and owner:** `Source/BornToEndure/Item/Projectile/BaseProjectile.h` (`DECLARE_DELEGATE_TwoParams`), owned by `ABaseProjectile`.
- **Exact signature:** `void(FName, FVector)`
- **Purpose:** Plays projectile impact Niagara VFX via `UEffectSubsystem`.
- **Emission/invocation:** `ABaseProjectile::OnProjectileHit` (`BaseProjectile.cpp`), immediately after `OnProjectileHitSound`.
- **Binding and receiver:** `ABaseProjectile::BeginPlay` (`BaseProjectile.cpp`) binds `UEffectSubsystem::SpawnNiagaraAtLocation` via `BindUObject`.
- **Unbinding and lifetime:** **No explicit unbinding** in `DeactivateActor_Implementation` or `EndPlay`.
- **Downstream effect:** Invokes `UEffectSubsystem::SpawnNiagaraAtLocation(HitNiagaraId.PrimaryAssetName, ImpactLocation)`. See [Object Pooling and Effect Streaming](./PoolingAndEffects.md).
- **Evidence/status:** Source-confirmed.

### `FOnWeaponAssetsPrepared` (`TFunction` Callback Alias)
- **Identity and type:** C++ `TFunction` callback type alias `FOnWeaponAssetsPrepared`, stored in `FWeaponEffectAssetPreloader::Completion`.
- **Declaration and owner:** `Source/BornToEndure/Combat/WeaponEffectAssetPreloader.h`, owned by `FWeaponEffectAssetPreloader`.
- **Exact signature:** `void(TSharedPtr<const FWeaponEffectAssetLease>, FString)` *(lease on success, error message on failure)*.
- **Purpose:** Asynchronously delivers the validated weapon asset lease (or error reason) once recursive weapon/effect/FX preloading finishes.
- **Emission/invocation:** `FWeaponEffectAssetPreloader::ValidateAndFinish` / failure paths (`WeaponEffectAssetPreloader.cpp`), moved onto stack before invocation.
- **Binding and receiver:** Passed into `FWeaponEffectAssetPreloader::Request(...)` by `UPetItemComponent::RequestWeaponPreparation` (see [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md)) and `UPetManagerComponent::RequestSpawnAndAddPet` (for starter weapon preloading).
- **Unbinding and lifetime:** Moved and cleared on completion or `Cancel()`. Preloader guards async batches with `TWeakPtr<FWeaponEffectAssetPreloader>`.
- **Downstream effect:** Marks prepared weapon ready for `TryGivePreparedWeaponToPet` / `CommitPreparedWeapon`, or completes async Pet spawn.
- **Evidence/status:** Source-confirmed.

### `FOnPetActiveSkillPrepared` (`TFunction` Callback Alias)
- **Identity and type:** C++ `TFunction` callback type alias `FOnPetActiveSkillPrepared`, stored in `FPetActiveSkillAssetPreloader::Completion`.
- **Declaration and owner:** `Source/BornToEndure/Combat/PetActiveSkillAssetPreloader.h`, owned by `FPetActiveSkillAssetPreloader`.
- **Exact signature:** `void(TSharedPtr<const FPetActiveSkillAssetLease>, FString)`
- **Purpose:** Asynchronously delivers the validated active-skill asset lease (or error reason) to `UPetCombatComponent`.
- **Emission/invocation:** `FPetActiveSkillAssetPreloader::Finish` (`PetActiveSkillAssetPreloader.cpp`), moved onto stack before invocation.
- **Binding and receiver:** Passed into `FPetActiveSkillAssetPreloader::Request(...)` by `UPetCombatComponent::RefreshActiveSkillLoad` (`PetCombatComponent.cpp`) using a weak `TWeakObjectPtr<UPetCombatComponent>` lambda guarded by `ActiveSkillLoadGeneration`.
- **Unbinding and lifetime:** Cleared on completion or `Cancel()` (which calls `Handle->CancelHandle()`). Internal `FStreamableDelegate::CreateSP(AsShared(), ...)` retains the preloader until completion or cancellation.
- **Downstream effect:** Installs `EffectiveActiveSkillLease` or falls back to `DefaultActiveSkill`.
- **Evidence/status:** Source-confirmed.

### Engine Delegate Usages in This System
- `ABaseProjectile::SphereComp->OnComponentHit`: Bound via `AddDynamic` to `ABaseProjectile::OnProjectileHit` in `BeginPlay`; **never unbound**.
- `ABaseProjectile::TimerDelegate` (`FTimerDelegate`): Bound via `BindUObject(..., &ABaseProjectile::ReturnToPool, FireGeneration)` in `TryFireProjectile`; unbound in `DeactivateActor_Implementation` and `EndPlay`.
- Ephemeral `FTimerDelegate::CreateUObject`: Used by `UPetCombatComponent` (`CompleteActiveSkillCast`, `ExpireTimedSkillEffect`) and `AWeaponAreaActor` (`ProcessAttackTick`), cleared via `ClearTimer` on cancellation/reset/teardown.
- Ephemeral `FStreamableDelegate`: Used by `FWeaponEffectAssetPreloader::LoadNextBatch` (`CreateLambda` + `TWeakPtr`) and `FPetActiveSkillAssetPreloader::LoadBatch` (`CreateSP(AsShared(), ...)`).

---

## 6. Validation and Limitations

- **Automated tests:** `PetDamageTests.cpp`, `WeaponEffectTests.cpp`, `PetActiveSkillTests.cpp`, and `WeaponEquipTestFixture.h` test hit resolution, cascade budgets, explosions, ground areas, active skill casting/cooldowns/overrides, and preloader lease lifetimes. See [Testing and Debugging](../Reference/TestingAndDebugging.md). **Not executed in this documentation pass.**
- **Unverified (UE-MCP unavailable during the original inspection):** Blueprint weapon/projectile collision channels, socket transforms, and DataAsset tuning values (`DA_Weapon_*`, `DA_WeaponEffect_*`, `DA_Skill_*`).
