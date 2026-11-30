/**
 * @file PetItemComponent.cpp
 * @brief Pet의 소유 아이템과 아이템이 부여하는 스탯 및 시너지를 관리합니다.
 */
#include "Component/PetItemComponent.h"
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

#include "Subsystem/ItemPoolSubsystem.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

DEFINE_LOG_CATEGORY_STATIC(LogPetSynergy, Log, All);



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
			if (!UPetStatComponent::IsValidStatModifier(Mod))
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

	TArray<FPetItemInstance> NextStatItems = OwnedStatItems;
	TOptional<FPetItemInstance> NextWeapon = EquippedWeaponItem;
	TArray<FPetStatSourceUpdate, TInlineAllocator<1>> ItemSourceUpdates;
	FGuid ReplacedId;
	if (Candidate)
	{
		if (NextWeapon.IsSet())
		{
			ReplacedId = NextWeapon->InstanceId;
		}
		NextWeapon = NewInstance;
	}
	else
	{
		NextStatItems.Add(NewInstance);
		ItemSourceUpdates.Add({NewInstance.InstanceId, MoveTemp(Modifiers)});
	}

	// 스탯 배치 성공 후 소유 목록과 장착 상태 확정
	const bool bCommitted = RebuildSynergyState(Candidate ? FName(TEXT("무기 장착")) : FName(TEXT("스탯 지급")),
		NextStatItems, NextWeapon.IsSet() ? &NextWeapon.GetValue() : nullptr, ItemSourceUpdates, [&]()
		{
			OwnedStatItems = MoveTemp(NextStatItems);
			EquippedWeaponItem = MoveTemp(NextWeapon);
			LastAddedInstanceId = NewInstance.InstanceId;
			OutInstanceId = NewInstance.InstanceId;
			RebuildOwnedItems();
			if (Candidate)
			{
				Combat->CommitPreparedWeapon(Candidate);
			}
		});
	if (!bCommitted)
	{
		if (Candidate)
		{
			Combat->DiscardPreparedWeapon(Candidate);
		}
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P02][TryAddItem] 지급 확정 Pet=%s 행=%s GUID=%s 전체=%d 무기=%d"),
		*GetNameSafe(GetOwner()), *ItemData.ItemRowName.ToString(), *OutInstanceId.ToString(), OwnedItems.Num(), EquippedWeaponItem.IsSet());
	if (IsValid(Pet) && !Pet->IsActorBeingDestroyed() && ReplacedId.IsValid())
	{
		OnItemRemoved.Broadcast(ReplacedId);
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
	TArray<FPetItemInstance> NextStatItems = OwnedStatItems;
	TOptional<FPetItemInstance> NextWeapon = EquippedWeaponItem;
	TArray<FPetStatSourceUpdate, TInlineAllocator<1>> ItemSourceUpdates;
	if (bWeapon)
	{
		NextWeapon.Reset();
	}
	else
	{
		NextStatItems.RemoveAt(Index);
		ItemSourceUpdates.Add({RemovedId, {}});
	}

	// 제거 예정 상태의 시너지를 함께 반영
	const bool bCommitted = RebuildSynergyState(bWeapon ? FName(TEXT("무기 해제")) : FName(TEXT("스탯 제거")),
		NextStatItems, NextWeapon.IsSet() ? &NextWeapon.GetValue() : nullptr, ItemSourceUpdates, [&]()
		{
			OwnedStatItems = MoveTemp(NextStatItems);
			EquippedWeaponItem = MoveTemp(NextWeapon);
			RebuildOwnedItems();
			if (bWeapon)
			{
				Pet->GetCombatComponent()->UnequipWeapon();
			}
		});
	if (!bCommitted)
	{
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[UPetItemComponent] [P02][TryRemoveItem] 제거 확정 Pet=%s GUID=%s 전체=%d 무기=%d"),
		*GetNameSafe(GetOwner()), *RemovedId.ToString(), OwnedItems.Num(), EquippedWeaponItem.IsSet());
	if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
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


TMap<FGameplayTag, int32> UPetItemComponent::BuildSynergyTagCounts(TConstArrayView<FPetItemInstance> StatItems,
	const FPetItemInstance* WeaponItem, bool bIncludeWeapon) const
{
	TMap<FGameplayTag, int32> Counts;
	const auto CountTags = [&Counts](const FPetItemInstance& Item)
	{
		for (const FGameplayTag& Tag : Item.SynergyTags)
		{
			++Counts.FindOrAdd(Tag);
		}
	};
	for (const FPetItemInstance& Item : StatItems)
	{
		CountTags(Item);
	}
	if (bIncludeWeapon && WeaponItem)
	{
		CountTags(*WeaponItem);
	}
	return Counts;
}

FGameplayTag UPetItemComponent::GetDominantElementTag() const
{
	const TMap<FGameplayTag, int32> Counts = BuildSynergyTagCounts(OwnedStatItems,
		EquippedWeaponItem.IsSet() ? &EquippedWeaponItem.GetValue() : nullptr, true);

	FGameplayTag DominantTag;
	int32 MaxCount = 0;
	for (const auto& [Tag, Count] : Counts)
	{
		if (Count > MaxCount || (Count == MaxCount && Tag.GetTagName().LexicalLess(DominantTag.GetTagName())))
		{
			DominantTag = Tag;
			MaxCount = Count;
		}
	}
	return DominantTag;
}

bool UPetItemComponent::IsSynergyConditionMet(const UPetSynergyDataAsset* SynergyData,
	const TMap<FGameplayTag, int32>& CurrentTagCounts) const
{
	for (const auto& [Tag, RequiredCount] : SynergyData->RequiredTagCounts)
	{
		if (CurrentTagCounts.FindRef(Tag) < RequiredCount)
		{
			return false;
		}
	}
	return !SynergyData->RequiredTagCounts.IsEmpty();
}

bool UPetItemComponent::RebuildSynergyState(FName Trigger, TConstArrayView<FPetItemInstance> StatItems,
	const FPetItemInstance* WeaponItem, TConstArrayView<FPetStatSourceUpdate> ItemSourceUpdates,
	TFunctionRef<void()> CommitInventory)
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr;
	if (!IsValid(Pet) || Pet->IsActorBeingDestroyed() || !Stats || Stats->IsApplyingModifiers())
	{
		UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 평가 거부 Pet=%s 원인=%s 사유=종료 또는 스탯 반영 중"),
			*GetNameSafe(Pet), *Trigger.ToString());
		return false;
	}

	const uint32 Revision = SynergyLoadRevision;
	const FString PetGuid = Pet->GetPetInstanceId().IsValid() ? Pet->GetPetInstanceId().ToString() : TEXT("미부여");
	const TMap<FGameplayTag, int32> StatCounts = BuildSynergyTagCounts(StatItems, WeaponItem, false);
	const TMap<FGameplayTag, int32> EquippedCounts = BuildSynergyTagCounts(StatItems, WeaponItem, true);
	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 평가 시작 Pet=%s GUID=%s 원인=%s 세대=%u 데이터준비=%d 스탯아이템=%d 무기=%s 정의=%d 이전활성=%d"),
		*GetNameSafe(Pet), *PetGuid, *Trigger.ToString(), Revision, bSynergyDataReady,
		StatItems.Num(), WeaponItem ? *WeaponItem->ItemDataHandle.ItemRowName.ToString() : TEXT("없음"),
		AllSynergyData.Num(), ActiveSynergies.Num());

	if (UE_LOG_ACTIVE(LogPetSynergy, Verbose))
	{
		TArray<FGameplayTag> Tags;
		EquippedCounts.GetKeys(Tags);
		Tags.Sort([](const FGameplayTag& A, const FGameplayTag& B)
		{
			return A.GetTagName().LexicalLess(B.GetTagName());
		});
		for (const FGameplayTag& Tag : Tags)
		{
			UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 태그 집계 Pet=%s GUID=%s 태그=%s 스탯=%d 무기포함=%d"),
				*GetNameSafe(Pet), *PetGuid, *Tag.ToString(), StatCounts.FindRef(Tag), EquippedCounts.FindRef(Tag));
		}
	}

	// 정확 일치 조건 평가와 그룹별 승자 선택
	const auto HasHigherPriority = [](const UPetSynergyDataAsset& A, const UPetSynergyDataAsset& B)
	{
		if (A.Priority != B.Priority)
		{
			return A.Priority > B.Priority;
		}
		return A.GetPrimaryAssetId().ToString().Compare(B.GetPrimaryAssetId().ToString(), ESearchCase::CaseSensitive) < 0;
	};

	TMap<FGameplayTag, UPetSynergyDataAsset*> GroupWinners;
	TArray<UPetSynergyDataAsset*> Desired;
	for (UPetSynergyDataAsset* Definition : AllSynergyData)
	{
		const TMap<FGameplayTag, int32>& Counts = Definition->bCountEquippedWeapon ? EquippedCounts : StatCounts;
		const bool bMeetsCondition = IsSynergyConditionMet(Definition, Counts);
		UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 후보 평가 Pet=%s GUID=%s 정의=%s 그룹=%s 단계=%d 우선순위=%d 무기포함=%d 충족=%d"),
			*GetNameSafe(Pet), *PetGuid, *Definition->GetPrimaryAssetId().ToString(), *Definition->SynergyGroup.ToString(),
			Definition->TierThreshold, Definition->Priority, Definition->bCountEquippedWeapon, bMeetsCondition);
		for (const auto& [Tag, RequiredCount] : Definition->RequiredTagCounts)
		{
			UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 후보 조건 Pet=%s GUID=%s 정의=%s 태그=%s 필요=%d 보유=%d"),
				*GetNameSafe(Pet), *PetGuid, *Definition->GetPrimaryAssetId().ToString(), *Tag.ToString(), RequiredCount, Counts.FindRef(Tag));
		}
		if (!bMeetsCondition)
		{
			continue;
		}
		if (!Definition->SynergyGroup.IsValid())
		{
			Desired.Add(Definition);
			continue;
		}
		UPetSynergyDataAsset*& Winner = GroupWinners.FindOrAdd(Definition->SynergyGroup);
		if (!Winner || Definition->TierThreshold > Winner->TierThreshold
			|| (Definition->TierThreshold == Winner->TierThreshold && HasHigherPriority(*Definition, *Winner)))
		{
			Winner = Definition;
		}
	}
	for (const auto& [Group, Winner] : GroupWinners)
	{
		Desired.Add(Winner);
		UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 그룹 선택 Pet=%s GUID=%s 그룹=%s 승자=%s 단계=%d 우선순위=%d"),
			*GetNameSafe(Pet), *PetGuid, *Group.ToString(), *Winner->GetPrimaryAssetId().ToString(),
			Winner->TierThreshold, Winner->Priority);
	}
	Desired.Sort(HasHigherPriority);

	// 현재 Source와 필요 Source의 차이 계산
	TArray<FPetStatSourceUpdate> Updates(ItemSourceUpdates);
	TMap<FPrimaryAssetId, FGuid> NextSources;
	TArray<TObjectPtr<UPetSynergyDataAsset>> NextActive;
	TArray<TStrongObjectPtr<UPetSynergyDataAsset>> Removed;
	TArray<TStrongObjectPtr<UPetSynergyDataAsset>> Added;
	for (UPetSynergyDataAsset* Definition : Desired)
	{
		const FPrimaryAssetId AssetId = Definition->GetPrimaryAssetId();
		NextActive.Add(Definition);
		NextSources.Add(AssetId, ActiveSynergySources.FindRef(AssetId));
	}
	for (UPetSynergyDataAsset* Definition : ActiveSynergies)
	{
		const FPrimaryAssetId AssetId = Definition->GetPrimaryAssetId();
		if (!NextSources.Contains(AssetId))
		{
			Updates.Add({ActiveSynergySources.FindChecked(AssetId), {}});
			Removed.Emplace(Definition);
		}
	}
	for (UPetSynergyDataAsset* Definition : Desired)
	{
		FGuid& Source = NextSources.FindChecked(Definition->GetPrimaryAssetId());
		if (!Source.IsValid())
		{
			Source = FGuid::NewGuid();
			Updates.Add({Source, Definition->StatBonuses});
			Added.Emplace(Definition);
		}
	}
	TArray<FGuid> OrderedSources;
	OrderedSources.Reserve(Desired.Num());
	for (int32 Index = Desired.Num() - 1; Index >= 0; --Index)
	{
		OrderedSources.Add(NextSources.FindChecked(Desired[Index]->GetPrimaryAssetId()));
	}

	// 스탯과 보유 상태 확정 후 변경분 통지
	TMap<EPetStatType, float> ChangedStats;
	if (!Stats->ApplyModifierBatch(Updates, OrderedSources, ChangedStats))
	{
		UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 배치 거부 Pet=%s GUID=%s 원인=%s 세대=%u Source요청=%d"),
			*GetNameSafe(Pet), *PetGuid, *Trigger.ToString(), Revision, Updates.Num());
		return false;
	}
	for (const auto& Definition : Removed)
	{
		const FPrimaryAssetId AssetId = Definition->GetPrimaryAssetId();
		UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 단계 해제 Pet=%s GUID=%s 정의=%s 그룹=%s 이전단계=%d 회수Source=%s"),
			*GetNameSafe(Pet), *PetGuid, *AssetId.ToString(), *Definition->SynergyGroup.ToString(),
			Definition->TierThreshold, *ActiveSynergySources.FindChecked(AssetId).ToString());
	}
	for (const auto& Definition : Added)
	{
		const FPrimaryAssetId AssetId = Definition->GetPrimaryAssetId();
		UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 단계 활성 Pet=%s GUID=%s 정의=%s 그룹=%s 신규단계=%d 부여Source=%s 보너스=%d"),
			*GetNameSafe(Pet), *PetGuid, *AssetId.ToString(), *Definition->SynergyGroup.ToString(),
			Definition->TierThreshold, *NextSources.FindChecked(AssetId).ToString(), Definition->StatBonuses.Num());
	}
	ActiveSynergySources = MoveTemp(NextSources);
	ActiveSynergies = MoveTemp(NextActive);
	CommitInventory();

	const auto CanNotify = [&]()
	{
		return IsValid(Pet) && !Pet->IsActorBeingDestroyed() && SynergyLoadRevision == Revision;
	};
	if (CanNotify())
	{
		Stats->BroadcastStatChanges(ChangedStats);
	}
	int32 Notifications = 0;
	for (const auto& Definition : Removed)
	{
		if (!CanNotify())
		{
			break;
		}
		OnSynergyChanged.Broadcast(Definition.Get(), false);
		++Notifications;
	}
	for (const auto& Definition : Added)
	{
		if (!CanNotify())
		{
			break;
		}
		OnSynergyChanged.Broadcast(Definition.Get(), true);
		++Notifications;
	}
	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][RebuildSynergyState] 평가 완료 Pet=%s GUID=%s 원인=%s 세대=%u 활성=%d 유지=%d 추가=%d 제거=%d 변경스탯=%d 시너지통지=%d"),
		*GetNameSafe(Pet), *PetGuid, *Trigger.ToString(), Revision, ActiveSynergies.Num(),
		Desired.Num() - Added.Num(), Added.Num(), Removed.Num(), ChangedStats.Num(), Notifications);
	return true;
}

