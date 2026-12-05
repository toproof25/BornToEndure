/**
 * @file PetSynergyDataAsset.h
 * @brief Pet의 보유 태그로 활성화되는 시너지 단계와 보너스를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Stat/PetStatTypes.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "PetSynergyDataAsset.generated.h"


class UPetActiveSkillDataAsset;

/**
 * @brief 시너지 하나를 정의하는 DataAsset
 * - 시너지 이름, 발동 조건(태그 + 개수), 효과(스탯 증감, 공격 변화) 등을 포함
 * - 시너지의 발동 조건을 TMap<FGameplayTag, int32>로 표현하여 유연하게 여러 조건을 지원
 * - 코드를 수정하지 않고 에디터에서 새로운 시너지를 쉽게 추가할 수 있도록 설계
 * - PetItemComponent가 모든 SynergyData 에셋을 로드하여 조건을 검사
 */
UCLASS(BlueprintType)
class BORNTOENDURE_API UPetSynergyDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy")
    FText SynergyName;

	/** 같은 그룹은 조건을 충족한 단계 중 하나만 적용합니다. 빈 태그는 독립 정의입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Condition")
	FGameplayTag SynergyGroup;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Condition")
	int32 TierThreshold = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Condition")
	int32 Priority = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Condition")
	bool bCountEquippedWeapon = false;

    /**
     * @brief 시너지 발동 조건에 대한 TMap
     * Key: GameplayTag (예: "Item.Element.Fire")
     * Value: 필요한 개수 (예: 3)
     */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Condition")
    TMap<FGameplayTag, int32> RequiredTagCounts;

    /**
     * @brief 시너지 발동 시 적용되는 스탯 증감
     */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Effect")
    TArray<FStatModifier> StatBonuses;

    /**
     * @brief 시너지 발동 시 변화되는 공격 수정자 데이터
     */
    //UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Effect")
    //FWeaponModifierData WeaponBonus;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Active Skill")
	FName RequiredPetRowName = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Active Skill")
	FName RequiredDefaultSkillId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Active Skill")
	TSoftObjectPtr<UPetActiveSkillDataAsset> ActiveSkillOverride;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Synergy|Active Skill")
	int32 ActiveSkillPriority = 0;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType("PetSynergy"), GetFName());
    }
};
