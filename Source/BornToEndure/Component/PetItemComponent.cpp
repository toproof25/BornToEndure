/**
 * @file PetItemComponent.cpp
 * @brief Pet의 소유 아이템과 아이템이 부여하는 스탯 및 시너지를 관리합니다.
 */
#include "Component/PetItemComponent.h"
#include "Algo/Count.h"
#include "Component/PetStatComponent.h"
#include "Data/PetItemDataAsset.h"
#include "Data/PetSynergyDataAsset.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Engine/AssetManager.h"

#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"

#include "Component/PetCombatComponent.h"
#include "Item/Weapon/BaseWeapon.h"

#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/ItemPoolSubsystem.h"



UPetItemComponent::UPetItemComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UPetItemComponent::BeginPlay()
{
    Super::BeginPlay();
    LoadSynergyDataAsync();
}

bool UPetItemComponent::TryAddStarterWeapon(FItemDataHandle ItemData)
{
	FGuid InstanceId;
	return ItemData.ItemType == EItemType::Weapon && TryAddItem(ItemData, InstanceId);
}

void UPetItemComponent::RebuildOwnedItems()
{
	OwnedItems = OwnedStatItems;
	if (EquippedWeaponItem.IsSet())
	{
		OwnedItems.Add(EquippedWeaponItem.GetValue());
	}
}

bool UPetItemComponent::TryAddItem(FItemDataHandle ItemData, FGuid& OutInstanceId)
{
	OutInstanceId.Invalidate();
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UItemPoolSubsystem* Items = GameInstance ? GameInstance->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr;
	UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (bItemMutationInProgress || !IsValid(Pet) || Pet->IsActorBeingDestroyed() || !Pet->HasAuthority()
		|| !Items || !Stats || Stats->IsApplyingModifiers() || !Combat || ItemData.ItemRowName.IsNone())
	{
		UE_LOG(LogTemp, Warning, TEXT("[UPetItemComponent] [P02][TryAddItem] 요청 거부 Pet=%s 행=%s"), *GetNameSafe(Pet), *ItemData.ItemRowName.ToString());
		return false;
	}
	TGuardValue<bool> MutationGuard(bItemMutationInProgress, true);
	FPetItemInstance NewInstance;
	NewInstance.InstanceId = FGuid::NewGuid();
	NewInstance.ItemDataHandle = ItemData;
	TArray<FStatModifier> Modifiers;
	ABaseWeapon* Candidate = nullptr;
	switch (ItemData.ItemType)
	{
	case EItemType::Stat:
	{
		const FStatItemDataRow* Row = Items->GetStatItemDataRowByID(ItemData.ItemRowName);
		if (!Row)
		{
			return false;
		}
		Modifiers = Row->StatModifiers;
		for (const FStatModifier& Mod : Modifiers)
		{
			if (!FMath::IsFinite(Mod.Value) || (!StaticEnum<EPetStatType>()->IsValidEnumValue(static_cast<int64>(Mod.StatType))
				|| static_cast<int64>(Mod.StatType) == StaticEnum<EPetStatType>()->GetMaxEnumValue())
				|| (!StaticEnum<EStatModifierType>()->IsValidEnumValue(static_cast<int64>(Mod.ModType))
				|| static_cast<int64>(Mod.ModType) == StaticEnum<EStatModifierType>()->GetMaxEnumValue()))
			{
				UE_LOG(LogTemp, Warning, TEXT("[UPetItemComponent] [P02][TryAddItem] 수정자 거부 행=%s"), *ItemData.ItemRowName.ToString());
				return false;
			}
		}
		NewInstance.SynergyTags = Row->SynergyTags;
		break;
	}
	case EItemType::Weapon:
	{
		const FWeaponItemDataRow* Row = Items->GetWeaponItemDataRowByID(ItemData.ItemRowName);
		if (!Row)
		{
			return false;
		}
		UPetWeaponItemDataAsset* Data = Row->WeaponItemDataAsset.LoadSynchronous();
		if (!IsValid(Data))
		{
			return false;
		}
		NewInstance.SynergyTags = Data->SynergyTags;
		Candidate = Combat->PrepareWeapon(*Row);
		if (!IsValid(Candidate))
		{
			return false;
		}
		break;
	}
	default:
		return false;
	}

	FGuid ReplacedId;
	if (ItemData.ItemType == EItemType::Weapon)
	{
		if (EquippedWeaponItem.IsSet())
		{
			ReplacedId = EquippedWeaponItem->InstanceId;
		}
		EquippedWeaponItem = NewInstance;
	}
	else
	{
		OwnedStatItems.Add(NewInstance);
	}
	LastAddedInstanceId = NewInstance.InstanceId;
	OutInstanceId = NewInstance.InstanceId;
	RebuildOwnedItems();
	if (Candidate)
	{
		Combat->CommitPreparedWeapon(Candidate);
	}
	else
	{
		Stats->ReplaceModifiersForSource(NewInstance.InstanceId, Modifiers);
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P02][TryAddItem] 지급 확정 Pet=%s 행=%s GUID=%s 전체=%d 무기=%d"),
		*GetNameSafe(Pet), *ItemData.ItemRowName.ToString(), *OutInstanceId.ToString(), OwnedItems.Num(), EquippedWeaponItem.IsSet());
	if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
		CheckAndUpdateSynergies();
		if (ReplacedId.IsValid())
		{
			OnItemRemoved.Broadcast(ReplacedId);
		}
	}
	return true;
}

