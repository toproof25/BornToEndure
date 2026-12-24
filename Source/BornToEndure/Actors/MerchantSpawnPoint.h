/**
 * @file MerchantSpawnPoint.h
 * @brief 주기적 상인 스폰 시 후보 위치로 사용할 수 있는 디자이너 배치용 스폰 포인트를 선언합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "MerchantSpawnPoint.generated.h"

class USceneComponent;

UCLASS(Blueprintable)
class BORNTOENDURE_API AMerchantSpawnPoint : public AActor
{
	GENERATED_BODY()

public:
	AMerchantSpawnPoint();

	/** 이 스폰 포인트의 활성화 여부입니다. false이면 후보 추첨에서 제외됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MerchantSpawn")
	bool bEnabled = true;

	/** 고정 후보 지점 추첨 시 사용할 가중치입니다. 0 이하이면 제외됩니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MerchantSpawn", meta = (ClampMin = "0.0"))
	float Weight = 1.0f;

	/** 디버그 및 로그 식별용 선택적 포인트 ID입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MerchantSpawn")
	FName PointId = NAME_None;

	bool IsSpawnCandidateEligible() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "MerchantSpawn")
	TObjectPtr<USceneComponent> RootSceneComponent;
};
