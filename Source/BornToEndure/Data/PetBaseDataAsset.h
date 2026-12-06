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
class UStateTree;
class UPetProjectileItemDataAsset;
class UPetActiveSkillDataAsset;

/** Pet AI 실행기 선택 열거형. 기존 직렬화 자산 호환을 위해 BehaviorTree를 기본값으로 유지합니다. */
UENUM(BlueprintType)
enum class EPetAIExecutorType : uint8
{
	BehaviorTree = 0,
	StateTree
};


/** StateTree Pet의 복귀 거리·대형·재시도 조정값입니다. */
USTRUCT()
struct BORNTOENDURE_API FPetReturnSettings
{
	GENERATED_BODY()

	/** 복귀 상태의 진입·해제 및 활동 제한에 사용하는 거리(cm). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float ArrivalRadius = 250.f;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float ReturnStartRadius = 800.f;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float ActivityRadius = 1000.f;

	/** 각 슬롯의 Player 로컬 오프셋(cm). 슬롯 1부터 순서대로 사용합니다. */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	TArray<FVector> FollowOffsets = {
		FVector(130.f, -130.f, 0.f), FVector(130.f, 130.f, 0.f),
		FVector(-130.f, -130.f, 0.f), FVector(-130.f, 130.f, 0.f)
	};

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float RecheckSeconds = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float RetrySeconds = 1.f;

	bool IsValid() const
	{
		return FMath::IsFinite(ArrivalRadius) && FMath::IsFinite(ReturnStartRadius)
			&& FMath::IsFinite(ActivityRadius) && 0.f <= ArrivalRadius && ArrivalRadius < ReturnStartRadius
			&& ReturnStartRadius <= ActivityRadius && FollowOffsets.Num() == 4
			&& !FollowOffsets.ContainsByPredicate([](const FVector& Offset) { return Offset.ContainsNaN(); })
			&& FMath::IsFinite(RecheckSeconds) && RecheckSeconds > 0.f
			&& FMath::IsFinite(RetrySeconds) && RetrySeconds > 0.f;
	}
};

/** Free 전술 배회 후보 탐색의 거리 및 질의 상한 조정값입니다. */
USTRUCT()
struct BORNTOENDURE_API FPetRoamSettings
{
	GENERATED_BODY()

	/** 배회 후보 탐색 반경(cm). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float RoamSearchRadius = 600.f;

	/** 현재 위치에서 요구하는 최소 배회 이동 거리(cm). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float MinRoamDistance = 150.f;

	/** 배회 후보 1회 묶음 탐색의 최대 질의 횟수. */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	int32 MaxRoamAttempts = 8;

	bool IsValid() const
	{
		return FMath::IsFinite(RoamSearchRadius) && RoamSearchRadius > 0.f
			&& FMath::IsFinite(MinRoamDistance) && MinRoamDistance > 0.f
			&& MinRoamDistance <= RoamSearchRadius
			&& MaxRoamAttempts >= 1;
	}
};

/** Pet의 메시, 스탯, 장비 및 선택 실행기 설정을 정의합니다. */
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
	EPetAIExecutorType AIExecutorType = EPetAIExecutorType::BehaviorTree;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI")
	TSoftObjectPtr<UBehaviorTree> BehaviorTree;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AI")
	TSoftObjectPtr<UStateTree> StateTree;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	FPetReturnSettings ReturnSettings;

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	FPetRoamSettings RoamSettings;

	/** StateTree 실행기 선택 여부를 반환합니다. */
	bool UsesStateTreeExecutor() const
	{
		return AIExecutorType == EPetAIExecutorType::StateTree;
	}

	/** 현재 선택된 실행기 자산의 SoftObjectPath를 반환합니다. */
	FSoftObjectPath GetSelectedAIAssetPath() const
	{
		return UsesStateTreeExecutor() ? StateTree.ToSoftObjectPath() : BehaviorTree.ToSoftObjectPath();
	}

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