bool UPetItemComponent::TryRemoveItem(const FGuid& InstanceId)
{
	const FGuid RemovedId = InstanceId;
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr;
	if (bItemMutationInProgress || !RemovedId.IsValid() || !IsValid(Pet) || Pet->IsActorBeingDestroyed()
		|| !Pet->HasAuthority() || !Stats || Stats->IsApplyingModifiers())
	{
		return false;
	}
	const bool bWeapon = EquippedWeaponItem.IsSet() && EquippedWeaponItem->InstanceId == RemovedId;
	const int32 Index = OwnedStatItems.IndexOfByPredicate([&RemovedId](const FPetItemInstance& Item) { return Item.InstanceId == RemovedId; });
	if (!bWeapon && Index == INDEX_NONE)
	{
		UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P02][TryRemoveItem] 미보유 GUID 제거 거부 Pet=%s GUID=%s"), *Pet->GetName(), *RemovedId.ToString());
		return false;
	}

	TGuardValue<bool> MutationGuard(bItemMutationInProgress, true);
	if (bWeapon)
	{
		EquippedWeaponItem.Reset();
	}
	else
	{
		OwnedStatItems.RemoveAt(Index);
	}
	RebuildOwnedItems();
	if (bWeapon)
	{
		Pet->GetCombatComponent()->UnequipWeapon();
	}
	else
	{
		Stats->RemoveModifiersForSource(RemovedId);
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P02][TryRemoveItem] 제거 확정 Pet=%s GUID=%s 전체=%d 무기=%d"),
		*Pet->GetName(), *RemovedId.ToString(), OwnedItems.Num(), EquippedWeaponItem.IsSet());
	if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
		CheckAndUpdateSynergies();
		OnItemRemoved.Broadcast(RemovedId);
	}
	return true;
}


void UPetItemComponent::AddItem(FItemDataHandle ItemData)
{
	FGuid InstanceId;
	TryAddItem(ItemData, InstanceId);
}


void UPetItemComponent::RemoveItem(const FGuid& InstanceId)
{
	TryRemoveItem(InstanceId);
}


void UPetItemComponent::AddStatModifier(const FStatModifier& Modifier)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr;
	if (!Stats || Stats->IsApplyingModifiers() || !Modifier.SourceId.IsValid())
	{
		return;
	}
	TArray<FStatModifier> SourceModifiers;
	for (const FStatModifier& Existing : Stats->GetStatModifiers())
	{
		if (Existing.SourceId == Modifier.SourceId)
		{
			SourceModifiers.Add(Existing);
		}
	}
	SourceModifiers.Add(Modifier);
	Stats->ReplaceModifiersForSource(Modifier.SourceId, SourceModifiers);
}

