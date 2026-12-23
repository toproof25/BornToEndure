/**
 * @file PetManagerComponent.h
 * @brief 플레이어의 Pet 소유 목록, 스폰 수명과 고정 명령 슬롯을 관리합니다.
 * @author toproof (kmnlmn123@gmail.com)
 * @date 2026-04-20
 * @details 
 * - 이 파일은 플레이어가 소유한 Pet들을 관리하고, 아이템 획득 시 적절한 Pet에게 전달하는 기능을 정의
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Delegates/Delegate.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "AI/Pet/PetCommandPolicy.h"
#include "PetManagerComponent.generated.h"

class APetCompanionCharacter;
class UPetItemDataAsset;
class UPetBaseDataAsset;
class FWeaponEffectAssetLease;
class FWeaponEffectAssetPreloader;
struct FStreamableHandle;

DECLARE_LOG_CATEGORY_EXTERN(LogPetManager, Log, All);

struct FPetCommandDispatchResult
{
	int32 SlotNumber = 0;
	FPetCommandResult Result{};
};

/**
 * @brief 플레이어가 소유한 Pet들을 관리하는 컴포넌트
 * @details 
 * - Pet 스폰 / 제거
 * - 아이템 획득 시 어떤 Pet에게 줄지 결정 및 전달
 * - 외부(아이템 픽업 액터, UI)로부터의 요청을 Pet에게 위임
 * - Pet과의 유일한 소통 수단으로 개별 Pet을 접근하지 않아도 되도록 설계
 */
UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class BORNTOENDURE_API UPetManagerComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UPetManagerComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

    /**
     * @brief Pet을 관리 목록에 추가한 후 레벨에 스폰하는 함수
     * @param PetDataAsset DataTableRow의 PetBaseDataAsset을 전달하면 해당 Pet을 스폰하고 관리 목록에 추가
     * @return 등록에 성공한 Pet입니다. 빈 슬롯이 없거나 준비에 실패하면 nullptr입니다.
     * @details
	 * - Pet을 성공적으로 스폰한 후 FOnPetAdded Delegate를 호출
     */
	UFUNCTION(BlueprintCallable, Category = "Pet")
	APetCompanionCharacter* SpawnAndAddPet(FName RowName, TSoftObjectPtr<UPetBaseDataAsset> PetDataAsset = nullptr);

	/** 슬롯을 예약하고 준비 완료 후 현재 Owner에 Pet을 등록합니다. 무효 GUID는 요청 거부입니다. */
	FGuid RequestSpawnAndAddPet(FName RowName, TSoftObjectPtr<UPetBaseDataAsset> PetData,
		TFunction<void(FGuid, APetCompanionCharacter*)> OnComplete);

    /**
	 * @brief Pet을 관리 목록에서 제거하고, Destroy하는 함수
     * @param PetToRemove 제거하고자 하는 Pet의 포인터
	 * @details
     * - Pet을 성공적으로 제거한 후 FOnPetRemoved Delegate를 호출
     */
    UFUNCTION(BlueprintCallable, Category = "Pet")
    void RemovePet(APetCompanionCharacter* PetToRemove);

	/** 1–4 번호로 등록된 명령 슬롯을 선택합니다. 비어 있는 슬롯은 선택을 해제합니다. */
	bool SelectPetSlot(int32 SlotNumber);

	/** 현재 편성의 전체 선택 모드로 들어갑니다. 발령할 때 수신자를 캡처합니다. */
	void SelectAllPetSlots();

	/** 등록된 Pet의 고정 슬롯(1~4)을 반환합니다. 일치하지 않으면 0입니다. */
	int32 FindPetSlot(const FGuid& PetId) const;

	/** 명령의 대상은 유지하며 순번과 수신자 GUID를 확정합니다. 캡처한 슬롯별 결과를 반환합니다. */
	TArray<FPetCommandDispatchResult> DispatchSelected(const FPetCommand& CommandTemplate);

	int32 GetSelectedSlot() const { return SelectedSlot; }
	bool IsAllSlotsSelected() const { return bSelectAll; }
	APetCompanionCharacter* GetPetInSlot(int32 SlotNumber) const;
	FGuid GetSlotPetId(int32 SlotNumber) const;
	uint64 GetLastOrderSequence() const { return LastOrderSequence; }
	const TArray<FPetCommandDispatchResult>& GetLastDispatchResults() const { return LastDispatchResults; }

    /**
     * @brief 아이템을 선택한 Pet에게 전달하는 함수
     * @param TargetPet 아이템을 주고자 하는 Pet의 포인터
     * @param ItemData 아이템의 DataAsset 포인터
     * @todo
     * - 현재는 기본만 구현되어 있으며, 추후 변경 예정
     */
	UFUNCTION(Category = "Pet|Item")
	void GiveItemToPet(APetCompanionCharacter* TargetPet, FItemDataHandle ItemData);

    /**
     * @brief Pet 소유한 아이템을 제거하는 함수
     * @param TargetPet 아이템을 소유한 Pet 포인터
	 * @param InstanceId 제거하고자 하는 아이템 인스턴스의 GUID
	 * @details
	 * - UI 혹은 외부에서 아이템 제거를 요청할 때 사용한다. 
     * - 아이템 제거는 PetItemComponent의 RemoveItem을 호출하는 형태로 구현
     */
    UFUNCTION(BlueprintCallable, Category = "Pet|Item")
    void RemoveItemFromPet(APetCompanionCharacter* TargetPet, const FGuid& InstanceId);


    /**
     * @brief 현재 보유한 Pet List를 반환하는 함수
	 * @return Player가 소유한 Pet들의 포인터 배열
     */
    const TArray<TObjectPtr<APetCompanionCharacter>>& GetPetList() const { return PetList; } //UFUNCTION(BlueprintPure, Category = "Pet")

    /**
     * @brief 현재 활성화 된 Pet을 반환하는 함수
     * @return 활성화 된 Pet의 포인터, 없으면 nullptr
     * @todo
     * - 현재는 Pet이 하나로 0번째 Pet만 반환함
     * - 추후 UI 등에서 활성화된 Pet을 선택할 수 있도록 구현할 예정
     */
    UFUNCTION(BlueprintPure, Category = "Pet")
    APetCompanionCharacter* GetActivePet() const;

	/** 소유 Pet에게 성공한 변경만 통지합니다. 기존 노출 함수는 이 경로에 위임합니다. */
	bool TryGiveItemToPet(APetCompanionCharacter* TargetPet, FItemDataHandle ItemData);
	bool TryGivePreparedWeaponToPet(APetCompanionCharacter* TargetPet, FName RowName, const FGuid& RequestId);
	bool TryRemoveItemFromPet(APetCompanionCharacter* TargetPet, const FGuid& InstanceId);

    UFUNCTION(BlueprintPure, Category = "Pet")
    int32 GetPetCount() const { return PetList.Num(); }

    // Pet이 추가될 때 방송한다
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetAdded, UPetManagerComponent*);
    FOnPetAdded OnPetAdded;

    // Pet이 제거될 때 방송한다
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetRemoved, UPetManagerComponent*);
    FOnPetRemoved OnPetRemoved;

    // Pet이 아이템을 받을 때 혹은 제거될 때 방송한다
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetItemReceived, APetCompanionCharacter*);
    FOnPetItemReceived OnPetItemReceived;

	// 명령 대상 슬롯 선택이 변경될 때 방송한다
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandSelectionChanged, UPetManagerComponent*);
	FOnPetCommandSelectionChanged OnPetCommandSelectionChanged;

	// 명령 일괄 발령 직후 슬롯별 초기 수신 결과를 방송한다
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandDispatched, const TArray<FPetCommandDispatchResult>&);
	FOnPetCommandDispatched OnPetCommandDispatched;


