# Player, Progression, and Merchant Store

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (updated for P08 Enhanced Input Pet command bindings and `BP_PlayerCharacter` / `IMC_PlayerInputMappingContext` updates via `BornToEndure.PetAI.P08.SetupAssets` on 2026-12-07 KST). Blueprint component attachments on `BP_PlayerCharacter`, `BP_Merchant`, and `DT_StatItem` / `DT_WeaponItem` row contents remain unverified in Blueprint/table editors where not directly inspected.

## 1. Purpose and Boundaries

This system governs player character control, player health/death, world interaction (`IInteractable`, `AMerchant`), shared enemy radar caching for Pets, EXP/Gold/Level progression, transactional Merchant Store purchasing, and global DataTable-backed item/weapon pooling (`UItemPoolSubsystem`).

**Responsibilities:**
- Player movement, sprint speed calculation, camera/animation state, and Enhanced Input routing (`APlayerCharacter`, `UPlayerAnimInstance`, `UStatComponent`).
- Player health damage reception, invincibility gating, and death notification (`UPlayerHealthComponent`).
- Camera-ray world interaction (`UInteractionComponent`, `IInteractable`, `AMerchant`).
- Periodic sphere-overlap enemy caching shared with Pet AI (`UEnemyDetectorComponent`).
- Enemy kill reward consumption, EXP/Level/Gold tracking, and atomic purchase rollback (`UPlayerExperienceComponent`).
- Merchant Store offer generation, reroll, Pet targeting, and async weapon purchase orchestration (`ADefaultPlayerController`).
- Pet/Item/Weapon DataTable caching and random weapon offer sampling (`UItemPoolSubsystem`).

**Exclusions:**
- Wave management, travel handoff, and input-mode infrastructure belong to [Game Flow and Session](./GameFlowAndSession.md).
- Pet roster management, item application, and weapon preparation internals belong to [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md).
- Store and Level-Up widget rendering belongs to [User Interface](./UserInterface.md).

---

## 2. Structure and Entry Points

| Class / Interface | Role | Source Path |
|---|---|---|
| `APlayerCharacter` (`ACharacter`) | Player pawn owning `SpringArmComp`, `CameraComp`, `PetManagerComp`, `HealthComp` (C++ subobjects) and locating `UStatComponent`, `UInteractionComponent` in `BeginPlay`; binds Enhanced Input actions and spawns starter Pet (`TrySpawnStarterPet`) | `Source/BornToEndure/Character/Player/PlayerCharacter.h`, `Source/BornToEndure/Character/Player/PlayerCharacter.cpp` |
| `UPlayerAnimInstance` (`UAnimInstance`) | Samples movement `GroundSpeed` and `bIsFalling` (`NativeInitializeAnimation`, `NativeUpdateAnimation`; legacy weapon IK block is commented out) | `Source/BornToEndure/Character/Player/PlayerAnimInstance.h`, `Source/BornToEndure/Character/Player/PlayerAnimInstance.cpp` |
| `UStatComponent` (`UActorComponent`) | Computes player `MaxWalkSpeed` (`BaseWalkSpeed * ItemSpeedBonus * (isSprint ? SprintMultiplier : 1.0f)`) via `RecalculateSpeed` | `Source/BornToEndure/Component/StatComponent.h`, `Source/BornToEndure/Component/StatComponent.cpp` |
| `UPlayerHealthComponent` (`UActorComponent`) | Tracks player HP/invincibility/death (`HealthTakeDamage`, `SetInvincible`) and broadcasts health/death delegates | `Source/BornToEndure/Component/PlayerHealthComponent.h`, `Source/BornToEndure/Component/PlayerHealthComponent.cpp` |
| `UInteractionComponent` (`UActorComponent`) | Traces camera ray on `ECC_GameTraceChannel1` (`R = 15cm`, `L = 1000cm`), tracks `FocusedInteractableActor` (`ClearFocusedInteractable`), checks `Implements<UInteractable>()` and `AMerchant::CanInteract()`, and invokes `IInteractable::Execute_Interact` (`PerformInteractionTrace`, `TestInteraction`) | `Source/BornToEndure/Component/InteractionComponent.h`, `Source/BornToEndure/Component/InteractionComponent.cpp` |
| `IInteractable` (`UInterface`) | Blueprint-native interaction contract `Interact(APlayerCharacter*, ADefaultPlayerController*)` | `Source/BornToEndure/Interface/Interactable.h`, `Source/BornToEndure/Interface/Interactable.cpp` |
| `AMerchant` (`AActor`, `IInteractable`) | World interactable supporting availability/despawn gating (`CanInteract`, `SetMerchantAvailable`, `MarkDynamicallySpawned`, `BeginDespawn`), routing `Interact_Implementation` to `PlayerController->HandleMerchantInteractionFromActor(this)` and notifying controllers/GameMode on `EndPlay` | `Source/BornToEndure/Actors/Merchant.h`, `Source/BornToEndure/Actors/Merchant.cpp` |
| `UEnemyDetectorComponent` (`UActorComponent`) | Repeating timer (`0.15s`) sphere overlap (`R = 2000cm`, `ECC_GameTraceChannel3`) populating `CachedEnemies` for Pet radar (`UpdateEnemyList`, `GetCachedEnemies`) | `Source/BornToEndure/Component/EnemyDetectorComponent.h`, `Source/BornToEndure/Component/EnemyDetectorComponent.cpp` |
| `UPlayerExperienceComponent` (`UActorComponent`) | Attached to `ACombatPlayerState`; subscribes to enemy kills (`RegisterEnemyPayload`), updates EXP/Level/Gold, and executes atomic `TrySpendGoldForPurchase` | `Source/BornToEndure/Component/PlayerExperienceComponent.h`, `Source/BornToEndure/Component/PlayerExperienceComponent.cpp` |
| `UItemPoolSubsystem` (`UGameInstanceSubsystem`) | Holds Pet/Stat/Weapon DataTable references and filtered lists; exposes `GetPetRowNames`, `GetRandomItemData`, `GetRandomWeaponItemData`, and row lookups | `Source/BornToEndure/Subsystem/ItemPoolSubsystem.h`, `Source/BornToEndure/Subsystem/ItemPoolSubsystem.cpp` |

