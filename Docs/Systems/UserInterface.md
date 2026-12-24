# User Interface (UMG)

> **Provenance:** Source-verified on branch `feat/pet-ai-system` (updated for P08 command HUD, Focus/Guard marker snapshots, and UI isolation on 2026-12-07 KST). All Widget Blueprint layouts, Designer slot properties, animations, styling, and Blueprint-side bindings inside `Content/UI/**/*.uasset` remain unverified in Designer (P08 preserves `WBP_PlayerHUDWidget` binary untouched via `BindWidgetOptional` + programmatic fallback).

## 1. Purpose and Boundaries

This system provides the 21 C++ `UUserWidget` base classes under `Source/BornToEndure/UI/` powering six player-facing UI flows: Lobby, Gameplay HUD, Pet Detail & Tooltip, Level-Up Reward, Merchant Store, and Game Over / Combat Stats.

**Responsibilities:**
- Defining native `BindWidget` / `BindWidgetOptional` contracts consumed by `WBP_*` Widget Blueprints.
- Rendering read-only state pushed from controllers and components (Health, EXP/Level, Gold, Pet roster, Pet stats/items, combat damage breakdown).
- Forwarding user clicks and hover gestures upward via UMG widget delegates or controller methods.
- Managing async icon texture loads (`FStreamableManager::RequestAsyncLoad`) for Pet and item cards.

**Exclusions:**
- Input mode policies, store validation/gold deduction, and level travel belong to [Game Flow and Session](./GameFlowAndSession.md) and [Player and Progression](./PlayerAndProgression.md).
- Gameplay state mutations (stat calculation, item inventory, weapon preparation) belong to [Pet Lifecycle and Progression](./PetLifecycleAndProgression.md) — **with one verified exception:** `ULevelUpRewardWidget::ExitButtonClicked` directly calls `UPetItemComponent::RequestWeaponPreparation` and `UPetManagerComponent::TryGiveItemToPet` / `TryGivePreparedWeaponToPet`.

---

## 2. Widget Hierarchy and `BindWidget` Contracts

```mermaid
flowchart TD
    LobbyPC["ALobbyPlayerController"] --> LobbyW["ULobbyWidget (Z=0)"]
    LobbyW --> LobbySel["ULobbyPetSelectionWidget (Optional)"]
    LobbySel --> LobbyEntry["ULobbyPetEntryWidget"]

    GamePC["ADefaultPlayerController"] --> HUD["UPlayerHUDWidget (Z=0)"]
    GamePC --> Store["UItemStoreWidget (Z=50)"]

    HUD --> HPBar["UPlayerHealthBarWidget"]
    HUD --> ExpBar["UPlayerExpBarWidget"]
    HUD --> PetSel["UPetSelectionWidget"]
    PetSel --> PetStatRow["UPetStatusWidget"]
    HUD --> PetDetail["UPetDetailWidget"]
    PetDetail --> PetStat["UPetStatWidget"]
    PetDetail --> PetItem["UPetItemWidget"]
    PetItem --> SlotW["UPetItemSlotWidget"]
    PetItem --> TooltipW["UPetItemTooltipWidget"]
    HUD --> GameOver["UGameOverWidget"]
    HUD --> GameStatus["UGameStatusWidget"]
    GameStatus --> StatusRow["UGameStatusRowWidget"]
    HUD -->|"On LevelUp"| LevelUp["ULevelUpRewardWidget (Z=100)"]
    LevelUp --> PetEntry["UPetEntryWidget"]
    LevelUp --> ItemEntry["UItemEntryWidget"]

    Store --> PetEntry
    Store --> StoreEntry["UItemStoreEntryWidget"]
    StoreEntry --> SlotW
    Store --> TooltipW
```

### Complete Widget Inventory (21 Classes in `Source/BornToEndure/UI/`)

