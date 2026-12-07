# Object Pooling and Effect Streaming

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`). Asset contents under `/Game/Data/Sounds` and `/Game/Data/Niagara` are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system provides two world-scoped runtime infrastructure subsystems that decouple frequent actor spawning and VFX/SFX playback from per-use allocation and blocking synchronous asset loads:

- **`UObjectPoolSubsystem`**: Shared per-`UClass` actor pooling with reference-counted pool ownership and deferred retirement for in-flight projectiles.
- **`UEffectSubsystem`**: Reference-counted `UAssetManager` preloading/unloading and on-demand async streaming for `USoundDataAsset` and `UNiagaraDataAsset`.

**Exclusions:**
- Active weapon-area slot budgeting (`MaxActiveAreaActorsWorld = 48`) is owned by `UWeaponAreaSubsystem`, which delegates actual `AWeaponAreaActor` allocation to `UObjectPoolSubsystem`. See [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).
- Weapon effect and active skill soft-asset preloading leases (`FWeaponEffectAssetPreloader`, `FPetActiveSkillAssetPreloader`) bypass `UEffectSubsystem` and manage their own `FStreamableHandle` leases. See [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).

---

## 2. Structure and Entry Points

| Class / Interface | Role | Source Path |
|---|---|---|
| `UObjectPoolSubsystem` (`UWorldSubsystem`) | Manages class-keyed actor pools, `UsePoolCount` reference counts, and `RetiringPoolClasses` deferred cleanup | `Source/BornToEndure/Subsystem/ObjectPoolSubsystem.h`, `Source/BornToEndure/Subsystem/ObjectPoolSubsystem.cpp` |
| `IPoolable` (`UInterface`) | Blueprint-native contract (`ActivateActor`, `DeactivateActor`) required by pooled actors | `Source/BornToEndure/Interface/Poolable.h`, `Source/BornToEndure/Interface/Poolable.cpp` |
| `UEffectSubsystem` (`UWorldSubsystem`) | Reference-counted `PrimaryAssetId` preloading/unloading and location-based Sound/Niagara spawning | `Source/BornToEndure/Subsystem/EffectSubsystem.h`, `Source/BornToEndure/Subsystem/EffectSubsystem.cpp` |
| `ANiagaraEffect` (`AActor`, `IPoolable`) | Stub/legacy poolable Niagara actor (empty `ActivateActor`/`DeactivateActor`, commented-out `OnSystemFinished` hook) | `Source/BornToEndure/Item/Niagara/NiagaraEffect.h`, `Source/BornToEndure/Item/Niagara/NiagaraEffect.cpp` |
| `USoundDataAsset` / `UNiagaraDataAsset` | `UPrimaryDataAsset` wrappers for sound and Niagara assets | `Source/BornToEndure/Data/SoundDataAsset.h`, `Source/BornToEndure/Data/NiagaraDataAsset.h` |

### Verified Pooled Actor Implementations

Actors implementing `IPoolable` and managed through `UObjectPoolSubsystem`:
1. `ABaseEnemyCharacter` (`Source/BornToEndure/Character/Enemy/BaseEnemyCharacter.{h,cpp}`) — initialized by `AEnemySpawnDirector`, requested by `AEnemySpawner`.
2. `ABaseProjectile` / `ABulletProjectile` / `APetSkillProjectile` (`Source/BornToEndure/Item/Projectile/BaseProjectile.{h,cpp}`, `BulletProjectile.{h,cpp}`, `Source/BornToEndure/Combat/PetSkillProjectile.{h,cpp}`) — initialized/released by `AFireWeapon` (`ABaseProjectile`/`ABulletProjectile`) and `UPetCombatComponent` (`APetSkillProjectile`), returned on hit or lifetime expiry.
3. `AWeaponAreaActor` (`Source/BornToEndure/Combat/WeaponAreaActor.{h,cpp}`) — initialized/requested/returned by `UWeaponAreaSubsystem`.
4. `ANiagaraEffect` — implements `IPoolable` with empty overrides (not actively used by `UEffectSubsystem`, which uses Niagara's built-in `ENCPoolMethod::AutoRelease`).

---

## 3. Execution and Data Flow

### 3.1 `UObjectPoolSubsystem` Lifecycle and Reference-Counted Retirement

```mermaid
flowchart TD
    Init["InitializePoolForClass(Class, PoolSize)"] --> IncRef["Increment UsePoolCount[Class]\nRemove Class from RetiringPoolClasses"]
    IncRef --> Exists{"ActorPools.Contains(Class)?"}
    Exists -- Yes --> DoneInit["Reuse existing pool\n(PoolSize ignored)"]
    Exists -- No --> SpawnLoop["Spawn PoolSize actors\nCall IPoolable::Execute_DeactivateActor\nStore in ActorPools[Class]"]

    Req["RequestPoolActor(Class)"] --> Retiring{"Class null or in\nRetiringPoolClasses?"}
    Retiring -- Yes --> NullRet["Return nullptr"]
    Retiring -- No --> FindPool{"Pool exists?"}
    FindPool -- No --> NullRet
    FindPool -- Yes --> Scan["Find first valid actor\nwith IsHidden() == true"]
    Scan -- Found --> Act["Execute_ActivateActor\nReturn actor"]
    Scan -- Exhausted --> Grow["Spawn new actor (AlwaysSpawn)\nAppend to pool & PoolSizes++\nExecute_ActivateActor"]

    Ret["ReturnPoolActor(Actor)"] --> RetGuard{"Valid, not destroying,\nnot IsHidden()?"}
    RetGuard -- No --> NoOp["Ignore"]
    RetGuard -- Yes --> Deact["Execute_DeactivateActor"]
    Deact --> CheckRetire{"Class in RetiringPoolClasses?"}
    CheckRetire -- Yes --> Cleanup["CleanupReleasedPool(Class)\nDestroy hidden/invalid actors;\nremove pool when 0 remain"]

    Rem["RemovePoolActor(Class)"] --> DecRef["Decrement UsePoolCount[Class]"]
    DecRef --> Zero{"UsePoolCount == 0?"}
    Zero -- No --> Keep["Keep shared pool"]
    Zero -- Yes --> IsProj{"Class is child of\nABaseProjectile?"}
    IsProj -- Yes --> Retire["Add to RetiringPoolClasses\nCleanupReleasedPool(Class)"]
    IsProj -- No --> DestroyNow["Remove maps immediately\nDestroy all pooled actors"]
