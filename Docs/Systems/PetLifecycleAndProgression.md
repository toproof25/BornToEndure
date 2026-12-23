# Pet Lifecycle, Stats, Items, and Synergies

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (`HEAD` `80d08a6`, including uncommitted 4-slot reservation, async spawn, and command state integration on `UPetManagerComponent` and `APetCompanionCharacter`). `DT_Pet`, `DA_Pet_*`, `DA_Synergy_*`, and `BP_PetCompanionCharacter*` asset defaults are **unverified (UE-MCP unavailable during the original inspection)**.

## 1. Purpose and Boundaries

This system owns the player's active Pet roster (up to 4 fixed slots), synchronous and asynchronous Pet spawning/preloading, data-driven readiness gating, Pet stat calculation and caching, single-weapon plus multi-stat-item inventory transactions, tag-based synergy evaluation, active-skill override arbitration, and Pet health/Downed lifecycle.

**Responsibilities:**
- 4-slot Pet roster ownership, slot reservation, sync/async spawn, removal, and item delivery routing (`UPetManagerComponent`).
- Per-Pet actor assembly, readiness gate, movement/stat delegate wiring, damage reception, healing, and Downed state transition (`APetCompanionCharacter`).
- Atomic stat modifier batching, precedence-ordered evaluation, caching, and deferred notifications (`UPetStatComponent`, `PetStatTypes.h`).
- Weapon preparation, single-weapon + multi-stat-item inventory mutations, AssetManager synergy discovery, tier conflict resolution, and active-skill override selection (`UPetItemComponent`).

**Exclusions:**
- Tactical command reduction (`ReducePetCommand` in `PetCommandPolicy.{h,cpp}`) and single-brain BT/StateTree execution belong to [Pet AI and Commands](./PetAIAndCommands.md).
- Weapon actor attack execution, projectile flight, hit resolution, weapon effects, and active skill casting belong to [Combat, Weapons, and Skills](./CombatWeaponsAndSkills.md).
- Status effect runtime timers (`UCombatStatusEffectComponent`) are documented canonically in [Enemies and Status Effects](./EnemiesAndStatusEffects.md) (shared component attached to both enemies and Pets).

---

## 2. Structure and Entry Points

| Class / Interface | Role | Source Path |
|---|---|---|
| `UPetManagerComponent` (`UActorComponent`) | Player-owned 4-slot Pet formation hub (`SpawnAndAddPet`, `RequestSpawnAndAddPet`, `RemovePet`, `TryGiveItemToPet`, `TryGivePreparedWeaponToPet`, `TryRemoveItemFromPet`, `SelectPetSlot`, `SelectAllPetSlots`, `DispatchSelected`, slot/selection/last-dispatch getters, `OnPetCommandSelectionChanged`, `OnPetCommandDispatched`) | `Source/BornToEndure/Component/PetManagerComponent.h`, `Source/BornToEndure/Component/PetManagerComponent.cpp` |
| `APetCompanionCharacter` (`ACharacter`) | Pet pawn owning `PetStatComp`, `PetItemComp`, `PetCombatComp`, `StatusEffectComp`, `DetectionSphere`; manages readiness (`TryInitializePet`, `SetFollowOwner`, `IsPetReady`), health/Downed (`TakeDamage`, `Heal`, `EnterDowned`), and command ingress (`ReceivePetCommand`) | `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h`, `Source/BornToEndure/Character/Pet/PetCompanionCharacter.cpp` |
| `UPetStatComponent` (`UActorComponent`) | Stat sheet + modifier list + cache (`InitializeBaseStats`, `InitializeHealthFromBase`, `ApplyModifierBatch`, `BroadcastStatChanges`, `ReplaceModifiersForSource`, `RemoveModifiersForSource`, `GetFinalStat`, `ApplyHealthDamage`, `ApplyHealthHealing`) | `Source/BornToEndure/Component/PetStatComponent.h`, `Source/BornToEndure/Component/PetStatComponent.cpp` |
| `PetStatTypes.h` | Core stat enums/structs (`EPetStatType`, `EPetLifeState`, `EStatModifierType`, `FStatModifier`, `FPetBaseStatSheet`) | `Source/BornToEndure/Stat/PetStatTypes.h` |
| `UPetItemComponent` (`UActorComponent`) | Single-weapon + multi-stat inventory, async weapon preparation (`RequestWeaponPreparation`, `CanCommitWeaponPreparation`, `TryCommitPreparedWeapon`, `CancelWeaponPreparation`), synergy loading/evaluation (`RebuildSynergyState`, `RefreshActiveSkillOverride`) | `Source/BornToEndure/Component/PetItemComponent.h`, `Source/BornToEndure/Component/PetItemComponent.cpp` |
| `IPetStatProviderInterface` / `IPetItemProviderInterface` | Read interfaces decoupling combat/UI consumers from concrete components | `Source/BornToEndure/Interface/PetStatProviderInterface.{h,cpp}`, `PetItemProviderInterface.{h,cpp}` |
| `UPetBaseDataAsset`, `UPetItemDataAsset` hierarchy, `UPetSynergyDataAsset` | PrimaryDataAssets defining Pet species, weapons, stat/projectile items, and synergy tiers | `Source/BornToEndure/Data/PetBaseDataAsset.{h,cpp}`, `PetItemDataAsset.{h,cpp}`, `PetStatItemDataAsset.{h,cpp}`, `PetWeaponItemDataAsset.{h,cpp}`, `PetFireWeaponItemDataAsset.{h,cpp}`, `PetProjectileItemDataAsset.{h,cpp}`, `PetSynergyDataAsset.{h,cpp}` |
| `UPetManager` (`UActorComponent`) | **Legacy empty stub** with zero external callers | `Source/BornToEndure/Component/PetManager.h`, `Source/BornToEndure/Component/PetManager.cpp` |