| Screen Group | Class (`Source/BornToEndure/UI/*.{h,cpp}`) | Owner / ZOrder | Lifecycle Hooks | Required `BindWidget` (`Optional` noted) | Blueprint Subclass Properties |
|---|---|---|---|---|---|
| **Lobby** | `ULobbyWidget` | `ALobbyPlayerController` (Z=0) | `NativeConstruct`, `NativeDestruct` | `BackgroundImage`, `StartButton`, `StartButtonText`, `PetSelectionWidget` (`BindWidgetOptional`) | — |
| **Lobby** | `ULobbyPetSelectionWidget` | `ULobbyWidget` | `NativeConstruct`, `NativeDestruct` | `PetListBox` (`UHorizontalBox`) | `PetEntryWidgetClass` |
| **Lobby** | `ULobbyPetEntryWidget` | `ULobbyPetSelectionWidget` | `NativeOnInitialized` | `PetButton`, `PetIcon`, `PetNameText`, `SelectionBorder` | — |
| **HUD** | `UPlayerHUDWidget` | `ADefaultPlayerController` (Z=0) | `InitializeWidget(APlayerCharacter*)`, `NativeDestruct`, `NativeTick` | `RootCanvasPanel`, `HealthBarWidget`, `PlayerExpBarWidget`, `PetSelectionWidget`, `PetDetailWidget`, `GameOverWidget`, `GameStatusWidget`; `BindWidgetOptional`: `PetCommandSlotsText`, `PetFocusStatusText`, `PetCommandResultText`, `PetGuardMarkerText`, `AnnouncementContainer`, `AnnouncementTitleText`, `AnnouncementSubtitleText` | `LevelUpWidgetClass` |
| **HUD** | `UPlayerHealthBarWidget` | `UPlayerHUDWidget` | `NativeDestruct` | `HealthBar` (`UProgressBar`) | — |
| **HUD** | `UPlayerExpBarWidget` | `UPlayerHUDWidget` | `NativeDestruct` | `LevelText`, `ExpBar` | — |
| **HUD** | `UPetSelectionWidget` | `UPlayerHUDWidget` | `NativeOnInitialized` (Super only) | `PetVerticalBox` (`UVerticalBox`) | `PetStatusWidgetClass` |
| **HUD** | `UPetStatusWidget` | `UPetSelectionWidget` | `NativeOnInitialized` | `PetSelectButton`, `PetIconImage`, `PetNameText` | — |
| **Pet Detail** | `UPetDetailWidget` | `UPlayerHUDWidget` | `NativeOnInitialized` *(missing `Super`)* | `PetItemWidget`, `PetStatWidget` | — |
| **Pet Detail** | `UPetStatWidget` | `UPetDetailWidget` | `NativeOnInitialized` (builds 16 stat rows in `WidgetTree`) | `StatGridPanel` (`UGridPanel`) | `FontSize` (`int32 = 14`) |
| **Pet Detail** | `UPetItemWidget` | `UPetDetailWidget` | `NativeOnInitialized`, `NativeDestruct` | `PetWeaponSlotWidget`, `PetItemTooltipWidget`, `ItemGrid` (`UUniformGridPanel`) | `PetItemSlotWidgetClass` |
| **Pet Detail** | `UPetItemSlotWidget` | `UPetItemWidget`, `UItemStoreEntryWidget` | `NativeOnInitialized`, `NativeDestruct` | `ItemButton`, `ItemImage` | — |
| **Shared** | `UPetItemTooltipWidget` | `UPetItemWidget`, `UItemStoreWidget` | None | `ItemNameText`, `ItemDescriptionText`, `ItemEffectText` *(unused in C++)* | — |
| **Level Up** | `ULevelUpRewardWidget` | `UPlayerHUDWidget` (Z=100) | `NativeOnInitialized` *(missing `Super`)*, `NativeDestruct` | `RewardBackgroundImage`, `DescriptionText`, `ExitButton`, `PetListBox`, `ItemListBox` | `PetEntryWidgetClass`, `ItemEntryWidgetClass` |
| **Level Up / Store** | `UPetEntryWidget` | `ULevelUpRewardWidget`, `UItemStoreWidget` | `NativeDestruct`; button bound in `InitializeWithPetData` | `PetBoxBorder`, `PetIconImage`, `PetNameText`, `PetSelectButton` | — |
| **Level Up** | `UItemEntryWidget` | `ULevelUpRewardWidget` | Button bound in `InitializeWithItemData` | `ItemBoxBorder`, `ItemIconImage`, `ItemNameText`, `ItemDescriptionText`, `ItemSelectButton` | — |
| **Store** | `UItemStoreWidget` | `ADefaultPlayerController` (Z=50) | `NativeOnInitialized`, `NativeDestruct` (`Shutdown`) | `PetListBox`, `TitleText`, `GoldText`, `ItemHorizontalBox`, `RerollButton`, `CloseButton`, `ItemTooltipWidget` | `PetEntryWidgetClass`, `EntryWidgetClass` |
| **Store** | `UItemStoreEntryWidget` | `UItemStoreWidget` | `NativeOnInitialized` | `SelectionBorder`, `ItemSlotWidget`, `PriceText`, `PurchaseButton` | — |
| **Game Over** | `UGameOverWidget` | `UPlayerHUDWidget` | `NativeOnInitialized`, `NativeDestruct` | `ExitDescriptionText`, `ExitButton` | — |
| **Game Over** | `UGameStatusWidget` | `UPlayerHUDWidget` | `NativeDestruct` | `GameStatusList` (`UVerticalBox`); `BindWidgetOptional`: `RunSummaryText` (`UTextBlock`) | `GameStatusRowWidgetClass` |
| **Game Over** | `UGameStatusRowWidget` | `UGameStatusWidget` | None | `Icon`, `Name`, `TotalCount`, `TotalDamage`; `BindWidgetOptional`: `BreakdownList` (`UVerticalBox`), `BreakdownSummaryText` (`UTextBlock`) | — |

