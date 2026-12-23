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
class UNiagaraSystem;
class USoundBase;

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

	/** 배회 후보 탐색 실패 후 재시도까지 대기하는 시간(초). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float RoamRetryInterval = 2.0f;

	/** 배회 목적지 도착 허용 반경(cm). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float RoamAcceptanceRadius = 60.f;

	bool IsValid() const
	{
		return FMath::IsFinite(RoamSearchRadius) && RoamSearchRadius > 0.f
			&& FMath::IsFinite(MinRoamDistance) && MinRoamDistance > 0.f
			&& MinRoamDistance <= RoamSearchRadius
			&& MaxRoamAttempts >= 1
			&& FMath::IsFinite(RoamRetryInterval) && RoamRetryInterval > 0.f
			&& FMath::IsFinite(RoamAcceptanceRadius) && RoamAcceptanceRadius > 0.f;
	}
};

/** StateTree Pet의 자율 전투 탐지, 공격 지점 탐색 및 재시도 유예 조정값입니다. */
USTRUCT()
struct BORNTOENDURE_API FPetCombatAISettings
{
	GENERATED_BODY()

	/** 펫 중심 자율 적 탐지 반경(cm). 실제 질의 반경은 AttackRange와 최댓값을 사용합니다. */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float DetectionRadius = 1000.f;

	/** 펫 중심 적 탐지 주기(초). 슬롯별로 위상을 분산합니다. */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float DetectionInterval = 0.25f;

	/** 실패한 적 세대에 대한 재탐색 유예 시간(초). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float FailedTargetRetrySeconds = 1.5f;

	/** 적 주변에서 검사할 최대 공격 지점 후보 수. */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	int32 MaxAttackPointCandidates = 8;

	/** Guard/Follow 복귀 경계와의 왕복을 막기 위한 내측 여유 거리(cm). */
	UPROPERTY(EditDefaultsOnly, Category = "AI")
	float GuardBoundaryTolerance = 40.f;

	bool IsValid() const
	{
		return FMath::IsFinite(DetectionRadius) && DetectionRadius > 0.f
			&& FMath::IsFinite(DetectionInterval) && DetectionInterval > 0.f
			&& FMath::IsFinite(FailedTargetRetrySeconds) && FailedTargetRetrySeconds > 0.f
			&& MaxAttackPointCandidates >= 1
			&& FMath::IsFinite(GuardBoundaryTolerance) && GuardBoundaryTolerance >= 0.f;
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

	UPROPERTY(EditDefaultsOnly, Category = "AI")
	FPetCombatAISettings CombatSettings;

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

	/** 피격·다운 시 재생할 선택적 연출 에셋입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> HitNiagara;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> DownedNiagara;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> DownedSound;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override
    {
        return FPrimaryAssetId(FPrimaryAssetType("PetData"), GetFName());
    }

	FText GetPetName() const { return FText::FromString("Test"); }
};
