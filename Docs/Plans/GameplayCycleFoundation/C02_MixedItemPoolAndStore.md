# C02 — Mixed Item Pool and Merchant Store Stat Support

> **Plan Index:** [INDEX.md](INDEX.md) · **Architecture:** [Architecture.md](Architecture.md)

## 1. Objective

Unblock `DT_StatItem` participation in both Level-Up rewards and the Merchant Store so players can naturally acquire stat items, build tag synergies (`DA_Synergy_*`), and trigger conditional `ActiveSkillOverride` transitions during a normal gameplay cycle.

---

## 2. Planned Changes

### 2.1 `FStatItemDataRow` & `UItemPoolSubsystem`
- **Files:** `Source/BornToEndure/Data/DataTableRow/StatItemDataRow.h`, `Source/BornToEndure/Subsystem/ItemPoolSubsystem.{h,cpp}`
- Add `UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item|Debug") bool bDebugOnly = false;` to `FStatItemDataRow` (mirrors `FWeaponItemDataRow::bDebugOnly`, backward-compatible default `false`).
- Mark `StatDataTable` and `WeaponDataTable` as `UPROPERTY(Transient) TObjectPtr<UDataTable>` for GC safety.
- Fix `InitializeItemPoolSubsystem(..., 0)`: `StatItemDataList.Reset()` before populating, filter out rows with `bDebugOnly == true` or invalid `ItemID` (keep full `StatDataTable` accessible via `GetStatItemDataRowByID`).
- Implement mixed sampling:
  - `GetRandomItemData(int32 Count)`: draws up to `Count` unique items across valid non-debug `StatItemDataList` + `WeaponItemDataList` (no duplicate row within one draw).
  - Keep `GetRandomWeaponItemData(int32 Count)` intact for callers/tests requiring weapon-only draws, and add `GetRandomStoreItemData(int32 Count)` (or reuse `GetRandomItemData` filtered by `ItemCost >= 0`).

### 2.2 Merchant Store Stat + Weapon Transactions (`ADefaultPlayerController`)
- **Files:** `Source/BornToEndure/Core/DefaultPlayerController.{h,cpp}`
- Replace `TArray<FName> StoreItemIDs` with `TArray<FItemDataHandle> StoreOffers` (same index alignment with `StoreSold`).
- `RerollStoreItems()`:
  - Require at least one valid table (`WeaponDataTable` or `StatDataTable`).
  - Draw `StoreOfferCount` mixed handles (`Stat` + `Weapon`), validate each via `GetItemDataRowByID(Handle.ItemType, Handle.ItemRowName)` and `Row->ItemCost >= 0`.
  - Pass `Offers` and `Prices` to `ItemStoreWidgetInstance->DisplayOffers(...)` (existing `UItemStoreEntryWidget`, `UPetItemSlotWidget`, and `UPetItemTooltipWidget` already support both `EItemType::Stat` and `EItemType::Weapon`).
- `PurchaseStoreItem(int32 Index)`:
  - If `Offer.ItemType == EItemType::Weapon`: retain existing async `RequestWeaponPreparation` → `CompleteStorePurchase` → `TrySpendGoldForPurchase` → `TryGivePreparedWeaponToPet` flow unchanged.
  - If `Offer.ItemType == EItemType::Stat`:
    1. Revalidate `bStoreOpen`, `!bStorePurchaseInProgress`, `!StoreSold[Index]`, owned ready `SelectedStorePet`, valid `FStatItemDataRow`, `Row->ItemCost >= 0`, and `PlayerExpComp->GetCurrentGold() >= Row->ItemCost`.
    2. Call `CancelPendingStorePurchase()` so an in-flight weapon prep cannot race with the stat purchase.
    3. Under `TGuardValue<bool>(bStorePurchaseInProgress, true)`, execute `PlayerExpComp->TrySpendGoldForPurchase(Row->ItemCost, ...)`: set `StoreSold[Index] = true`, invoke `PetManager->TryGiveItemToPet(Pet, Offer)`, and revert `StoreSold[Index] = false` if `TryGiveItemToPet` returns `false` (automatically refunding gold and preserving concurrent kill gold).
    4. On success, call `ItemStoreWidgetInstance->MarkSold(Index)`.

### 2.3 Level-Up Stat Reward Path (`ULevelUpRewardWidget`)
- **Files:** `Source/BornToEndure/UI/LevelUpRewardWidget.cpp` (verify & harden if needed)
- Verify existing `EItemType::Stat` branch in `ExitButtonClicked()`: calls `Manager->TryGiveItemToPet(SelectedPet, SelectedItem)`, keeps widget open on failure, closes and restores game input on success, and cancels any pending weapon prep when switching selection.

---

## 3. Focused Verification Criteria

- **Automation (`NullRHI`):**
  1. `UItemPoolSubsystem`: re-initializing Stat table does not duplicate entries; `bDebugOnly` stat rows are excluded from random draws but remain readable via `GetStatItemDataRowByID`; `GetRandomItemData` returns valid mixed `Stat` and `Weapon` handles without duplicates.
  2. Store transactions: Stat purchase deducts exact gold, marks slot sold, adds item to Pet, and triggers `UPetItemComponent` stat/synergy recalculation; failed stat delivery (invalid/unowned Pet or invalid modifier) refunds 100% gold and leaves `StoreSold == false`; clicking a Stat item cancels a pending Weapon prep; existing Weapon purchase tests remain green.
  3. Synergy activation: granting Stat items through the mixed pool activates matching `DA_Synergy_*` and triggers `ActiveSkillOverride`.
- **Docs to sync:** `Docs/Systems/PlayerAndProgression.md`, `Docs/Reference/DataAndAssetContracts.md`.