void UPetItemComponent::LoadSynergyDataAsync()
{
	// Pet별 요청 세대와 핸들 관리
	const uint32 Revision = ++SynergyLoadRevision;
	if (SynergyLoadHandle)
	{
		SynergyLoadHandle->CancelHandle();
		SynergyLoadHandle.Reset();
	}
	bSynergyDataReady = false;
	UAssetManager& Assets = UAssetManager::Get();
	TArray<FPrimaryAssetId> RequestedIds;
	Assets.GetPrimaryAssetIdList(FPrimaryAssetType(TEXT("PetSynergy")), RequestedIds);
	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][LoadSynergyDataAsync] 로드 요청 Pet=%s 세대=%u 요청=%d"),
		*GetNameSafe(GetOwner()), Revision, RequestedIds.Num());
	if (RequestedIds.IsEmpty())
	{
		UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][LoadSynergyDataAsync] 시너지 정의 목록 없음 Pet=%s 세대=%u"),
			*GetNameSafe(GetOwner()), Revision);
		AcceptSynergyDefinitions(Revision, {});
		return;
	}

	FAssetManagerLoadParams Params;
	Params.OnComplete = FStreamableDelegateWithHandle::CreateUObject(
		this, &UPetItemComponent::OnSynergyDataLoaded, RequestedIds, Revision);
	Params.OnCancel = Params.OnComplete;
	SynergyLoadHandle = Assets.PreloadPrimaryAssets(RequestedIds, {}, false, MoveTemp(Params));
	if (!SynergyLoadHandle)
	{
		UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][LoadSynergyDataAsync] 핸들 생성 실패 Pet=%s 세대=%u 요청=%d"),
			*GetNameSafe(GetOwner()), Revision, RequestedIds.Num());
		AcceptSynergyDefinitions(Revision, {});
	}
}