---

## 3. Execution and Data Flow by Screen

1. **Lobby (`ULobbyWidget` → `ULobbyPetSelectionWidget` → `ULobbyPetEntryWidget`):**
   - `ULobbyPetSelectionWidget::NativeConstruct` populates cards from `UItemPoolSubsystem::GetPetRowNames()`, synchronously loading `Row.PetIcon` and disabling cards with invalid `RowName` or null `PetBaseDataAsset`.
   - Card click → `UBornToEndureGameInstance::SelectStarterPet(RowName)` → `OnPetSelectionChanged` → `ULobbyWidget::RefreshStartButton` enables `StartButton`.
   - `StartButton` click → `ALobbyPlayerController::TravelToGameplayLevel()`. See [Game Flow and Session](./GameFlowAndSession.md).
2. **Gameplay HUD & Pet Detail (`UPlayerHUDWidget`):**
   - Initialized by `ADefaultPlayerController::SetUpPlayerHUDWidget` / `SetUpDelegates` via `InitializeWidget(PlayerCharacter)` (note: `OnPossess` also invokes `SetUpDelegates()`, which can re-invoke `InitializeWidget` on re-possession).
   - Subscribes `this` to `UPetManagerComponent::OnPetAdded`, `OnPetRemoved`, and `UPetSelectionWidget::OnPetSelected`, and binds `UPetManagerComponent::OnPetItemReceived` directly to `PetDetailWidget` (`&UPetDetailWidget::UpdatePetDetail`).
   - Tab key (`HandleTabToggleInput`) toggles `PetDetailWidget` visibility (`IsPetDetailVisible()`) and switches `ADefaultPlayerController` between `SetGameAndUIInputMode(HUD, true, false, true)` and `SetGameInputMode()`.
   - Selecting a Pet in `UPetSelectionWidget` updates `UPetDetailWidget` (`UPetStatWidget` displays 16 `EPetStatType` rows; `UPetItemWidget` displays equipped weapon slot + owned stat item slots and tooltip), remaining independent from `UPetManagerComponent::SelectedSlot` so command selection does not change detail, store, or reward targets.
   - **Read-only Pet Command HUD & Guard Markers (P08):** `RefreshCommandHUDFromSnapshots()` builds `CombatSlotSnapshots`, `GuardMarkerSnapshots`, `LatestCommandResultSnapshots`, and `DisplayedFocusSummary` without mutating simulation state, updating optional `BindWidgetOptional` text blocks or a programmatic `FallbackCommandOverlayBox` inside `RootCanvasPanel` when Designer text blocks are unbound. `NativeTick` draws Guard world markers (`DrawDebugSphere`), cleared with `UnbindCommandDelegates()` in `InitializeWidget` and `NativeDestruct`. `ActiveLevelUpWidget` tracks open reward UI via `IsLevelUpRewardOpen()`.
   - **Reusable Event Announcement Banner (C01):** Subscribes to `ABornToEndureGameModeBase::OnGameAnnouncement` in `InitializeWidget` (unbound in `UnbindCommandDelegates`/`NativeDestruct`) and renders title/subtitle into `BindWidgetOptional` widgets or a programmatic `FallbackAnnouncementBox` inside `RootCanvasPanel`, auto-hiding via `AnnouncementTimerHandle` (cleared on `HideAnnouncement` and `NativeDestruct`).
   - **EXP Bar Initial Sync (C01):** `UPlayerExpBarWidget::InitializeWidget` unbinds any prior component, subscribes to `OnChangeExpDelegate` and `OnLevelUpDelegate`, and immediately refreshes EXP percent and Level text.