const TArray<FStatModifier>& UPetItemComponent::GetStatModifiers() const
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	const UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr;
	static const TArray<FStatModifier> Empty;
	return Stats ? Stats->GetStatModifiers() : Empty;
}


void UPetItemComponent::RemoveStatModifiersBySource(const FGuid& SourceId)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (Pet && Pet->GetStatComponent())
	{
		Pet->GetStatComponent()->RemoveModifiersForSource(SourceId);
	}
}


FGameplayTag UPetItemComponent::GetDominantElementTag() const
{

    // 현재 소유한 모든 아이템의 시너지 태그를 집계
    TMap<FGameplayTag, int32> TagCounts;
    for (const FPetItemInstance& Instance : OwnedItems)
    {
        if (!Instance.LoadedData) continue;
        for (const FGameplayTag& Tag : Instance.LoadedData->SynergyTags)
        {
            TagCounts.FindOrAdd(Tag)++;
        }
    }

    // 집계한 시너지 태그 중 가장 빈도가 높은 태그를 반환
    FGameplayTag DominantTag;
    int32 MaxCount = 0;
    for (const auto& [Tag, Count] : TagCounts)
    {
        if (Count > MaxCount)
        {
            MaxCount = Count;
            DominantTag = Tag;
        }
    }

    return DominantTag;
}

void UPetItemComponent::CheckAndUpdateSynergies()
{
	if (AllSynergyData.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P00][CheckAndUpdateSynergies] 평가 생략 Pet=%s 사유=로드된 시너지 DA 없음"),
			*GetNameSafe(GetOwner()));
		return;
	}

    // 현재 아이템의 모든 태그 집계 *********************** 아마 Stat 아이템은 적용이 안될 수 있음 리펙토링 하면서 구조가 바뀌어서
    TMap<FGameplayTag, int32> CurrentTagCounts;
    int32 ItemsWithLoadedData = 0;
    for (const FPetItemInstance& Instance : OwnedItems)
    {
        if (!Instance.LoadedData) continue;
        ++ItemsWithLoadedData;
        for (const FGameplayTag& Tag : Instance.LoadedData->SynergyTags)
        {
            CurrentTagCounts.FindOrAdd(Tag)++;
        }
    }

	UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P00][CheckAndUpdateSynergies] 태그 집계 Pet=%s 전체아이템=%d DA보유아이템=%d 태그종류=%d 시너지DA=%d"),
		*GetNameSafe(GetOwner()), OwnedItems.Num(), ItemsWithLoadedData, CurrentTagCounts.Num(), AllSynergyData.Num());

    // StatComponent를 포인터 변수로 임시로 가져옴
    APetCompanionCharacter* PetChar = Cast<APetCompanionCharacter>(GetOwner());
    UPetStatComponent* StatComp = PetChar ? PetChar->GetStatComponent() : nullptr;

    // 초기에 게임에 존재하는 모든 시너지 데이터를 미리 로드한 `AllSynergyData`을 순회
    // 현재 집계한 태그에서 시너지 조건이 만족하는 시너지를 적용하는 방식
    for (UPetSynergyDataAsset* SynergyData : AllSynergyData)
    {
        if (!SynergyData) continue;

        const bool bShouldBeActive = IsSynergyConditionMet(SynergyData, CurrentTagCounts);
        const bool bCurrentlyActive = ActiveSynergies.Contains(SynergyData);

		// 활성화 가능한 시너지는 존재하면서 현재 활성화 상태가 아닌 경우 -> 활성화
        if (bShouldBeActive && !bCurrentlyActive)
        {
            // 시너지를 활성화하기 위해 Add
            ActiveSynergies.Add(SynergyData);
            if (StatComp)
            {
                // StatComponent에 시너지 Stat 변화 적용
                for (FStatModifier Bonus : SynergyData->StatBonuses)
                {
                    Bonus.SourceId = FGuid::NewGuid();
                    AddStatModifier(Bonus);
                }
            }
            OnSynergyChanged.Broadcast(SynergyData, true);
            UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P00][CheckAndUpdateSynergies] 시너지 활성 Pet=%s DA=%s 활성수=%d 스탯수정자수=%d"),
				*GetNameSafe(GetOwner()), *GetNameSafe(SynergyData), ActiveSynergies.Num(), GetStatModifiers().Num());
        }

		// 활성화 가능한 시너지가 없으면서 현재 활성화된 시너지가 존재하는 경우 -> 비활성화
        else if (!bShouldBeActive && bCurrentlyActive)
        {
            // 시너지 비활성화
            ActiveSynergies.Remove(SynergyData);

            // 시너지 modifier 제거는 별도 SourceId 추적 로직 필요
            // (심화 구현 단계에서 완성)
            OnSynergyChanged.Broadcast(SynergyData, false);
            UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P00][CheckAndUpdateSynergies] 시너지 비활성 Pet=%s DA=%s 활성수=%d 스탯수정자수=%d"),
				*GetNameSafe(GetOwner()), *GetNameSafe(SynergyData), ActiveSynergies.Num(), GetStatModifiers().Num());
        }
    }
}