---

## 3. Execution and Data Flow

### 3.1 4-Slot Reservation, Sync/Async Spawn, and Readiness Gate

```mermaid
flowchart TD
    Req["RequestSpawnAndAddPet(Row, SoftPetData, OnComplete)"] --> Reserve["ReservePetSlot(RequestId)\nClaim lowest free slot in PetSlots[0..3]"]
    Reserve --> LoadDA["Stage 1: StreamableManager RequestAsyncLoad(PetData)\n(bStartStalled=true -> StartStalledHandle)"]
    LoadDA -->|"Success"| Preload["Stage 2: FWeaponEffectAssetPreloader::Request\n(StartWeaponID + PetMesh + SelectedAIAsset)"]
    LoadDA -->|"Failure"| FailEarly["ReleasePetSlot\nCompletion(RequestId, nullptr)"]
    Preload --> Complete["Stage 3: CompletePendingPetSpawn\nRevalidate world/controller/class/weapon/AI loaded"]
    Complete -->|"Failure"| FailEarly
    Complete -->|"Valid"| Spawn["SpawnPreparedPet\nSpawn APetCompanionCharacter (AI waits)"]
    Spawn --> InitPet["APetCompanionCharacter::TryInitializePet\nValidate mesh, selected AI, StartWeaponID\nBindComponentDelegates, Init BaseStats & Weapon\nCommit bPetReady=true, Init Health & ActiveSkill"]
    InitPet -->|"Failure"| FailInit["Destroy actor\nCaller calls ReleasePetSlot"]
    InitPet -->|"Success"| StartAI["Add to PetList, bind OnDestroyed\nSetFollowOwner -> AI->TryStartPetAI()"]
    StartAI -- Success --> CommitSlot["Commit PetSlots[Slot-1].PetId = InstanceId\nAuto-select first eligible slot\nBroadcast OnPetAdded(this)"]
    StartAI -- Failure --> Rollback["Unbind, remove from PetList,\nDestroy actor, ReleasePetSlot"]
```

- **Slot model (`PetSlots[4]`):** Each slot holds `{ FGuid RequestId; FGuid PetId; }`. A slot is free only when both GUIDs are invalid, preventing reentrant or concurrent spawns from double-booking a slot.
- **Sync vs Async starter weapon rule:** `SpawnAndAddPet` uses synchronous loading (`LoadSynchronous`) and calls `TryAddStarterWeapon`, which **rejects** weapons containing non-empty `OnHitEffects` or `EventEffects`. Weapons with weapon effects require `RequestSpawnAndAddPet` (which builds a `FWeaponEffectAssetLease` via `FWeaponEffectAssetPreloader`).
- **Idempotency & Readiness (`IsPetReady()`):** Requires `bPetReady && !bInitializing && !bEndingPlay && !IsActorBeingDestroyed() && FollowPawn.IsValid() && !FollowPawn->IsActorBeingDestroyed()`. Re-calling `TryInitializePet` on an already-ready Pet returns `true` iff `(RowName, Data, InstanceId)` match without duplicating starter items. If `CurrentHealth <= 0` after `InitializeHealthFromBase()`, `EnterDowned()` runs immediately while keeping registration valid.
- **Post-broadcast safety:** `SpawnPreparedPet` returns `NewPet` only if it remains valid and present in `PetList` after `OnPetAdded.Broadcast(this)`.