---

## 3. Execution and Data Flow

### 3.1 Player Input, Interaction, Radar, and Health

- **Enhanced Input bindings (`APlayerCharacter::SetupPlayerInputComponent`):**
  - Core bindings: `MoveAction` (`Triggered`), `LookUpAction` (`Triggered`), `JumpAction` (`Started`/`Completed`), `SprintAction` (`Started`/`Canceled`/`Completed` → `UStatComponent::RecalculateSpeed`), `InteractionAction` (`Started` → `UInteractionComponent::TestInteraction`), `PetDetailOpenAction` (`Started` → `ADefaultPlayerController::HandleTabToggleInput`), and legacy `ClickLeftAction` (commented player-weapon stub).
  - P08 Pet command bindings (`ETriggerEvent::Started`, wired to 16 Digital `UInputAction` properties on `BP_PlayerCharacter` and mapped in `IMC_PlayerInputMappingContext`): `PetSelect1Action`..`PetSelect4Action`, `PetSelectAllAction`, `PetFollowAction`, `PetFreeAction`, `PetGuardAction`, `PetStopAction`, `PetAutoSkillAction`, `PetSetFocusAction`, `PetClearFocusAction`, `PetAttackAction`, `PetRecallAction`, `PetUseSkillAction`, and `PetResetAction` → corresponding `ADefaultPlayerController::HandlePet*Input` handlers gated by `CanProcessGameplayPetCommands()`.
  - Mapping context `DefaultMappingContext` (priority `0`) is registered by `ADefaultPlayerController::SetUpPlayerInputMode`.
- **Shared Enemy Radar (`UEnemyDetectorComponent`):**
  - Attached on Blueprint player character; starts a `0.15s` looping timer in `BeginPlay` (cleared in `EndPlay`) running `OverlapMultiByObjectType` (`DetectRadius = 2000.f`, `ECC_GameTraceChannel3`) and storing `TArray<TWeakObjectPtr<ABaseEnemyCharacter>> CachedEnemies`. Consumed by `UBTService_PetRadar` (see [Pet AI and Commands](./PetAIAndCommands.md)).
- **Player damage and death:** `APlayerCharacter::TakeDamage` enters shared admission. The existing C++ `UPlayerHealthComponent::HealthTakeDamage` entry forwards to it. The health component commits stored HP and the death flag before observers run, then publishes `OnPlayerHealthUpdate` and, for a lethal commit, `OnPlayerDeath`. The returned value is actual HP removed. The Player uses these component notifications for General, Point and Radial input.