```

Key behavioral contracts:
- **Availability convention:** `UObjectPoolSubsystem` treats `Actor->IsHidden() == true` as inactive/available and `IsHidden() == false` as active (used by both `RequestPoolActor`, `ReturnPoolActor`, `CleanupReleasedPool`, and `GetPoolStats`). Every `IPoolable` implementation **must** hide the actor in `DeactivateActor` and unhide it in `ActivateActor`.
- **Dynamic pool growth:** If all pooled actors are currently active (`!IsHidden()`), `RequestPoolActor` spawns an additional actor with `ESpawnActorCollisionHandlingMethod::AlwaysSpawn`, appends it to `ActorPools[Class]`, increments `PoolSizes[Class]`, and activates it.
- **Projectile-safe retirement:** When the last owner calls `RemovePoolActor` on an `ABaseProjectile` subclass (`UsePoolCount` reaches `0`), the class enters `RetiringPoolClasses`. Subsequent `RequestPoolActor` calls return `nullptr`, idle hidden projectiles are destroyed immediately, and still-flying projectiles finish normally and are destroyed when they call `ReturnPoolActor`. If a new weapon/owner later calls `InitializePoolForClass` for that class before retirement completes, `RetiringPoolClasses.Remove(ClassKey)` cancels retirement and reuses the surviving pool.
- **Non-projectile immediate destruction:** For non-`ABaseProjectile` classes (e.g., enemies, area actors), reaching `UsePoolCount == 0` immediately removes the pool entries and calls `Destroy()` on all pooled actors.

### 3.2 `UEffectSubsystem` Preloading and Playback

- **Reference-counted preloading (`PreloadEffectAssets` / `UnloadEffectAssets`):**
  - Stored in `TMap<FPrimaryAssetId, FLoadedAsset> PreloadAsset`, where `FLoadedAsset` holds `TSharedPtr<FStreamableHandle> StreamableHandle` and `int32 Count`.
  - Repeated calls for the same `FPrimaryAssetId` increment `Count` without creating new handles.
  - `UnloadEffectAssets` decrements `Count`; when `Count <= 0`, it calls `StreamableHandle->ReleaseHandle()`, `UAssetManager::Get().UnloadPrimaryAsset(PrimaryAssetId)`, and removes the map entry.
  - Callers include `ABaseProjectile` (projectile hit SFX & VFX), `ABaseEnemyCharacter` (enemy hit SFX & VFX), `UPetCombatComponent`, and legacy `ABaseEnemy`. Note: `ABaseWeapon` does **not** call `PreloadEffectAssets` (weapon FX are preloaded via `FWeaponEffectAssetPreloader`, though `ABaseWeapon::EndPlay` still calls unmatched `UnloadEffectAssets` when `!EffectAssetLease`; see [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md#4-contracts-budgets-lifecycle-and-observed-caveats)).
- **Location playback (`SpawnSoundAtLocation` / `SpawnNiagaraAtLocation`):**
  - Constructs `FPrimaryAssetId("SoundDataAsset", SoundName)` or `FPrimaryAssetId("NiagaraDataAsset", NiagaraName)`.
  - Fast path: If `UAssetManager::Get().GetPrimaryAssetObject(AssetId)` is already loaded, plays immediately (`UGameplayStatics::PlaySoundAtLocation` or `UNiagaraFunctionLibrary::SpawnSystemAtLocation` with `bAutoDestroy=true`, `bAutoActivate=true`, `ENCPoolMethod::AutoRelease`, `bPreCullCheck=true`).
  - Async fallback: Calls `AssetManager.LoadPrimaryAsset(AssetId)` and binds `FStreamableDelegate::CreateUObject(this, &UEffectSubsystem::OnSoundLoaded / OnNiagaraLoaded, AssetId, Location)` to play upon completion.

---

## 4. Contracts, Ownership, and Dependencies

- **World lifetime & `UEffectSubsystem` teardown gap:** Both `UObjectPoolSubsystem` and `UEffectSubsystem` are `UWorldSubsystem` instances, so their containers are per-`UWorld`. However, `UEffectSubsystem` does **not** override `Deinitialize()` and does **not** track or cancel pending async fallback loads: any entries remaining in `PreloadAsset` at world teardown do not call `UAssetManager::UnloadPrimaryAsset`, and on-demand fallback loads (`LoadPrimaryAsset` with default `bManageActiveHandle = true`) remain retained in the engine-global `UAssetManager` indefinitely.
- **C++ `IPoolable` & spawn collision constraints:** `UObjectPoolSubsystem::InitializePoolForClass` and `RequestPoolActor` use C++ `Cast<IPoolable>` (rejecting Blueprint-only `IPoolable` implementations, unlike `ReturnPoolActor`'s `ImplementsInterface`), and `InitializePoolForClass` spawns at `ZeroVector` with default collision handling (unlike pool growth, which uses `AlwaysSpawn`).
- **GC note (observed static behavior):** `UObjectPoolSubsystem::ActorPools` (`TMap<TSubclassOf<AActor>, TArray<AActor*>>`), `PoolSizes`, and `UsePoolCount` are not marked `UPROPERTY()`, while `RetiringPoolClasses` is `UPROPERTY(Transient)`. Pooled actors remain alive because they are spawned in the `UWorld`'s level actor list, and `IsValid()` checks guard most access paths.
- **Sound metadata note (observed static behavior):** `USoundDataAsset` exposes `VolumeMultiplier`, `PitchMultiplier`, `LowPassFilterFrequency`, `AttenuationSettings`, `ConcurrencySettings`, `Priority`, and `SoundClass`, but `UEffectSubsystem::SpawnSoundAtLocation` and `OnSoundLoaded` currently pass only `LoadedData->Sound` and `Location` to `UGameplayStatics::PlaySoundAtLocation`.
- **Debug & stats integration:** `UDebugImGuiComponent` inspects `UObjectPoolSubsystem::GetActorPools()` directly and `UEffectSubsystem::GetPreloadAssetCounts()`, intentionally avoiding `UObjectPoolSubsystem::GetPoolStats()` because `GetPoolStats()` counts null/invalid array entries as active (`AFireWeapon` and `AEnemySpawner` are the actual callers of `GetPoolStats()`). See [Testing and Debugging](../Reference/TestingAndDebugging.md).

---

## 5. Delegates and Events

`UObjectPoolSubsystem` and `UEffectSubsystem` declare **no project-defined delegates**. They interact with engine/other delegates as follows (reconciled in [Delegate Index](../Reference/DelegateIndex.md)):

### Engine Delegate Usages Owned by This System

1. **`FStreamableHandle::BindCompleteDelegate` (`FStreamableDelegate`) — Sound Async Load**
   - **Location:** `Source/BornToEndure/Subsystem/EffectSubsystem.cpp` (`UEffectSubsystem::SpawnSoundAtLocation`)
   - **Binding:** `FStreamableDelegate::CreateUObject(this, &UEffectSubsystem::OnSoundLoaded, AssetId, SoundSpawnLocation)`
   - **Lifecycle / Unbinding:** One-shot completion callback kept alive by the engine-global `UAssetManager` active handle (`LoadPrimaryAsset` defaults to `bManageActiveHandle = true`; the local `TSharedPtr<FStreamableHandle>` is destroyed on return). `CreateUObject` safely skips execution if `UEffectSubsystem` is garbage-collected, but the handle is never stored in `PreloadAsset`, cannot be cancelled on world teardown, and is never unloaded via `UnloadPrimaryAsset` (note also that calling `BindCompleteDelegate` after `LoadPrimaryAsset` returns does not fire if `AssetManager` returns null or an already-completed handle).

2. **`FStreamableHandle::BindCompleteDelegate` (`FStreamableDelegate`) — Niagara Async Load**
   - **Location:** `Source/BornToEndure/Subsystem/EffectSubsystem.cpp` (`UEffectSubsystem::SpawnNiagaraAtLocation`)
   - **Binding:** `FStreamableDelegate::CreateUObject(this, &UEffectSubsystem::OnNiagaraLoaded, AssetId, NiagaraSpawnLocation)`
   - **Lifecycle / Unbinding:** Same one-shot `CreateUObject` lifetime semantics as above.

3. **Commented-Out Engine Binding (`UNiagaraComponent::OnSystemFinished`)**
   - **Location:** `Source/BornToEndure/Item/Niagara/NiagaraEffect.cpp` (`ANiagaraEffect::BeginPlay`, lines 18–27)
   - **Status:** Commented out / inactive (`//NiagaraComp->OnSystemFinished.AddDynamic(ObjectPool, &UObjectPoolSubsystem::ReturnPoolActor);`).