### 3.2 Stat Evaluation, Item Transactions, and Synergy Conflict Resolution

1. **Stat formula (`UPetStatComponent`):**
   - Evaluates `ActiveStatModifiers` (`FStatModifier{ StatType, ModType, Value, SourceId }`): if any `Override` modifier exists for a stat, the **last `Override` in `ActiveStatModifiers` wins**; otherwise `(BaseStats[Stat] + Sum(Additive)) * Product(1.0 + Multiplicative)`. Non-finite results become `0`; clamped `>= 0` (`CriticalRate` clamped `[0, 1]`).
   - Once `bHealthInitialized == true`, `CurrentHealth` is no longer recomputed from modifiers and is only clamped down to `GetFinalStat(MaxHealth)` during `ApplyModifierBatch` (increasing `MaxHealth` never heals).
   - **Atomic batching & deferred broadcast:** `ApplyModifierBatch` validates finiteness, enum bounds, unique valid `SourceId`s, and `!bStatMutationInProgress`. When `OrderedSynergySources` is provided, `ActiveStatModifiers.StableSort` places non-synergy item sources first (`Rank = -1`) and synergies in ascending rank (lowest priority first → **highest priority synergy lands last**, ensuring its `Override` dominates items and lower-priority synergies). Diffs are collected and emitted *only after* inventory and synergy states commit via `BroadcastStatChanges` (sorted by `EPetStatType`).
2. **Inventory transactions (`UPetItemComponent`):**
   - Stores one `TOptional<FPetItemInstance> EquippedWeaponItem` and multi-instance `TArray<FPetItemInstance> OwnedStatItems`, exposing a combined read-view `OwnedItems`.
   - **Async weapon preparation:** `RequestWeaponPreparation` manages a single-slot `TOptional<FPendingWeaponPreparation>` (a new request cancels any prior pending request). `CanCommitWeaponPreparation` re-checks Pet readiness, authority, `PetInstanceId`, world, weapon path, and valid `FWeaponEffectAssetLease`. `TryCommitPreparedWeapon` consumes the lease into `TryAddItemInternal`.
   - **Rollback:** `TryAddItemInternal` / `TryRemoveItem` run under `bItemMutationInProgress` and `!Stats->IsApplyingModifiers()`. If `ApplyModifierBatch` fails, `Combat->DiscardPreparedWeapon(Candidate)` cleans up with zero state change. Replacing an equipped weapon calls `Combat->CommitPreparedWeapon` and emits `OnItemRemoved(ReplacedId)`.
3. **Synergy evaluation (`RebuildSynergyState`):**
   - `BeginPlay` calls `LoadSynergyDataAsync()` (`UAssetManager::PreloadPrimaryAssets` for type `"PetSynergy"`, fenced by `SynergyLoadRevision`). `AcceptSynergyDefinitions` drops null/duplicate `FPrimaryAssetId`s, negative `TierThreshold`, empty/invalid `RequiredTagCounts`, invalid `StatBonuses`, or any modifier targeting `CurrentHealth`. If `bItemMutationInProgress`, defers via `SetTimerForNextTick` (`SynergyRebuildTimer`).
   - **Exact tag counting:** `BuildSynergyTagCounts` counts exact tags per item instance (no parent-tag matching) into `StatCounts` (`bIncludeWeapon = false`) and `EquippedCounts` (`bIncludeWeapon = true`, used when `Synergy->bCountEquippedWeapon` is true).
   - **Group conflict resolution:** Definitions without a valid `SynergyGroup` activate independently. Definitions sharing a valid `SynergyGroup` elect **at most one winner**: highest `TierThreshold` → highest `Priority` → lexicographically smallest `GetPrimaryAssetId().ToString()` (case-sensitive).
   - **Weapon `OnEquip` synergy bonus:** Evaluates `UPetWeaponActiveSkillEffectDataAsset::FireDamageBonus` under `WeaponItem->InstanceId`.
   - **Notification order:** Commits `ActiveSynergySources` / `ActiveSynergies` / inventory → `RefreshActiveSkillOverride()` → `Stats->BroadcastStatChanges` → `OnSynergyChanged(Def, false)` for all removed → `OnSynergyChanged(Def, true)` for all added.