void UPetItemComponent::OnSynergyDataLoaded(TSharedPtr<FStreamableHandle> Handle,
	TArray<FPrimaryAssetId> RequestedIds, uint32 Revision)
{
	if (!HasBegunPlay() || Revision != SynergyLoadRevision || Handle != SynergyLoadHandle)
	{
		UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][OnSynergyDataLoaded] 이전 콜백 무시 Pet=%s 요청세대=%u 현재세대=%u"),
			*GetNameSafe(GetOwner()), Revision, SynergyLoadRevision);
		return;
	}

	// 로드에 성공한 정의만 수집
	UAssetManager& Assets = UAssetManager::Get();
	TArray<UPetSynergyDataAsset*> Definitions;
	if (Handle && !Handle->WasCanceled())
	{
		for (const FPrimaryAssetId& Id : RequestedIds)
		{
			UPetSynergyDataAsset* Definition = Cast<UPetSynergyDataAsset>(Assets.GetPrimaryAssetObject(Id));
			if (IsValid(Definition) && Definition->GetPrimaryAssetId() == Id)
			{
				Definitions.Add(Definition);
			}
			else
			{
				UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][OnSynergyDataLoaded] 정의 로드 실패 Pet=%s 세대=%u 정의=%s"),
					*GetNameSafe(GetOwner()), Revision, *Id.ToString());
			}
		}
	}
	else
	{
		UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][OnSynergyDataLoaded] 로드 취소 Pet=%s 세대=%u 요청=%d"),
			*GetNameSafe(GetOwner()), Revision, RequestedIds.Num());
	}

	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][OnSynergyDataLoaded] 로드 완료 Pet=%s 세대=%u 요청=%d 로드=%d"),
		*GetNameSafe(GetOwner()), Revision, RequestedIds.Num(), Definitions.Num());
	AcceptSynergyDefinitions(Revision, Definitions);
}