public:

    UPROPERTY(EditDefaultsOnly, Category = "Pet|Config")
    TSubclassOf<APetCompanionCharacter> DefaultPetClass;

    UPROPERTY(EditDefaultsOnly, Category = "Pet|Config")
    float SpawnOffsetDistance = 120.f;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetCommandDispatchTestAccess;
#endif

	bool bEndingPlay = false;

	static constexpr int32 MaxPetSlots = 4;

	struct FPetSlot
	{
		FGuid RequestId;
		FGuid PetId;
	};

	FPetSlot PetSlots[MaxPetSlots]{};
	int32 SelectedSlot = 0;
	bool bSelectAll = false;
	bool bInitialSelectionMade = false;
	uint64 LastOrderSequence = 0;
	uint64 LastRecordedDispatchSequence = 0;
	TArray<FPetCommandDispatchResult> LastDispatchResults;

	int32 ReservePetSlot(const FGuid& RequestId);
	void ReleasePetSlot(int32 SlotNumber, const FGuid& RequestId);

	struct FPendingPetSpawn
	{
		int32 SlotNumber = 0;
		FName RowName = NAME_None;
		FName WeaponRow = NAME_None;
		TSoftObjectPtr<UPetBaseDataAsset> Data;
		TWeakObjectPtr<UWorld> World;
		TWeakObjectPtr<AController> Controller;
		TWeakObjectPtr<UClass> PetClass;
		TSharedPtr<FStreamableHandle> PetDataHandle;
		TSharedPtr<FWeaponEffectAssetPreloader> WeaponWork;
		TFunction<void(FGuid, APetCompanionCharacter*)> Completion;
	};

	TMap<FGuid, FPendingPetSpawn> PendingPetSpawns;
	void CompletePendingPetSpawn(FGuid RequestId, TSharedPtr<const FWeaponEffectAssetLease> Lease);
	APetCompanionCharacter* SpawnPreparedPet(FName RowName, UPetBaseDataAsset* PetData,
		TSharedPtr<const FWeaponEffectAssetLease> Lease, int32 SlotNumber, const FGuid& RequestId);

	UFUNCTION()
	void HandlePetDestroyed(AActor* DestroyedActor);

    UPROPERTY(VisibleAnywhere, Category = "Pet")
    TArray<TObjectPtr<APetCompanionCharacter>> PetList;

    FTransform CalculateSpawnTransform(int32 PetIndex) const;

    /**
     * @brief 아이템을 전달할 Pet을 선택하는 함수
	 * @param ItemData 전달할 Item의 DataAsset 포인터
     * @return 선택된 Pet의 포인터, 없으면 nullptr
     * @todo
     * - 현재는 GetActivePet()와 마찬가지로 0번재 Pet만 반환. 추후 UI를 구성하여 선택하도록 구현
     * - Selection Policy 패턴으로 확장
     */
    APetCompanionCharacter* SelectPetForItem(const UPetItemDataAsset* ItemData) const;

};