4. **Active-skill override arbitration (`RefreshActiveSkillOverride`):**
   - Collects candidates from active synergies (matching optional `RequiredPetRowName` & `RequiredDefaultSkillId`) and equipped weapon `OnEquip` `UPetWeaponActiveSkillEffectDataAsset` (`Chance == 1.f`, `StatCounts` excluding weapon meets `RequiredTag`/`RequiredCount`, `RequiredSpecialty == Pet->GetSpecialtyElementTag()`).
   - Picks highest `ActiveSkillPriority`, tie-broken by lexicographically smallest `GetPathName()`, and forwards to `UPetCombatComponent::SetActiveSkillOverride`.

### 3.3 Pet Damage Reception and Downed Life State

- **`APetCompanionCharacter::TakeDamage`:** Uses shared admission plus the Pet's readiness, health-write and friendly-fire checks. `UPetStatComponent::CanWriteHealth` rejects damage before proc evaluation while stat callbacks are active. Full resistance is an accepted zero-loss result.
- **Optional Pet Presentation Cues (C03):** `UPetBaseDataAsset` exposes optional `HitNiagara`, `HitSound`, `DownedNiagara`, and `DownedSound` (`TSoftObjectPtr`). `APetCompanionCharacter::PreloadOptionalPresentationAssets()` queues non-null paths asynchronously during `TryInitializePet` (non-blocking, cancelled in `EndPlay`) and plays them in `CommitCombatHit` / `NotifyDowned` when `UEffectSubsystem::AreCombatCuesEnabled` is true.
- **Mitigation formula:** `DamageAmount * (1.0 - Clamp(ElementResistance, 0, 1)) * (100.0 / (100.0 + Defense))`.
- **`EnterDowned()` (idempotent on `LifeState == Downed`):**
  1. Commits `EPetLifeState::Downed`, invalidates the old combat generation and feeds `EPetCommandSignal::Downed` into `ReducePetCommand`. For a damaging hit this follows HP 0 and precedes all outward notification.
  2. Clears status effects (`StatusEffectComp->ClearAllEffects()`), cancels active skill and attack target (`PetCombatComp`), stops AI (`AI->StopForDowned()`), and disables movement (`MOVE_None`).
  3. **Preserves** `UPetManagerComponent` ownership, slot assignment, equipped weapon, stat items, and synergies (no automatic revival).
  4. Broadcasts `OnPetCommandResults` (if non-empty) and `OnPetLifeStateChanged(this, Downed)` (if `!bEndingPlay`).

---

## 4. Ownership, Teardown, and Reentrancy Contracts

- **`UPetManagerComponent::EndPlay`:** Sets `bEndingPlay = true`, clears slots/selection, moves `PendingPetSpawns` out before cancelling streamable handles and `FWeaponEffectAssetPreloader`s, unbinds `OnDestroyed`, and destroys owned Pets without broadcasting `OnPetRemoved`.
- **`UPetManagerComponent::RemovePet`:** Unbinds `OnDestroyed` and removes from `PetList` before calling `Destroy()`; if `Destroy()` fails, restores list membership and rebinds `OnDestroyed`.
- **`APetCompanionCharacter::EndPlay`:** Sets `bEndingPlay = true`, `bPetReady = false`, reduces `EPetCommandSignal::Removed`, clears status effects, unbinds `OnStatusChanged` and `OnStatChanged`, shuts down combat, unpossesses and destroys its AI controller, broadcasts final `OnPetCommandResults`, and clears `OnPetCommandResults`.
- **`UPetItemComponent::EndPlay`:** Cancels any `PendingWeaponPreparation` (scheduling its `(RequestId, false)` callback on the GameThread), increments `SynergyLoadRevision`, cancels `SynergyLoadHandle`, clears `SynergyRebuildTimer`, and clears active synergy stat sources silently via `ApplyModifierBatch(..., bEndPlayCleanup = true)`.
- **Legacy assets/classes (confirmed inactive in runtime flow):** `UPetManager` (empty component), `UPetStatItemDataAsset` (legacy apply/remove stubs superseded by `FStatItemDataRow`), and `UPetProjectileItemDataAsset` (legacy modifier asset).

---

## 5. Delegates and Events