bool UPetItemComponent::IsSynergyConditionMet(
    const UPetSynergyDataAsset* SynergyData,
    const TMap<FGameplayTag, int32>& CurrentTagCounts) const
{
    // 시너지 데이터 자체가 없거나 조건이 만족하는게 없다면 false
    // 활성화 가능한 시너지가 1개라도 존재한다면 true

    for (const auto& [RequiredTag, RequiredCount] : SynergyData->RequiredTagCounts)
    {
        const int32 CurrentCount = CurrentTagCounts.FindRef(RequiredTag);
        if (CurrentCount < RequiredCount)
        {
            return false; // 하나라도 조건 미달이면 시너지 불성립
        }
    }
    return !SynergyData->RequiredTagCounts.IsEmpty();
}

void UPetItemComponent::LoadSynergyDataAsync()
{
    // AssetManager를 통해 "PetSynergy" 카테고리의 모든 에셋을 비동기 로드
    UAssetManager& AM = UAssetManager::Get();

    TArray<FPrimaryAssetId> SynergyIds;
    AM.GetPrimaryAssetIdList(FPrimaryAssetType("PetSynergy"), SynergyIds);

    if (SynergyIds.IsEmpty())
    {
        UE_LOG(LogTemp, Warning, TEXT("[PetItemComponent] No synergy data assets found."));
        return;
    }

    AM.LoadPrimaryAssets(SynergyIds, {},
        FStreamableDelegate::CreateUObject(this, &UPetItemComponent::OnSynergyDataLoaded, SynergyIds));
}

void UPetItemComponent::OnSynergyDataLoaded(TArray<FPrimaryAssetId> LoadedIds)
{
    UAssetManager& AM = UAssetManager::Get();
    AllSynergyData.Empty();

    for (const FPrimaryAssetId& Id : LoadedIds)
    {
        if (UPetSynergyDataAsset* Data = Cast<UPetSynergyDataAsset>(AM.GetPrimaryAssetObject(Id)))
        {
            AllSynergyData.Add(Data);
        }
    }

    UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P00][OnSynergyDataLoaded] 시너지 DA 로드 결과 Pet=%s 요청=%d 로드=%d"),
		*GetNameSafe(GetOwner()), LoadedIds.Num(), AllSynergyData.Num());
}

const TArray<FItemDataHandle> UPetItemComponent::GetOwnedItemRowHandles() const
{
	TArray<FItemDataHandle> ItemRowHandles;
	for (const FPetItemInstance& ItemInstance : OwnedItems)
	{
		ItemRowHandles.Add(ItemInstance.ItemDataHandle);
	}
	return ItemRowHandles;
}