3. **Level-Up Reward (`ULevelUpRewardWidget`):**
   - Opened by `UPlayerHUDWidget::ShowLevelUpWidget(FLevelUpDataBundle)` at ZOrder `100`, auto-selecting the first Pet and first item and requesting `SetUIInputMode(this, true)`.
   - Clicking `ExitButton` (confirm/claim button):
     - **Weapon item (async):** Calls `UPetItemComponent::RequestWeaponPreparation(RowName, WeakThis -> CompleteRewardClaim)`. Changing selection or `NativeDestruct` cancels the pending request via `CancelPendingReward()`. On completion, re-validates `RequestId`, `bPrepared`, `!bRewardClaimed`, `IsInViewport()`, and matching selections, then commits via `UPetManagerComponent::TryGivePreparedWeaponToPet` under `TGuardValue(bRewardInProgress, true)`.
     - **Stat item (sync):** Commits via `UPetManagerComponent::TryGiveItemToPet` under `bRewardInProgress`.
     - On success: sets `bRewardClaimed = true`, calls `PC->SetGameInputMode()`, and calls `RemoveFromParent()`. On failure: stays open and updates `DescriptionText`.
4. **Merchant Store (`UItemStoreWidget` → `UItemStoreEntryWidget`):**
   - Owned and driven by `ADefaultPlayerController` (see [Player and Progression](./PlayerAndProgression.md)).
   - Displays player Gold (`BindCurrency` → `OnGoldChanged`), owned Pets (`UPetEntryWidget`, no auto-select), up to 3 offers (`UItemStoreEntryWidget`), and hover/click tooltip (`UPetItemTooltipWidget`).
   - All business logic (reroll, Pet selection, async purchase, gold deduction, close) delegates back to `ADefaultPlayerController`.
5. **Game Over & Damage Breakdown (`UGameOverWidget`, `UGameStatusWidget`, `UGameStatusRowWidget`):**
   - Both subscribe to `UPlayerHealthComponent::OnPlayerDeath` (`UGameStatusWidget` holds `TWeakObjectPtr` references to `UPlayerHealthComponent` and `ACombatPlayerState` and unbinds prior delegates on re-init and `NativeDestruct`).
   - `UGameOverWidget::OnGameOver` shows the panel and switches to `SetUIInputMode(this, true)`; `ExitButton` calls `ADefaultPlayerController::TravelToLobbyLevel()`.
   - `UGameStatusWidget::UpdateGameStatus` reads `ACombatPlayerState::GetSortedPetInstanceCombatStats()` (sorted descending by total damage, then kills, then ordinal), updates optional `RunSummaryText` with total run kills and damage, resolves each Pet's icon via `UItemPoolSubsystem::GetPetDataRowByID`, appends `#1`/`#2` ordinals when multiple instances share a species, and populates `UGameStatusRowWidget::InitializeWithPetStats` (showing kills, total damage, and descending per-source breakdown rows tagged by `Weapon`, `ActiveSkill`, `WeaponEffect`, and `StatusEffect` in `BreakdownList` or programmatic `BreakdownSummaryText` fallback). When only legacy `GetPetDamageStats()` data is present, it falls back cleanly to `InitializeWidget`. `/Game/UI/GameOver/WBP_GameStatusWidget` wires `RunSummaryText` + `ScrollBox_0` -> `GameStatusList`, and `/Game/UI/GameOver/WBP_GameStatusRowWidget` wires `BreakdownList`.

---

## 4. Lifecycle and Observed Caveats (Read-Only Facts)

- **Missing `Super::NativeOnInitialized()`:** Both `UPetDetailWidget::NativeOnInitialized` and `ULevelUpRewardWidget::NativeOnInitialized` omit `Super::NativeOnInitialized()`.
- **Async icon load cancellation bug:** In `UPetStatusWidget::SetPetIconImage` and `UItemEntryWidget::SetItemIconImage`, if `TextureLoadingHandle` is already active, the branch cancels the previous handle and returns without starting the new request; `OnIconsLoaded` calls `TextureLoadingHandle->CancelHandle()` unchecked, and neither cancels in `NativeDestruct`. (`UPetItemSlotWidget` and `UPetEntryWidget` do cancel in `NativeDestruct`.)
- **Lifecycle/cleanup asymmetries:**
  - `UPlayerHUDWidget` implements `NativeDestruct` and `UnbindCommandDelegates()` to unbind P08 command/Focus/Pet delegates (`OnPetCommandSelectionChanged`, `OnPetCommandDispatched`, `OnPetCommandFocusChanged`, `APetCompanionCharacter::OnPetCommandResults`, `APetCompanionCharacter::OnPetLifeStateChanged`), while legacy `UPetManagerComponent` (`OnPetAdded`, `OnPetRemoved`, `OnPetItemReceived`) and `UPetSelectionWidget::OnPetSelected` binds still lack explicit unbinding in `NativeDestruct`. Multiple level-ups can stack multiple `ULevelUpRewardWidget` instances.
  - `UGameOverWidget` binds `ExitButton->OnClicked` in `NativeOnInitialized` (once) but unbinds it in `NativeDestruct` (every removal from viewport).
  - `UPetItemWidget` never clears `PetWeaponSlotWidget` when switching to a weaponless Pet, does not check `bIsHovered` in `HandleItemSlotHovered` (unconditionally calling `UpdateTooltip` on both hover and unhover and never hiding `PetItemTooltipWidget`), and does not unbind dynamically created stat slots before `ClearChildren()`.
  - `UPetStatWidget::AddStatRow` calls `GetFont()`/`SetFont()` on `LabelTextBlock`/`ValueTextBlock` before null-checking them.
  - Several widgets hold raw non-`UPROPERTY()` pointers to UObjects (`UPlayerExpBarWidget::PlayerExperienceComp`, `UGameOverWidget::PlayerHealthComp`, `UItemEntryWidget::ParentWidget`, `ULevelUpRewardWidget::SelectedPetWidget`/`SelectedItemWidget`, and non-`UPROPERTY` `TObjectPtr` `UPlayerHealthBarWidget::PlayerHealthComp`). (`UGameStatusWidget` was migrated to `TWeakObjectPtr`.)