Canonical 9-field contracts for all 12 delegates and 2 async `TFunction` callbacks owned by this system. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `UPetManagerComponent::FOnPetAdded` / `OnPetAdded`
- **Identity and type:** Native multicast delegate, `UPetManagerComponent::FOnPetAdded`, member `OnPetAdded`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetManagerComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetManagerComponent`.
- **Exact signature:** `void(UPetManagerComponent*)`
- **Purpose:** Notifies HUD and tests after a Pet is fully initialized, added to `PetList`, and committed to its fixed slot.
- **Emission/invocation:** `UPetManagerComponent::SpawnPreparedPet` (`PetManagerComponent.cpp`), after slot commit and initial auto-selection.
- **Binding and receiver:**
  - Runtime: `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::HandlePetAddAndRemove)`.
  - Tests: `PetLifecycleTests.cpp`, `PetCommandDispatchTests.cpp` (x2), `PetStateTreeExecutionTests.cpp` via `AddLambda`.
- **Unbinding and lifetime:** `UPlayerHUDWidget` has **no explicit unbinding** (`AddUObject` weak-guards UObject lifetime). `PetCommandDispatchTests.cpp` explicitly calls `Remove(Handle)`; isolated-world tests rely on world teardown.
- **Downstream effect:** Rebuilds `UPetSelectionWidget` Pet list in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed.

### `UPetManagerComponent::FOnPetRemoved` / `OnPetRemoved`
- **Identity and type:** Native multicast delegate, `UPetManagerComponent::FOnPetRemoved`, member `OnPetRemoved`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetManagerComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetManagerComponent`.
- **Exact signature:** `void(UPetManagerComponent*)`
- **Purpose:** Notifies HUD and tests when an owned Pet is removed or externally destroyed during active gameplay.
- **Emission/invocation:** `UPetManagerComponent::HandlePetDestroyed` (`PetManagerComponent.cpp`), guarded by `!bEndingPlay && !World->bIsTearingDown` (suppressed during `EndPlay` teardown).
- **Binding and receiver:**
  - Runtime: `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::HandlePetAddAndRemove)`.
  - Tests: `PetLifecycleTests.cpp`, `PetCommandDispatchTests.cpp` via `AddLambda`.
- **Unbinding and lifetime:** `UPlayerHUDWidget` has **no explicit unbinding**; `PetCommandDispatchTests.cpp` calls `Remove(Handle)`.
- **Downstream effect:** Refreshes HUD Pet list in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed.

### `UPetManagerComponent::FOnPetItemReceived` / `OnPetItemReceived`
- **Identity and type:** Native multicast delegate, `UPetManagerComponent::FOnPetItemReceived`, member `OnPetItemReceived`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetManagerComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetManagerComponent`.
- **Exact signature:** `void(APetCompanionCharacter*)`
- **Purpose:** Notifies UI after a Pet's inventory successfully gains or loses an item/weapon.
- **Emission/invocation:** `PetManagerComponent.cpp`: `TryGiveItemToPet`, `TryGivePreparedWeaponToPet`, `TryRemoveItemFromPet`, after re-verifying Pet validity.
- **Binding and receiver:**
  - Runtime: `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(PetDetailWidget, &UPetDetailWidget::UpdatePetDetail)`.
  - Tests: `PetItemStatTests.cpp`, `WeaponEffectTests.cpp` via `AddLambda`.
- **Unbinding and lifetime:** `UPlayerHUDWidget` has **no explicit unbinding**.
- **Downstream effect:** Refreshes `UPetDetailWidget` stats and item slots in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed.

### `APetCompanionCharacter::FOnPetHealthChanged` / `OnPetHealthChanged`
- **Identity and type:** Native multicast delegate, `APetCompanionCharacter::FOnPetHealthChanged`, member `OnPetHealthChanged`.
- **Declaration and owner:** `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h` (`DECLARE_MULTICAST_DELEGATE_ThreeParams`), owned by `APetCompanionCharacter`.
- **Exact signature:** `void(APetCompanionCharacter*, float, float)` *(pet, current HP, max HP)*.
- **Purpose:** Reports Pet HP/MaxHealth updates after damage, healing, or MaxHealth stat changes.
- **Emission/invocation:** `PetCompanionCharacter.cpp`: `Heal` (under its HP notification guard), `HandlePetStatChanged` (on `MaxHealth` change while `bPetReady`), and `CommitCombatHit` after positive committed damage when the notification generation remains usable.
- **Binding and receiver:** None confirmed in current C++ source.
- **Unbinding and lifetime:** N/A (no current subscribers).
- **Downstream effect:** None currently bound.
- **Evidence/status:** Source-confirmed (emitted, currently **unsubscribed**).

### `APetCompanionCharacter::FOnPetLifeStateChanged` / `OnPetLifeStateChanged`
- **Identity and type:** Native multicast delegate, `APetCompanionCharacter::FOnPetLifeStateChanged`, member `OnPetLifeStateChanged`.
- **Declaration and owner:** `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `APetCompanionCharacter`.
- **Exact signature:** `void(APetCompanionCharacter*, EPetLifeState)`
- **Purpose:** Announces transitions between `EPetLifeState::Alive` and `EPetLifeState::Downed`.
- **Emission/invocation:** `APetCompanionCharacter::NotifyDowned` (`PetCompanionCharacter.cpp`), after committed Downed state and AI/movement/combat stop while the Actor remains usable.
- **Binding and receiver:** Tests (`PetHealthTests.cpp` via `AddLambda`) and runtime HUD (`UPlayerHUDWidget` via `BoundPets` in `UI/PlayerHUDWidget.cpp`, explicitly unbound on `InitializeWidget` and `NativeDestruct`).
- **Unbinding and lifetime:** `PetHealthTests.cpp` calls `Pet->OnPetLifeStateChanged.Clear()`. `UPlayerHUDWidget` removes its `LifeStateHandle` in `UnbindCommandDelegates()`.
- **Downstream effect:** Observed by health lifecycle tests and refreshes HUD combat slot `Downed` / Guard marker state.
- **Evidence/status:** Source-confirmed and verified in P08 automated/PIE tests (`T08a`, `T08b`).