void UPetItemComponent::AcceptSynergyDefinitions(uint32 Revision, TConstArrayView<UPetSynergyDataAsset*> Definitions)
{
	if (!HasBegunPlay() || Revision != SynergyLoadRevision || bSynergyDataReady)
	{
		UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][AcceptSynergyDefinitions] 완료 결과 무시 Pet=%s 요청세대=%u 현재세대=%u 준비=%d"),
			*GetNameSafe(GetOwner()), Revision, SynergyLoadRevision, bSynergyDataReady);
		return;
	}

	// 입력 순서에 관계없이 같은 ID의 모든 중복 정의 제외
	TMap<FPrimaryAssetId, int32> IdCounts;
	for (const UPetSynergyDataAsset* Definition : Definitions)
	{
		if (IsValid(Definition))
		{
			++IdCounts.FindOrAdd(Definition->GetPrimaryAssetId());
		}
	}
	AllSynergyData.Reset();
	for (UPetSynergyDataAsset* Definition : Definitions)
	{
		if (!IsValid(Definition))
		{
			UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][AcceptSynergyDefinitions] 정의 거부 Pet=%s 세대=%u 사유=무효 객체"),
				*GetNameSafe(GetOwner()), Revision);
			continue;
		}
		const FPrimaryAssetId Id = Definition->GetPrimaryAssetId();
		const TCHAR* Rejection = nullptr;
		if (!Id.IsValid() || IdCounts.FindRef(Id) != 1)
		{
			Rejection = TEXT("무효 또는 중복 Asset ID");
		}
		else if (Definition->TierThreshold < 0 || Definition->RequiredTagCounts.IsEmpty())
		{
			Rejection = TEXT("음수 단계 또는 빈 조건");
		}
		for (const auto& [Tag, Count] : Definition->RequiredTagCounts)
		{
			if (!Tag.IsValid() || Count <= 0)
			{
				Rejection = TEXT("무효 태그 또는 0 이하 필요 수량");
				break;
			}
		}
		for (const FStatModifier& Modifier : Definition->StatBonuses)
		{
			if (!UPetStatComponent::IsValidStatModifier(Modifier) || Modifier.StatType == EPetStatType::CurrentHealth)
			{
				Rejection = TEXT("무효 스탯 수정자 또는 현재 HP 수정");
				break;
			}
		}
		if (Rejection)
		{
			UE_LOG(LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][AcceptSynergyDefinitions] 정의 거부 Pet=%s 세대=%u 정의=%s 사유=%s"),
				*GetNameSafe(GetOwner()), Revision, *Id.ToString(), Rejection);
			continue;
		}
		AllSynergyData.Add(Definition);
	}
	bSynergyDataReady = true;
	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][AcceptSynergyDefinitions] 평가 데이터 준비 Pet=%s 세대=%u 입력=%d 유효=%d"),
		*GetNameSafe(GetOwner()), Revision, Definitions.Num(), AllSynergyData.Num());
	RetrySynergyRebuild(Revision);
}