### 3.2 Enemy Kill → EXP / Gold / Level-Up Flow

1. The prepared Enemy registers the progression recipient and obtains an open spawn sequence under the GameMode run ID. A lethal Player or owned Pet hit stages a value snapshot under that key before callbacks.
2. `OnEnemyKilledHandler` and the fallback call `TrySettleEnemyReward`. It consumes the staged sequence before committing XP and gold, then publishes the existing XP, gold, level and statistics notifications. A purchase reserves refund headroom and defers gold notification. Legacy tests can deliver keyless rewards through the existing handler.
3. `ADefaultPlayerController::LevelUpHandler(NewLevel)` closes any open store (`CloseItemStore()`), bundles `PetManager->GetPetList()` and `UItemPoolSubsystem::GetRandomItemData(3)`, and opens `ULevelUpRewardWidget` via `PlayerHUDWidgetInstance->ShowLevelUpWidget`. See [User Interface](./UserInterface.md).

The separately seeded bonus is a different claim. The pooled pickup applies it on recipient Player collection or expiry. The cap uses immediate credit, and run teardown clears pending pickups. The shared balance check preserves XP and gold when a payout would overflow the wallet. A later successful spend retries committed base rewards and matured bonus claims in sequence order. A pickup that has not been collected or expired keeps its claim pending.

### 3.3 Merchant Store & Atomic Async Weapon Purchase

```mermaid
sequenceDiagram
    participant Merchant as AMerchant
    participant PC as ADefaultPlayerController
    participant StoreUI as UItemStoreWidget
    participant PetItem as UPetItemComponent
    participant XP as UPlayerExperienceComponent
    participant PetMgr as UPetManagerComponent

    Merchant->>PC: Interact -> HandleMerchantInteraction()
    PC->>StoreUI: Create, BindCurrency, DisplayPets, RerollStoreItems (3 offers)
    Note over PC,StoreUI: GameAndUI mode, unpaused (bInPauseGame=false)
    StoreUI->>PC: SelectStorePet(Pet)
    StoreUI->>PC: PurchaseStoreItem(Index)
    PC->>PetItem: RequestWeaponPreparation(RowName, WeakThis -> CompleteStorePurchase)
    PetItem-->>PC: CompleteStorePurchase(RequestId, bPrepared)
    PC->>PC: Revalidate open store, slot, Pet ownership, cost, gold, CanCommit
    PC->>XP: TrySpendGoldForPurchase(Cost, CommitLambda)
    activate XP
    Note over XP: TGuardValue(bGoldPurchaseInProgress, true)\nDeduct Cost; lambda sets StoreSold[Index] = true
    XP->>PetMgr: TryGivePreparedWeaponToPet(Pet, RowName, RequestId)
    alt Commit fails
        Note over PC,XP: Lambda resets StoreSold[Index] = false\nXP refunds Cost (preserving concurrent kill gold)
    end
    Note over XP: Guard exits; broadcast only if\nbCommitted || bGoldNotificationPending
    opt bCommitted || bGoldNotificationPending
        XP-->>StoreUI: OnGoldChanged(CurrentGold)
    end
    deactivate XP
    opt TrySpendGoldForPurchase returned true
        PC->>StoreUI: MarkSold(Index)
    end
```

- **Store lifecycle invariants:**
  - Opening requires `!IsPaused() && !bStoreOpen && IsLocalController()`, valid `ItemStoreWidgetClass`, valid `PlayerExpComp` on `ACombatPlayerState`, and (when opened via `HandleMerchantInteractionFromActor(MerchantActor)`) `MerchantActor->CanInteract()`. `ActiveStoreMerchant` tracks the source actor; `HandleMerchantDespawned(MerchantActor, bRestoreInput)` clears matching `PetCommandFocus` and `UInteractionComponent` focus and closes the bound store (cancelling pending async weapon prep and restoring input only when `bRestoreInput == true`). `PurchaseStoreItem` and `CompleteStorePurchase` also re-check `ActiveStoreMerchant->CanInteract()` when bound.
  - `RerollStoreItems()` is free, cancels any pending async preparation (`CancelPendingStorePurchase`), and draws up to `StoreOfferCount = 3` non-debug weapon rows (`bDebugOnly == false`, `ItemCost >= 0`). Empty offers close the store.
  - Switching `SelectedStorePet` or clicking a different offer cancels the prior pending `FPendingStorePurchase`; re-clicking the same in-flight `(Index, Pet, RowName)` is a no-op.
  - `CloseItemStore(bRestoreInput)` cancels pending preparation, clears state, calls `ItemStoreWidgetInstance->Shutdown()` + `RemoveFromParent()`, and restores game input unless `bRestoreInput == false` (used on `HandlePlayerDeath` and `EndPlay`).