### `APetCompanionCharacter::FOnPetCommandResults` / `OnPetCommandResults`
- **Identity and type:** Native multicast delegate, `APetCompanionCharacter::FOnPetCommandResults`, member `OnPetCommandResults`.
- **Declaration and owner:** `Source/BornToEndure/Character/Pet/PetCompanionCharacter.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `APetCompanionCharacter`.
- **Exact signature:** `void(const TArray<FPetCommandResult>&)`
- **Purpose:** Publishes tactical command reducer outcomes, including terminal Recall success or path failure, to observers.
- **Emission/invocation:** `PetCompanionCharacter.cpp`: `ReceivePetCommand`, `FinishRecall`, `NotifyDowned`, and `EndPlay` (final `Removed` results). `FinishRecall` commits the reducer state before broadcasting and drops mismatched order, life, and action generations.
- **Binding and receiver:** Tests (`PetCommandDispatchTests.cpp` [4 sites] and `PetAIWorldScenario.cpp`), plus runtime `UPlayerHUDWidget` (slot/Guard/result HUD refresh) and `#if !UE_BUILD_SHIPPING UPetDebugComponent` (per-Pet terminal result telemetry).
- **Unbinding and lifetime:** `APetCompanionCharacter::EndPlay` calls `OnPetCommandResults.Clear()` after final broadcast; `UPlayerHUDWidget` unbinds in `UnbindCommandDelegates()` (`InitializeWidget`/`NativeDestruct`); `UPetDebugComponent` unbinds in `SyncPets` and `EndPlay`; test subscriptions call `Remove(Handle)`.
- **Downstream effect:** Drives read-only command HUD updates, ImGui terminal reason telemetry, and dispatch/reentrancy tests; see [Pet AI and Commands](./PetAIAndCommands.md).
- **Evidence/status:** Source-confirmed and P08-verified (`T08a`–`T08c`).

### `UPetManagerComponent::FOnPetCommandSelectionChanged` / `OnPetCommandSelectionChanged`
- **Identity and type:** Native multicast delegate, `UPetManagerComponent::FOnPetCommandSelectionChanged`, member `OnPetCommandSelectionChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetManagerComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetManagerComponent`.
- **Exact signature:** `void(UPetManagerComponent*)`
- **Purpose:** Notifies read-only observers (`UPlayerHUDWidget`) when slot selection (`SelectPetSlot`/`SelectAllPetSlots`/empty-slot deselection) changes.
- **Emission/invocation:** `UPetManagerComponent::SelectPetSlot`, `SelectAllPetSlots`, and `RemovePet` (`PetManagerComponent.cpp`) when selection state changes.
- **Binding and receiver:** `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::HandleCommandSelectionChanged)`.
- **Unbinding and lifetime:** `UPlayerHUDWidget::UnbindCommandDelegates` removes handles in `InitializeWidget` and `NativeDestruct`; `UPetManagerComponent::EndPlay` clears all subscribers.
- **Downstream effect:** Calls `UPlayerHUDWidget::RefreshCommandHUDFromSnapshots()` to highlight the selected command slot(s) or clear highlight.
- **Evidence/status:** Source-confirmed and P08-verified (`T08a`, `T08c`).