4. **Subscriber Role on External Project Delegates**
   - `UEffectSubsystem::SpawnSoundAtLocation` and `SpawnNiagaraAtLocation` are bound as receivers to:
     - `ABaseEnemyCharacter::OnEnemyHitSound` / `OnEnemyHitNiagara` — see [Enemies and Status Effects](./EnemiesAndStatusEffects.md#5-delegates-and-events)
     - `ABaseProjectile::OnProjectileHitSound` / `OnProjectileHitNiagara` — see [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md#5-delegates-and-events)
     - `ABaseWeapon::SoundDelegate` / `NiagaraDelegate` — see [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md#5-delegates-and-events)
     - `UPetCombatComponent::SoundDelegate` / `NiagaraDelegate` — see [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md#5-delegates-and-events)

---

## 6. Validation and Limitations

- **Automated tests referencing pooling:** `PetLifecycleTests.cpp`, `PetDamageTests.cpp`, `PetHealthTests.cpp`, `PetItemStatTests.cpp`, `PetStatusEffectTests.cpp`, `WeaponEffectTests.cpp`, and `PetStateTreeExecutionTests.cpp` exercise `UObjectPoolSubsystem` (including shared pool ref-counting and projectile retirement) inside test worlds. **Not executed in this documentation pass.**
- **Runtime checks unverified:** Actual Niagara `ENCPoolMethod::AutoRelease` memory behavior, AssetManager async load latency on fallback paths, and `Content/Data/Sounds` / `Content/Data/Niagara` asset integrity require Editor/PIE verification.