---

## 5. Delegates and Events

Canonical 9-field contracts for all 10 UI-declared delegates. Reconciled in [Delegate Index](../Reference/DelegateIndex.md).

### `ULobbyPetSelectionWidget::FOnLobbyPetSelectionChanged` / `OnPetSelectionChanged`
- **Identity and type:** Native multicast delegate, `ULobbyPetSelectionWidget::FOnLobbyPetSelectionChanged`, member `OnPetSelectionChanged`.
- **Declaration and owner:** `Source/BornToEndure/UI/LobbyPetSelectionWidget.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `ULobbyPetSelectionWidget`.
- **Exact signature:** `void(FName)` *(selected Pet row name)*.
- **Purpose:** Notifies `ULobbyWidget` that starter Pet selection changed so `StartButton` enable state can refresh.
- **Emission/invocation:** `ULobbyPetSelectionWidget::HandlePetEntryClicked` (`LobbyPetSelectionWidget.cpp`), only after `GameInstance->SelectStarterPet(RowName)` succeeds.
- **Binding and receiver:** `ULobbyWidget::NativeConstruct` (`UI/LobbyWidget.cpp`) via `AddUObject(this, &ULobbyWidget::RefreshStartButton)`.
- **Unbinding and lifetime:** `ULobbyWidget::NativeDestruct` calls `PetSelectionWidget->OnPetSelectionChanged.RemoveAll(this)`.
- **Downstream effect:** Enables/disables `ULobbyWidget::StartButton`.
- **Evidence/status:** Source-confirmed.

### `ULobbyPetEntryWidget::FOnLobbyPetEntryClicked` / `OnPetClicked`
- **Identity and type:** Native multicast delegate, `ULobbyPetEntryWidget::FOnLobbyPetEntryClicked`, member `OnPetClicked`.
- **Declaration and owner:** `Source/BornToEndure/UI/LobbyPetEntryWidget.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `ULobbyPetEntryWidget`.
- **Exact signature:** `void(FName)` *(Pet row name)*.
- **Purpose:** Reports starter Pet card clicks to the parent lobby list.
- **Emission/invocation:** `ULobbyPetEntryWidget::HandlePetButtonClicked` (`LobbyPetEntryWidget.cpp`), when `!PetRowName.IsNone()`.
- **Binding and receiver:** `ULobbyPetSelectionWidget::BuildPetList` (`LobbyPetSelectionWidget.cpp`) via `AddUObject(this, &ULobbyPetSelectionWidget::HandlePetEntryClicked)`.
- **Unbinding and lifetime:** `ULobbyPetSelectionWidget::NativeDestruct` calls `Entry->OnPetClicked.RemoveAll(this)` for each child before clearing.
- **Downstream effect:** Selects starter Pet in `UBornToEndureGameInstance` and emits `OnPetSelectionChanged`.
- **Evidence/status:** Source-confirmed.