### `UPetManagerComponent::FOnPetCommandDispatched` / `OnPetCommandDispatched`
- **Identity and type:** Native multicast delegate, `UPetManagerComponent::FOnPetCommandDispatched`, member `OnPetCommandDispatched`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetManagerComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetManagerComponent`.
- **Exact signature:** `void(const TArray<FPetCommandDispatchResult>&)`
- **Purpose:** Delivers initial per-slot batch dispatch results immediately after `DispatchSelected`, deduplicated across reentrant dispatches via `LastRecordedDispatchSequence`.
- **Emission/invocation:** `UPetManagerComponent::DispatchSelected` (`PetManagerComponent.cpp`).
- **Binding and receiver:** `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddUObject(this, &UPlayerHUDWidget::HandleCommandDispatched)`.
- **Unbinding and lifetime:** `UPlayerHUDWidget::UnbindCommandDelegates` removes handles in `InitializeWidget` and `NativeDestruct`; `UPetManagerComponent::EndPlay` clears subscribers and `LastDispatchResults`.
- **Downstream effect:** Updates `LatestCommandResultSnapshots` and HUD command result text on `UPlayerHUDWidget`.
- **Evidence/status:** Source-confirmed and P08-verified (`T08a`, `T08c`, `T08g`).

### `UPetStatComponent::FOnStatChanged` / `OnStatChanged`
- **Identity and type:** Native multicast delegate, `UPetStatComponent::FOnStatChanged`, member `OnStatChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetStatComponent.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `UPetStatComponent`.
- **Exact signature:** `void(EPetStatType, float)`
- **Purpose:** Propagates finalized stat changes after recalculation or committed item/synergy batches.
- **Emission/invocation:** `PetStatComponent.cpp`: `RecalculateStat` and `BroadcastStatChanges` (sorted keys, under `bStatMutationInProgress`).
- **Binding and receiver:**
  - Runtime: `APetCompanionCharacter::BindComponentDelegates` (`PetCompanionCharacter.cpp`) binds `UPetCombatComponent::OnStatChanged` (`CombatStatChangedHandle`) and `APetCompanionCharacter::HandlePetStatChanged` (`MovementStatChangedHandle`) via `AddUObject`.
  - Tests: `PetItemStatTests.cpp` (x2), `PetSynergyTests.cpp` via `AddLambda`.
- **Unbinding and lifetime:** `APetCompanionCharacter::EndPlay` explicitly removes both `CombatStatChangedHandle` and `MovementStatChangedHandle`. Test handles removed explicitly where reentrancy/scoped.
- **Downstream effect:** Refreshes `UPetCombatComponent` attack speed timer, updates `CharacterMovement->MaxWalkSpeed`, and clamps/checks Downed on `MaxHealth` drops.
- **Evidence/status:** Source-confirmed.

### `UPetItemComponent::FOnItemAdded` / `OnItemAdded`
- **Identity and type:** Native multicast delegate, `UPetItemComponent::FOnItemAdded`, member `OnItemAdded`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetItemComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetItemComponent`.
- **Exact signature:** `void(const UPetItemDataAsset*)`
- **Purpose:** Legacy item-addition notification *(inferred; superseded by `UPetManagerComponent::OnPetItemReceived`)*.
- **Emission/invocation:** None (never broadcast).
- **Binding and receiver:** None.
- **Unbinding and lifetime:** N/A.
- **Downstream effect:** None.
- **Evidence/status:** Source-confirmed **unused**.

### `UPetItemComponent::FOnItemRemoved` / `OnItemRemoved`
- **Identity and type:** Native multicast delegate, `UPetItemComponent::FOnItemRemoved`, member `OnItemRemoved`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetItemComponent.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UPetItemComponent`.
- **Exact signature:** `void(const FGuid&)` *(removed item instance GUID)*.
- **Purpose:** Announces removal of an owned stat item or replaced equipped weapon instance.
- **Emission/invocation:** `UPetItemComponent::TryAddItemInternal` (when replacing equipped weapon) and `TryRemoveItem` (`PetItemComponent.cpp`).
- **Binding and receiver:** None confirmed in current C++ source.
- **Unbinding and lifetime:** N/A.
- **Downstream effect:** None currently bound.
- **Evidence/status:** Source-confirmed (emitted, currently **unsubscribed**).

