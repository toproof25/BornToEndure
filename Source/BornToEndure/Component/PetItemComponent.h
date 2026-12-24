/**
 * @file PetItemComponent.h
 * @brief Pet 아이템 인스턴스와 스탯 수정자 및 시너지 조회 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interface/PetItemProviderInterface.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "GameplayTagContainer.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Stat/PetStatTypes.h"
#include "TimerManager.h"
#include "PetItemComponent.generated.h"

struct FPetStatSourceUpdate;
struct FStreamableHandle;
class FWeaponEffectAssetLease;
class FWeaponEffectAssetPreloader;
class UPetItemDataAsset;
class UPetSynergyDataAsset;

/**
 * @brief 아이템 인스턴스를 표현하는 구조체
 * @details
 * - 지급 행 핸들·태그 snapshot·고유 ID를 보관합니다.
 * - Stat은 독립 인스턴스이며 무기는 교체 시 이전 인스턴스 소유가 종료됩니다.
 */
USTRUCT()
struct FPetItemInstance
{
    GENERATED_BODY()

    // 이 인스턴스의 고유 ID
    FGuid InstanceId;

	FItemDataHandle ItemDataHandle;

	/** 지급 시점의 행 또는 장착 무기 정의에서 복사한 시너지 태그입니다. */
	UPROPERTY()
	FGameplayTagContainer SynergyTags;

    // 실제 아이템 데이터
    UPROPERTY()
    TObjectPtr<UPetItemDataAsset> LoadedData = nullptr;
};


/**
 * @brief Pet이 보유한 모든 아이템을 관리하는 컴포넌트
 * @details
 * - 아이템 추가/제거
 * - 아이템 추가/제거 시 StatComponent의 Source 배치로 modifier 반영
 * - 보유 아이템이 바뀌거나 정의 로드가 끝나면 시너지 조건 검사
 * - 발사체 modifier 집계
 */
UCLASS(ClassGroup = (Pet), meta = (BlueprintSpawnableComponent))
class BORNTOENDURE_API UPetItemComponent : public UActorComponent, public IPetItemProviderInterface
{
    GENERATED_BODY()

public:
    UPetItemComponent();

    // IPetItemProviderInterface 오버라이드 구현
    //virtual FWeaponModifierData GetAggregatedWeaponModifier() const override;
    virtual FGameplayTag GetDominantElementTag() const override;

	/** 시작 무기 장착 성공 후에만 인스턴스를 등록합니다. 실패 시 목록과 마지막 성공 GUID를 유지합니다. */
	bool TryAddStarterWeapon(FItemDataHandle ItemData);
	/**
	 * 행을 검증하고 준비된 장비 또는 Source 스탯을 소유 목록과 함께 확정합니다.
	 * @param OutInstanceId 성공한 새 인스턴스 ID이며 실패 시 무효입니다.
	 * @return 반영 성공 여부. 실패 시 기존 슬롯·스탯·마지막 성공 GUID를 보존합니다.
	 * @note 변경 통지 중 재진입 요청은 거부합니다.
	 */
	bool TryAddItem(FItemDataHandle ItemData, FGuid& OutInstanceId);

	/** 완료 통지는 게임 스레드에서 요청 반환 후 실행됩니다. 무효 GUID는 요청 거부입니다. */
	FGuid RequestWeaponPreparation(FName RowName, TFunction<void(FGuid, bool)> OnComplete);
	void CancelWeaponPreparation(const FGuid& RequestId);
	bool CanCommitWeaponPreparation(FName RowName, const FGuid& RequestId) const;
	bool TryCommitPreparedWeapon(FName RowName, const FGuid& RequestId, FGuid& OutInstanceId);
	bool TryAddPreparedStarterWeapon(FName RowName, TSharedPtr<const FWeaponEffectAssetLease> Lease);
	/** @return 보유 GUID 제거 성공 여부. 과거·타 Pet GUID나 반영 중 요청은 변경 없이 false입니다. */
	bool TryRemoveItem(const FGuid& InstanceId);
	void AddItem(FItemDataHandle ItemData);


    /**
     * @brief 아이템 제거
     * @param InstanceId 제거할 Id의 고유 FGuid값 
     * @details
     * - 보유 아이템 OwnedItems에서 같인 ID를 찾아 제거한다 
	 * - TryRemoveItem으로 위임하며 기존 노출 API를 유지한다
     */
    void RemoveItem(const FGuid& InstanceId);

    FGuid GetLastAddedInstanceId() const { return LastAddedInstanceId; }

	/** 현재 장착 중인 무기의 DataTable 행 이름을 반환합니다. 미장착 시 NAME_None입니다. */
	FName GetEquippedWeaponRowName() const
	{
		return EquippedWeaponItem.IsSet() ? EquippedWeaponItem->ItemDataHandle.ItemRowName : NAME_None;
	}

	/**
	 * @brief Stat Modifier를 추가하고 해당 스탯을 재계산 후 최종 스탯 캐싱
	 * @param Modifier StatModifier 구조체로, 어떤 스탯에 어떤 방식으로 얼마만큼의 증감할 지 정의함 (AttackPower +10% 등)
	 * @details
	 * - UPetStatItemDataAsset::ApplyToComponent에서 아이템이 추가될 때 호출된다
	 */
	void AddStatModifier(const FStatModifier& Modifier);

	/**
	 * @brief SourceId에 해당하는 Modifier를 모두 제거하고 재계산 후 최종 스탯 캐싱
	 * @param SourceId 제거하고자 하는 Stat Item의 고유 ID
	 */
	void RemoveStatModifiersBySource(const FGuid& SourceId);