### `UPetSelectionWidget::FOnPetSelected` / `OnPetSelected`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), class-scoped type `UPetSelectionWidget::FOnPetSelected`, member `OnPetSelected`. *(Distinct from global `FOnPetSelected` in `PetEntryWidget.h`.)*
- **Declaration and owner:** `Source/BornToEndure/UI/PetSelectionWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPetSelectionWidget`.
- **Exact signature:** `void(APetCompanionCharacter* SelectedPet)`
- **Purpose:** Forwards HUD Pet-list clicks to `UPlayerHUDWidget` to switch the active `UPetDetailWidget` target.
- **Emission/invocation:** `UPetSelectionWidget::HandlePetStatusSelected` (`UI/PetSelectionWidget.cpp`).
- **Binding and receiver:** `UPlayerHUDWidget::InitializeWidget` (`UI/PlayerHUDWidget.cpp`) via `AddDynamic(this, &UPlayerHUDWidget::HandlePetSelected)`.
- **Unbinding and lifetime:** **No explicit unbinding** in `UPlayerHUDWidget`.
- **Downstream effect:** Calls `PetDetailWidget->UpdatePetDetail(InSelectedPet)`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `UPetStatusWidget::FOnPetStatusSelected` / `OnPetStatusSelected`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPetStatusWidget::FOnPetStatusSelected`, member `OnPetStatusSelected`.
- **Declaration and owner:** `Source/BornToEndure/UI/PetStatusWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPetStatusWidget`.
- **Exact signature:** `void(APetCompanionCharacter* SelectedPet)`
- **Purpose:** Reports clicks on an individual HUD Pet status card.
- **Emission/invocation:** `UPetStatusWidget::HandlePetSelectButtonClicked` (`UI/PetStatusWidget.cpp`), passing `PetCharacter.Get()`.
- **Binding and receiver:** `UPetSelectionWidget::InitializeWidget` (`UI/PetSelectionWidget.cpp`) via `AddDynamic(this, &UPetSelectionWidget::HandlePetStatusSelected)`.
- **Unbinding and lifetime:** **No explicit unbinding**; child widgets are removed via `PetVerticalBox->ClearChildren()` on rebuild.
- **Downstream effect:** Re-emits via `UPetSelectionWidget::OnPetSelected`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `UPetItemSlotWidget::FOnItemSlotHovered` / `OnItemSlotHovered`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPetItemSlotWidget::FOnItemSlotHovered`, member `OnItemSlotHovered`.
- **Declaration and owner:** `Source/BornToEndure/UI/PetItemSlotWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams`), owned by `UPetItemSlotWidget`.
- **Exact signature:** `void(const FItemDataHandle& ItemDataHandle, bool bIsHovered)`
- **Purpose:** Notifies Pet Detail or Store entry widgets when an item slot is hovered or unhovered to show/hide tooltips.
- **Emission/invocation:** `UPetItemSlotWidget::OnItemButtonHovered` (`true`) and `OnItemButtonUnhovered` (`false`) (`UI/PetItemSlotWidget.cpp`).
- **Binding and receiver:**
  1. `UPetItemWidget::NativeOnInitialized` (weapon slot) and `UpdateOwnedItems` (stat slots) (`UI/PetItemWidget.cpp`) via `AddDynamic(this, &UPetItemWidget::HandleItemSlotHovered)`.
  2. `UItemStoreEntryWidget::NativeOnInitialized` (`UI/ItemStoreEntryWidget.cpp`) via `AddDynamic(this, &UItemStoreEntryWidget::HandleHover)`.
- **Unbinding and lifetime:** `UPetItemWidget::NativeDestruct` calls `PetWeaponSlotWidget->OnItemSlotHovered.RemoveAll(this)`. Dynamic stat slots and `UItemStoreEntryWidget` have **no explicit unbinding**.
- **Downstream effect:** Updates `UPetItemTooltipWidget` directly (in `UPetItemWidget`) or re-emits `UItemStoreEntryWidget::OnItemHovered`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `UPetItemSlotWidget::FOnItemSlotClicked` / `OnItemSlotClicked`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `UPetItemSlotWidget::FOnItemSlotClicked`, member `OnItemSlotClicked`.
- **Declaration and owner:** `Source/BornToEndure/UI/PetItemSlotWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPetItemSlotWidget`.
- **Exact signature:** `void(const FItemDataHandle& ItemDataHandle)`
- **Purpose:** Reports clicks on an item slot icon.
- **Emission/invocation:** `UPetItemSlotWidget::OnItemButtonClicked` (`UI/PetItemSlotWidget.cpp`).
- **Binding and receiver:** `UItemStoreEntryWidget::NativeOnInitialized` (`UI/ItemStoreEntryWidget.cpp`) via `AddDynamic(this, &UItemStoreEntryWidget::HandleItemClicked)`.
- **Unbinding and lifetime:** **No explicit unbinding**.
- **Downstream effect:** Triggers `UItemStoreEntryWidget::OnItemHovered.Broadcast(Index, Handle, true)` to pin/show tooltip details.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `::FOnPetSelected` / `UPetEntryWidget::OnPetSelectedDelegate`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), global-scope type `FOnPetSelected`, member `UPetEntryWidget::OnPetSelectedDelegate`. *(Distinct from `UPetSelectionWidget::FOnPetSelected`.)*
- **Declaration and owner:** `Source/BornToEndure/UI/PetEntryWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UPetEntryWidget`.
- **Exact signature:** `void(APetCompanionCharacter* SelectedPet)`
- **Purpose:** Reports Pet selection clicks in both Level-Up Reward and Merchant Store screens.
- **Emission/invocation:** `UPetEntryWidget::OnPetSelectButtonClicked` (`UI/PetEntryWidget.cpp`), when `IsValid(SelectedPet)` (also invoked programmatically by `ULevelUpRewardWidget` to auto-select the first Pet).
- **Binding and receiver:**
  1. `ULevelUpRewardWidget::InitializeWithLevelUpData` (`UI/LevelUpRewardWidget.cpp`) via `AddDynamic(this, &ULevelUpRewardWidget::HandlePetSelected)`.
  2. `UItemStoreWidget::DisplayPets` (`UI/ItemStoreWidget.cpp`) via `AddUniqueDynamic(this, &UItemStoreWidget::HandlePetSelected)`.