### `UPetItemComponent::FOnSynergyChanged` / `OnSynergyChanged`
- **Identity and type:** Native multicast delegate, `UPetItemComponent::FOnSynergyChanged`, member `OnSynergyChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/PetItemComponent.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `UPetItemComponent`.
- **Exact signature:** `void(const UPetSynergyDataAsset*, bool)` *(synergy definition, `true` if activated / `false` if deactivated)*.
- **Purpose:** Reports synergy tier activation and deactivation in deterministic remove-before-add order.
- **Emission/invocation:** `UPetItemComponent::RebuildSynergyState` (`PetItemComponent.cpp`), guarded by `CanNotify()`.
- **Binding and receiver:** Test subscriber in `Source/BornToEndure/Tests/PetSynergyTests.cpp` via `AddLambda`. No production runtime subscribers yet.
- **Unbinding and lifetime:** Isolated-world test teardown.
- **Downstream effect:** Verified by synergy tests.
- **Evidence/status:** Source-confirmed (test-subscribed only).

### Async `TFunction` Completion Callbacks Owned by This System
- **`UPetManagerComponent::RequestSpawnAndAddPet` (`TFunction<void(FGuid, APetCompanionCharacter*)> Completion`):** Invoked **only** inside `CompletePendingPetSpawn` (on Stage 1 failure, preloader completion/failure, or Stage 3 spawn/revalidation outcome). Synchronous rejections return an invalid `FGuid{}` without invoking `Completion`, and `UPetManagerComponent::EndPlay` cancels handles and discards `PendingPetSpawns` **without** invoking `Completion`. Callers include `APlayerCharacter::TrySpawnStarterPet` and async tests.
- **`UPetItemComponent::RequestWeaponPreparation` (`TFunction<void(FGuid, bool)> Completion`):** Invoked in `OnWeaponPreparationCompleted` when `FWeaponEffectAssetPreloader` finishes/fails, **and** invoked asynchronously via `AsyncTask(ENamedThreads::GameThread)` with `(RequestId, false)` whenever `CancelWeaponPreparation` runs (including superseding requests, weapon commit/unequip, and `EndPlay`). Callers must weak-guard captured UObjects (`ADefaultPlayerController::PurchaseStoreItem`, `ULevelUpRewardWidget::ExitButtonClicked`).

### Synchronous `TFunctionRef` Callback Owned by This System
- **`UPetItemComponent::RebuildSynergyState` (`TFunctionRef<void()> CommitInventory`):** Synchronous inventory-commit hook invoked inside `RebuildSynergyState` (`Source/BornToEndure/Component/PetItemComponent.h`, `.cpp`) only after `UPetStatComponent::ApplyModifierBatch` succeeds, keeping inventory mutations atomic with synergy/stat evaluation before notifications fire.

### Engine & Cross-System Delegate Usages in This System
- `AActor::OnDestroyed`: Bound by `UPetManagerComponent` (`AddUniqueDynamic` → `HandlePetDestroyed`) on every spawned Pet; unbound via `RemoveDynamic` in `RemovePet`, `HandlePetDestroyed`, rollback, and `EndPlay`.
- `UCombatStatusEffectComponent::OnStatusChanged`: Bound in `APetCompanionCharacter` constructor, unbound via `RemoveAll(this)` in `EndPlay`.
- `FStreamableDelegate` / `FStreamableDelegateWithHandle` / `FTimerDelegate`: Used for async Pet DA loading (`PetManagerComponent`), async synergy scanning (`PetItemComponent::LoadSynergyDataAsync`), and next-tick synergy retry (`RetrySynergyRebuild`); all cancelled/cleared in `EndPlay`.

---

## 6. Validation and Limitations

- **Automated tests:** `PetLifecycleTests.cpp`, `PetItemStatTests.cpp`, `PetHealthTests.cpp`, `PetSynergyTests.cpp`, `PetCommandDispatchTests.cpp`, and `WeaponEffectTests.cpp` cover 4-slot spawn/rollback, stat precedence, item transactions, Downed transitions, and synergy conflict resolution. See [Testing and Debugging](../Reference/TestingAndDebugging.md). **Not executed in this documentation pass.**
- **Unverified (UE-MCP unavailable during the original inspection):** Actual `DT_Pet`, `DA_Pet_*`, `DA_Synergy_*`, and `BP_PetCompanionCharacter*` asset properties.