---

## 4. Contracts, Ownership, and Observed Caveats

- **`UItemPoolSubsystem` data filtering (C02):** `InitializeItemPoolSubsystem` stores `UPROPERTY(Transient) TObjectPtr<UDataTable>` references for `StatDataTable` and `WeaponDataTable`, calls `Reset()` before repopulating, and excludes `bDebugOnly == true` rows from both `StatItemDataList` and `WeaponItemDataList` while keeping direct lookups (`GetStatItemDataRowByID`, `GetWeaponItemDataRowByID`) available. `GetRandomItemData(Count)` draws unique mixed `Stat` + `Weapon` handles for Level-Up rewards; `GetRandomStoreItemData(Count)` additionally filters `ItemCost >= 0` for Store offers; `GetRandomWeaponItemData(Count)` remains available for weapon-only callers.
- **Merchant Store Stat + Weapon transactions (C02):** `ADefaultPlayerController` stores `TArray<FItemDataHandle> StoreOffers` aligned with `StoreSold`. Weapon purchases retain the async `RequestWeaponPreparation` → `TrySpendGoldForPurchase` → `TryGivePreparedWeaponToPet` flow; Stat purchases cancel any pending weapon preparation (`CancelPendingStorePurchase`) and execute synchronous `TrySpendGoldForPurchase` → `TryGiveItemToPet` with automatic gold refund and `StoreSold` rollback on failure.
- **Player EXP CurveTable & initial HUD sync (C01):** `UPlayerExperienceComponent` evaluates `UPROPERTY(EditDefaultsOnly) FCurveTableRowHandle LevelExpCurve` at `BeginPlay` and after each level-up (`ResolveExpForLevel`), falling back to `DefaultMaxExpForLevelUp` (`6000.f`) when unassigned or invalid. `UPlayerExpBarWidget::InitializeWidget` immediately pulls and displays current EXP and Level after binding.
- **Observed implementation caveats (read-only facts):**
  - **Single level-up per XP event:** `ApplyLevelUpIfEligible()` uses `if` rather than `while`, capping level gains at 1 per `OnEnemyKilledHandler` call.
  - **`UInteractionComponent` actor ignore & interface checks:** `BeginPlay` now registers `Owner` in `QueryParams` once valid, tracks `FocusedInteractableActor`, uses `Implements<UInteractable>()`, and gates `AMerchant` hits on `CanInteract()`; `TickComponent` still runs a per-frame debug sweep.
  - **Unchecked `UStatComponent` internal paths:** `APlayerCharacter::BeginPlay` now null-guards `StatComp`; inside `UStatComponent::RecalculateSpeed`, `bIsSprinting` is never updated and `MoveComponent` is not null-checked.

---

## 5. Delegates and Events

Canonical 9-field contracts for all delegates owned by this system. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `FOnPlayerHealthUpdate` / `UPlayerHealthComponent::OnPlayerHealthUpdate`
- **Identity and type:** Native multicast delegate, type `FOnPlayerHealthUpdate`, member `UPlayerHealthComponent::OnPlayerHealthUpdate`.
- **Declaration and owner:** `Source/BornToEndure/Component/PlayerHealthComponent.h` (`DECLARE_MULTICAST_DELEGATE_TwoParams`), owned by `UPlayerHealthComponent`.
- **Exact signature:** `void(float, float)` *(current health, max health)*.
- **Purpose:** Notifies HUD health display when player takes damage.
- **Emission/invocation:** `UPlayerHealthComponent::NotifyCombatDamage` (`Source/BornToEndure/Component/PlayerHealthComponent.cpp`) publishes once for positive committed HP loss. A lethal update reports HP 0 and the committed death state.
- **Binding and receiver:** `UPlayerHealthBarWidget::InitializeWidget` (`Source/BornToEndure/UI/PlayerHealthBarWidget.cpp`) via `AddUObject(this, &UPlayerHealthBarWidget::UpdateHealthBar)`.
- **Unbinding and lifetime:** `UPlayerHealthBarWidget::UnbindDelegate` calls `RemoveAll(this)` (invoked prior to re-bind in `InitializeWidget` and on `NativeDestruct`).
- **Downstream effect:** Updates `HealthBar` progress percent in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed.