- **Unbinding and lifetime:** `UItemStoreWidget::ClearPets` calls `Entry->OnPetSelectedDelegate.RemoveAll(this)` (invoked on `DisplayPets`, `Shutdown`, `NativeDestruct`). `ULevelUpRewardWidget` has **no explicit unbinding**.
- **Downstream effect:** Sets target Pet in `ULevelUpRewardWidget` (cancelling pending weapon prep) or calls `ADefaultPlayerController::SelectStorePet`.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `::FOnItemSelected` / `UItemEntryWidget::OnItemSelectedDelegate`
- **Identity and type:** Dynamic multicast delegate (no `UPROPERTY(BlueprintAssignable)`), type `FOnItemSelected`, member `UItemEntryWidget::OnItemSelectedDelegate`.
- **Declaration and owner:** `Source/BornToEndure/UI/ItemEntryWidget.h` (`DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam`), owned by `UItemEntryWidget`.
- **Exact signature:** `void(const FItemDataHandle& SelectedItem)`
- **Purpose:** Reports item card selection clicks in the Level-Up Reward widget.
- **Emission/invocation:** `UItemEntryWidget::OnItemSelectButtonClicked` (`UI/ItemEntryWidget.cpp`; also invoked programmatically for first-card auto-selection).
- **Binding and receiver:** `ULevelUpRewardWidget::InitializeWithLevelUpData` (`UI/LevelUpRewardWidget.cpp`) via `AddDynamic(this, &ULevelUpRewardWidget::HandleItemSelected)`.
- **Unbinding and lifetime:** **No explicit unbinding**.
- **Downstream effect:** Updates `ULevelUpRewardWidget::SelectedItem` and cancels any pending async weapon preparation.
- **Evidence/status:** Source-confirmed (C++ only; not `BlueprintAssignable`).

### `FStorePurchaseRequested` / `UItemStoreEntryWidget::OnPurchaseRequested`
- **Identity and type:** Native multicast delegate, type `FStorePurchaseRequested`, member `UItemStoreEntryWidget::OnPurchaseRequested`.
- **Declaration and owner:** `Source/BornToEndure/UI/ItemStoreEntryWidget.h` (`DECLARE_MULTICAST_DELEGATE_OneParam`), owned by `UItemStoreEntryWidget`.
- **Exact signature:** `void(int32)` *(offer slot index)*.
- **Purpose:** Requests purchase of a specific unsold store slot.
- **Emission/invocation:** `UItemStoreEntryWidget::HandlePurchase` (`UI/ItemStoreEntryWidget.cpp`), guarded by `!bSold`.
- **Binding and receiver:** `UItemStoreWidget::DisplayOffers` (`UI/ItemStoreWidget.cpp`) via `AddUObject(this, &UItemStoreWidget::HandlePurchase)`.
- **Unbinding and lifetime:** `UItemStoreWidget::ClearEntries` calls `Entry->OnPurchaseRequested.RemoveAll(this)` (on `DisplayOffers`, `Shutdown`, `NativeDestruct`).
- **Downstream effect:** Calls `ADefaultPlayerController::PurchaseStoreItem(Index)`.
- **Evidence/status:** Source-confirmed.

