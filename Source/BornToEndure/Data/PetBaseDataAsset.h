/**
 * @file PetBaseDataAsset.h
 * @brief Pet의 기본 데이터 에셋 헤더
 * @author toproof (kmnlmn123@gmail.com)
 * @date 2026-04-20
 * @details
 * - 이 파일은 Pet들의 기본 데이터를 정의
 */

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Stat/PetStatTypes.h"
#include "PetBaseDataAsset.generated.h"

class USkeletalMesh;
class UTexture2D;
class UBehaviorTree;
class UPetProjectileItemDataAsset;
class UPetActiveSkillDataAsset;


/**
 * @brief Pet의 기본 데이터 에셋 클래스
 * - Pet의 이름, 아이콘, 메시, 스탯, AI 행동 트리 등을 정의
 */
UCLASS(BlueprintType)
class BORNTOENDURE_API UPetBaseDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visual")
    TSoftObjectPtr<USkeletalMesh> PetMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
    FPetBaseStatSheet BaseStats;

	/** 0~1 비율. 미설정 속성은 저항 0입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	TMap<FGameplayTag, float> ElementResistances;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI")
    TSoftObjectPtr<UBehaviorTree> BehaviorTree;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Combat")
	FName StartWeaponID;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	TSoftObjectPtr<UPetActiveSkillDataAsset> DefaultActiveSkill;

	/** 아이템에서 계산한 주 속성과 별개인 펫의 고정 특화 속성입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	FGameplayTag SpecialtyElementTag;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType("PetData"), GetFName());
    }

	FText GetPetName() const { return FText::FromString("Test"); }
};