### `FOnPlayerDeath` / `UPlayerHealthComponent::OnPlayerDeath`
- **Identity and type:** Native multicast delegate, type `FOnPlayerDeath`, member `UPlayerHealthComponent::OnPlayerDeath`.
- **Declaration and owner:** `Source/BornToEndure/Component/PlayerHealthComponent.h` (`DECLARE_MULTICAST_DELEGATE`), owned by `UPlayerHealthComponent`.
- **Exact signature:** `void()`
- **Purpose:** Signals irreversible player death (`bIsDead = true`) to GameMode, PlayerController, and GameOver/Stats UI.
- **Emission/invocation:** `UPlayerHealthComponent::NotifyCombatDamage` (`PlayerHealthComponent.cpp`) publishes the captured death bindings once following the lethal health update. The Actor's death generation and HP are already committed.
- **Binding and receiver:**
  1. `ABornToEndureGameModeBase::BeginPlay` (`Core/BornToEndureGameModeBase.cpp`) → `AddUObject(this, &ABornToEndureGameModeBase::EndGame)`.
  2. `ADefaultPlayerController::SetUpDelegates` (`Core/DefaultPlayerController.cpp`) → `AddUObject(this, &ADefaultPlayerController::HandlePlayerDeath)`.
  3. `UGameOverWidget::InitializeWidget` (`UI/GameOverWidget.cpp`) → `AddUObject(this, &UGameOverWidget::OnGameOver)`.
  4. `UGameStatusWidget::InitializeWidget` (`UI/GameStatusWidget.cpp`) → `AddUObject(this, &UGameStatusWidget::UpdateGameStatus)`.
- **Unbinding and lifetime:**
  - `UGameOverWidget::NativeDestruct` and `UGameStatusWidget::NativeDestruct` call `RemoveAll(this)`.
  - `ADefaultPlayerController::SetUpDelegates` calls `RemoveAll(this)` before re-binding, **not unbound in `EndPlay`**.
  - `ABornToEndureGameModeBase` **never unbinds**.
- **Downstream effect:** Stops enemy wave spawning, closes item store without restoring game input, displays GameOver and Pet damage breakdown widgets.
- **Evidence/status:** Source-confirmed.