	const TArray<FStatModifier>& GetStatModifiers() const;
	 

	// 아이템 추가, 제거, 시너지 변경 Delegate (UI 업데이트 등에 활용하여 아직 구독된 곳 없음)
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemAdded, const UPetItemDataAsset*);
    FOnItemAdded OnItemAdded;

    DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemRemoved, const FGuid&);
    FOnItemRemoved OnItemRemoved;

    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnSynergyChanged, const UPetSynergyDataAsset*, bool);
    FOnSynergyChanged OnSynergyChanged;

protected:
    virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FPetSynergyTest;

	struct FPendingWeaponPreparation
	{
		FGuid RequestId;
		FGuid PetInstanceId;
		FName RowName = NAME_None;
		FSoftObjectPath WeaponPath;
		TWeakObjectPtr<UWorld> World;
		TSharedPtr<FWeaponEffectAssetPreloader> Work;
		TSharedPtr<const FWeaponEffectAssetLease> Lease;
		TFunction<void(FGuid, bool)> Completion;
	};

	TOptional<FPendingWeaponPreparation> PendingWeaponPreparation;
	void OnWeaponPreparationCompleted(FGuid RequestId, TSharedPtr<const FWeaponEffectAssetLease> Lease, FString Error);
	bool TryAddItemInternal(FItemDataHandle ItemData, FGuid& OutInstanceId,
		TSharedPtr<const FWeaponEffectAssetLease> Lease);

	TOptional<FPetItemInstance> EquippedWeaponItem;

	UPROPERTY()
	TArray<FPetItemInstance> OwnedStatItems;

	/** 기존 UI/디버그 API가 사용하는 완성된 읽기 뷰입니다. */
	UPROPERTY()
	TArray<FPetItemInstance> OwnedItems;
	bool bItemMutationInProgress = false;
	void RebuildOwnedItems();

    /** @brief활성화된 시너지 목록 */
    UPROPERTY()
    TArray<TObjectPtr<UPetSynergyDataAsset>> ActiveSynergies;

    /** 
    * @brief 모든 시너지 DataAsset로 게임에 존재하는 모든 시너지를 미리 캐싱한다
    * - 추후 아이템 획득 시 비교하기 위해 사용함
    */
    UPROPERTY()
    TArray<TObjectPtr<UPetSynergyDataAsset>> AllSynergyData;

	TMap<FPrimaryAssetId, FGuid> ActiveSynergySources;
	TSharedPtr<FStreamableHandle> SynergyLoadHandle;
	uint32 SynergyLoadRevision = 0;
	bool bSynergyDataReady = false;
	FTimerHandle SynergyRebuildTimer;

    FGuid LastAddedInstanceId;

	/** 현재 또는 반영 예정인 보유 목록에서 명시 태그를 인스턴스별로 집계합니다. */
	TMap<FGameplayTag, int32> BuildSynergyTagCounts(TConstArrayView<FPetItemInstance> StatItems,
		const FPetItemInstance* WeaponItem, bool bIncludeWeapon) const;

	/**
	 * 반영 예정인 보유 목록과 현재 정의로 Source 변경을 준비합니다.
	 * @param CommitInventory 스탯 배치 성공 후 보유 목록과 장착 상태를 확정하는 동기 작업입니다.
	 * @return 스탯 배치와 인벤토리 확정에 성공했는지 여부입니다.
	 */
public:
	/** 장착과 활성 시너지에서 현재 스킬 교체 후보를 다시 선택합니다. */
	void RefreshActiveSkillOverride();

private:
	bool RebuildSynergyState(FName Trigger, TConstArrayView<FPetItemInstance> StatItems,
		const FPetItemInstance* WeaponItem, TConstArrayView<FPetStatSourceUpdate> ItemSourceUpdates,
		TFunctionRef<void()> CommitInventory);

    /**
     * @brief 적용할 시너지의 조건이 현재 보유 아이템에서 존재하는지 체크하여 여부를 반환
     * - 모든 시너지를 순회하며 각 시너지별로 조건을 체크
     * @param SynergyData 적용할 시너지에 대한 DataAsset
     * @param CurrentTagCounts 현재 보유 아이템에서 집계된 모든 속성 테그 모음
     * @return `SynergyData` 시너지가 적용될 여부를 반환
     */
    bool IsSynergyConditionMet(
        const UPetSynergyDataAsset* SynergyData,
        const TMap<FGameplayTag, int32>& CurrentTagCounts ) const;

    /**
     * @brief 시너지 DataAsset을 AssetManager를 통해 비동기 로드
     * - BeginPlay에서 한 번만 호출
     */
    void LoadSynergyDataAsync();
	void OnSynergyDataLoaded(TSharedPtr<FStreamableHandle> Handle,
		TArray<FPrimaryAssetId> RequestedIds, uint32 Revision);
	void AcceptSynergyDefinitions(uint32 Revision, TConstArrayView<UPetSynergyDataAsset*> Definitions);
	void RetrySynergyRebuild(uint32 Revision);

public:

    // 디버그 및 UI용 Getter
    const TArray<FPetItemInstance>& GetOwnedItems() const { return OwnedItems; }
    const TArray<TObjectPtr<UPetSynergyDataAsset>>& GetActiveSynergies() const { return ActiveSynergies; }

	/** 시너지 판정과 같은 정확 일치 기준으로 현재 보유 태그를 집계합니다. */
	TMap<FGameplayTag, int32> GetSynergyTagCounts(bool bIncludeWeapon) const;
	const TArray<FItemDataHandle> GetOwnedItemRowHandles() const;
};