### `FStoreItemHovered` / `UItemStoreEntryWidget::OnItemHovered`
- **Identity and type:** Native multicast delegate, type `FStoreItemHovered`, member `UItemStoreEntryWidget::OnItemHovered`.
- **Declaration and owner:** `Source/BornToEndure/UI/ItemStoreEntryWidget.h` (`DECLARE_MULTICAST_DELEGATE_ThreeParams`), owned by `UItemStoreEntryWidget`.
- **Exact signature:** `void(int32, const FItemDataHandle&, bool)` *(offer index, item handle, hovered state)*.
- **Purpose:** Updates the shared store tooltip and selection highlight when an offer slot is hovered or clicked (note: `UItemStoreWidget::HandleHover` immediately returns on `bHovered == false`, so tooltip and highlight persist until another slot is hovered/clicked or `ClearEntries()` hides `ItemTooltipWidget`).
- **Emission/invocation:** `UItemStoreEntryWidget::HandleHover` (`bHovered`) and `HandleItemClicked` (`true`) (`UI/ItemStoreEntryWidget.cpp`).
- **Binding and receiver:** `UItemStoreWidget::DisplayOffers` (`UI/ItemStoreWidget.cpp`) via `AddUObject(this, &UItemStoreWidget::HandleHover)`.
- **Unbinding and lifetime:** `UItemStoreWidget::ClearEntries` calls `Entry->OnItemHovered.RemoveAll(this)`.
- **Downstream effect:** On `bHovered == true`, updates `UItemStoreWidget::ItemTooltipWidget` and entry border highlight.
- **Evidence/status:** Source-confirmed.

### Engine & Cross-System Delegate Usages in UI
- **`UButton::OnClicked` / `OnHovered` / `OnUnhovered`:** Bound on 10 widgets (11 buttons: `ULobbyWidget`, `ULobbyPetEntryWidget`, `UPetStatusWidget`, `UPetItemSlotWidget`, `ULevelUpRewardWidget`, `UPetEntryWidget`, `UItemEntryWidget`, `UItemStoreWidget` [`RerollButton` + `CloseButton`], `UItemStoreEntryWidget`, `UGameOverWidget`). Explicitly unbound in `NativeDestruct` only on `ULobbyWidget` and `UGameOverWidget`.
- **`FStreamableDelegate::CreateUObject` (`OnIconsLoaded`):** Used for async icon loads in `UPetStatusWidget`, `UPetItemSlotWidget`, `UPetEntryWidget`, and `UItemEntryWidget`.
- **Cross-system subscriptions:** `UPlayerHUDWidget::InitializeWidget` binds `this` to `UPetManagerComponent` (`OnPetAdded`, `OnPetRemoved`, `OnPetCommandSelectionChanged`, `OnPetCommandDispatched`), `ADefaultPlayerController::OnPetCommandFocusChanged`, and owned `APetCompanionCharacter` (`OnPetCommandResults`, `OnPetLifeStateChanged`), plus binds `PetDetailWidget` to `UPetManagerComponent::OnPetItemReceived`; `UPlayerHealthBarWidget`, `UGameOverWidget`, `UGameStatusWidget` subscribe to `UPlayerHealthComponent`; `UPlayerExpBarWidget` and `UItemStoreWidget` subscribe to `UPlayerExperienceComponent`. P08 command/Focus/Pet delegates are explicitly unbound in `UPlayerHUDWidget::InitializeWidget` and `NativeDestruct`. See [Delegate Index](../Reference/DelegateIndex.md).

---

## 6. Validation and Limitations

- **Automated/PIE verification:** P08 Automation and PIE tests (`BornToEndure.PetAI.P08.T08b.GuardMarkerLifecycle`, `T08c.InputIsolationAndAssets`, `P08.PIE.T08a_SelectionAndSkillKeys`, `PIE.T08b_GuardMarkerLifecycle`, `PIE.T08c_InputIsolationAndHUD`, `PIE.T08g_FocusAttackIndependence`) verify read-only HUD snapshots, Guard marker lifecycle cleanup, and UI focus isolation (`Store`, `PetDetail`, `LevelUpReward`, Slate `SEditableText`) under `-NullRHI` (`Saved/Logs/P08_Tests.log`).
- **Unverified in Designer / live rendering:** All `WBP_*.uasset` Widget Blueprint trees, Designer styling, Z-order visual layering, and Designer slot compliance remain uninspected in UMG Designer (`WBP_PlayerHUDWidget` binary was kept untouched). Interactive P08 Editor PIE verification (viewport HUD/Guard markers and shop/detail/reward selection regression) was confirmed complete by the user on 2026-12-07 KST (`-NullRHI` does not verify visual layout or interactive input).