### `UPlayerExperienceComponent::FOnChangeExp` / `OnChangeExpDelegate`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPlayerExperienceComponent::FOnChangeExp`, member `OnChangeExpDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Component/PlayerExperienceComponent.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams`), owned by `UPlayerExperienceComponent`.
- **Exact signature:** `void(float NewExp, float MaxExp)`
- **Purpose:** Pushes updated EXP progress to HUD widgets after initialization, enemy kills, level-ups, or debug grants.
- **Emission/invocation:** `Source/BornToEndure/Component/PlayerExperienceComponent.cpp`: `BeginPlay`, `ApplyEnemyReward`, `ApplyLevelUpIfEligible`, and `TryAddDebugExperience` (`#if !UE_BUILD_SHIPPING`).
- **Binding and receiver:** `UPlayerExpBarWidget::InitializeWidget` (`UI/PlayerExpBarWidget.cpp`) via `AddDynamic(this, &UPlayerExpBarWidget::UpdateExpBar)`.
- **Unbinding and lifetime:** `UPlayerExpBarWidget::NativeDestruct` calls `RemoveAll(this)`. *(Note: `ADefaultPlayerController::EndPlay` calls `RemoveAll(PlayerHUDWidgetInstance)`, which targets the wrong UObject.)*
- **Downstream effect:** Updates `ExpBar` progress percent in [User Interface](./UserInterface.md).
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `UPlayerExperienceComponent::FOnLevelUp` / `OnLevelUpDelegate`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPlayerExperienceComponent::FOnLevelUp`, member `OnLevelUpDelegate`.
- **Declaration and owner:** `Source/BornToEndure/Component/PlayerExperienceComponent.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPlayerExperienceComponent`.
- **Exact signature:** `void(int32 NewLevel)`
- **Purpose:** Triggers level-up reward selection UI and updates HUD level display.
- **Emission/invocation:** `UPlayerExperienceComponent::ApplyLevelUpIfEligible` (`PlayerExperienceComponent.cpp`; also reachable from `TryGrantDebugLevel`). *(Commented-out broadcast exists in `BeginPlay`.)*
- **Binding and receiver:**
  1. `ADefaultPlayerController::SetUpDelegates` (`Core/DefaultPlayerController.cpp`) via `AddDynamic(this, &ADefaultPlayerController::LevelUpHandler)`.
  2. `UPlayerExpBarWidget::InitializeWidget` (`UI/PlayerExpBarWidget.cpp`) via `AddDynamic(this, &UPlayerExpBarWidget::UpdateLevelText)`.
- **Unbinding and lifetime:** `ADefaultPlayerController` calls `RemoveAll(this)` in `SetUpDelegates` and `EndPlay` (when `PlayerExpComp && PlayerHUDWidgetInstance`); `UPlayerExpBarWidget::NativeDestruct` calls `RemoveAll(this)`.
- **Downstream effect:** Closes open store, draws 3 random weapon offers, shows `ULevelUpRewardWidget`, and updates `LevelText`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `UPlayerExperienceComponent::FOnGoldChanged` / `OnGoldChanged`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPlayerExperienceComponent::FOnGoldChanged`, member `OnGoldChanged`.
- **Declaration and owner:** `Source/BornToEndure/Component/PlayerExperienceComponent.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPlayerExperienceComponent`.
- **Exact signature:** `void(int32 Gold)`
- **Purpose:** Keeps store currency display synchronized after enemy kills, purchases, or debug gold grants (with reentrancy deferral during `TrySpendGoldForPurchase`).
- **Emission/invocation:** `PlayerExperienceComponent.cpp`: `ApplyEnemyReward` and `TryClaimEnemyBonus` (when `!bGoldPurchaseInProgress`), `TrySpendGold`, `TrySpendGoldForPurchase` (post-guard if committed or deferred), and `TryAddDebugGold`.
- **Binding and receiver:** `UItemStoreWidget::BindCurrency` (`UI/ItemStoreWidget.cpp`) via `AddUniqueDynamic(this, &UItemStoreWidget::HandleGoldChanged)`.
- **Unbinding and lifetime:** `UItemStoreWidget::BindCurrency` calls `RemoveDynamic` on prior `CurrencyComponent` (invoked from `Shutdown` and `NativeDestruct`).
- **Downstream effect:** Refreshes `GoldText` and offer affordability state in `UItemStoreWidget`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### Engine / Cross-System Delegate Usages in This System
- **Enhanced Input (`UEnhancedInputComponent::BindAction`):** `APlayerCharacter::SetupPlayerInputComponent` binds 23 input actions (26 trigger bindings total across 7 core actions and 16 P08 Pet command `Started` bindings).
- **Cross-system `ABaseEnemyCharacter::OnEnemyKilled`:** Bound by `UPlayerExperienceComponent::RegisterEnemyPayload` via `RemoveDynamic` + `AddDynamic` (prepared binding removed on enemy retirement or EndPlay). See [Enemies and Status Effects](./EnemiesAndStatusEffects.md#5-delegates-and-events).

---

## 6. Validation and Limitations

- **Automated tests:** `PetItemStatTests.cpp` (`FPetItemTransactionTest`) directly tests `UPlayerExperienceComponent::TrySpendGoldForPurchase` (insufficient gold, negative price, rollback, reentrancy block, concurrent kill-gold preservation), `WeaponEffectTests.cpp` exercises store/weapon purchase preparation paths, and P08 tests (`BornToEndure.PetAI.P08.T08c.InputIsolationAndAssets`, `P08.PIE.T08c_InputIsolationAndHUD`, `P08.SetupAssets`) verify the 16 `IA_Pet*` assets, `IMC_PlayerInputMappingContext` (`>= 26` mappings), `BP_PlayerCharacter` CDO properties, and input isolation. `GameDebugActor` exposes non-shipping debug EXP/Level/Gold grants (`TryAddDebugExperience`, `TryGrantDebugLevel`, `TryAddDebugGold`). See [Testing and Debugging](../Reference/TestingAndDebugging.md).
- **Unverified / user-confirmed boundaries:** `BP_PlayerCharacter` Blueprint-added components (`UStatComponent`, `UInteractionComponent`, `UEnemyDetectorComponent`), `BP_Merchant` collision channels, and `DT_StatItem` / `DT_WeaponItem` row contents remain uninspected in Blueprint/table editors. Live keyboard/aim feel in P08 interactive Editor PIE was confirmed complete by the user on 2026-12-07 KST.