void UPetItemComponent::RetrySynergyRebuild(uint32 Revision)
{
	if (!HasBegunPlay() || Revision != SynergyLoadRevision || !bSynergyDataReady)
	{
		return;
	}
	if (bItemMutationInProgress)
	{
		if (!SynergyRebuildTimer.IsValid() && GetWorld())
		{
			FTimerDelegate Retry = FTimerDelegate::CreateWeakLambda(this, [this, Revision]()
			{
				SynergyRebuildTimer.Invalidate();
				RetrySynergyRebuild(Revision);
			});
			SynergyRebuildTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(Retry);
			UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][RetrySynergyRebuild] 다음 틱 평가 예약 Pet=%s 세대=%u"),
				*GetNameSafe(GetOwner()), Revision);
		}
		return;
	}

	// 콜백 시점의 소유 목록으로 평가
	TGuardValue<bool> MutationGuard(bItemMutationInProgress, true);
	RebuildSynergyState(TEXT("정의 로드 완료"), OwnedStatItems,
		EquippedWeaponItem.IsSet() ? &EquippedWeaponItem.GetValue() : nullptr, {}, []() {});
}

void UPetItemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 이전 콜백 및 Pet 전용 예약 해제
	++SynergyLoadRevision;
	bSynergyDataReady = false;
	if (SynergyLoadHandle)
	{
		SynergyLoadHandle->CancelHandle();
		SynergyLoadHandle.Reset();
	}
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(SynergyRebuildTimer);
	}

	// 해당 Pet의 시너지 Source만 무통지 회수
	TArray<FPetStatSourceUpdate> Updates;
	for (const auto& [AssetId, Source] : ActiveSynergySources)
	{
		Updates.Add({Source, {}});
		UE_LOG(LogPetSynergy, Verbose, TEXT("[UPetItemComponent] [P06][EndPlay] 종료 Source 회수 Pet=%s 정의=%s Source=%s"),
			*GetNameSafe(GetOwner()), *AssetId.ToString(), *Source.ToString());
	}
	bool bRemovedSources = Updates.IsEmpty();
	if (!Updates.IsEmpty())
	{
		const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
		if (UPetStatComponent* Stats = Pet ? Pet->GetStatComponent() : nullptr)
		{
			TMap<EPetStatType, float> UnpublishedChanges;
			bRemovedSources = Stats->ApplyModifierBatch(Updates, {}, UnpublishedChanges, true);
		}
	}
	ActiveSynergySources.Reset();
	ActiveSynergies.Reset();
	AllSynergyData.Reset();
	UE_CLOG(!bRemovedSources, LogPetSynergy, Warning, TEXT("[UPetItemComponent] [P06][EndPlay] 종료 Source 회수 실패 Pet=%s 요청=%d"),
		*GetNameSafe(GetOwner()), Updates.Num());
	UE_LOG(LogPetSynergy, Display, TEXT("[UPetItemComponent] [P06][EndPlay] 종료 정리 Pet=%s 세대=%u 사유=%d 회수요청=%d 성공=%d"),
		*GetNameSafe(GetOwner()), SynergyLoadRevision, static_cast<int32>(EndPlayReason), Updates.Num(), bRemovedSources);
	Super::EndPlay(EndPlayReason);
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
