/**
 * @file MerchantSpawnTypes.h
 * @brief 주기적 상인 스폰 설정, 위치 선택 전략 열거형 및 후보 결과를 정의합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

#include "MerchantSpawnTypes.generated.h"

class AMerchant;
class AMerchantSpawnPoint;

/** 주기적 상인 스폰 위치 선택 방식입니다. */
UENUM(BlueprintType)
enum class EMerchantSpawnLocationMode : uint8
{
	/** 맵의 이동 가능한 NavMesh 범위에서 랜덤 위치를 선택합니다. */
	RandomReachable UMETA(DisplayName = "RandomReachable"),

	/** 월드에 배치된 AMerchantSpawnPoint 후보 중 하나를 가중치 랜덤 선택합니다. */
	FixedCandidatePoints UMETA(DisplayName = "FixedCandidatePoints"),

	/** 배치된 AMerchantSpawnPoint 후보를 우선 사용하고, 없으면 RandomReachable로 폴백합니다. */
	FixedPointsWithRandomFallback UMETA(DisplayName = "FixedPointsWithRandomFallback")
};

/** 상인 퇴장 사유입니다. */
UENUM(BlueprintType)
enum class EMerchantDespawnReason : uint8
{
	DurationExpired UMETA(DisplayName = "DurationExpired"),
	GameEnded UMETA(DisplayName = "GameEnded"),
	ExternalDestruction UMETA(DisplayName = "ExternalDestruction"),
	ManualDebug UMETA(DisplayName = "ManualDebug")
};

/** GameMode에서 관리하는 주기적 상인 스폰·퇴장 정책 설정입니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FMerchantSpawnSettings
{
	GENERATED_BODY()

	/** true이면 Playing 상태에서 주기적으로 상인을 스폰·퇴장시킵니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	bool bEnablePeriodicMerchant = false;

	/** 스폰할 상인 액터 클래스입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	TSubclassOf<AMerchant> MerchantClass;

	/** 스폰 위치 결정 전략입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	EMerchantSpawnLocationMode LocationMode = EMerchantSpawnLocationMode::FixedPointsWithRandomFallback;

	/** StartGame 이후 첫 상인 등장까지의 대기 시간(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant", meta = (ClampMin = "0.0"))
	float InitialSpawnDelaySeconds = 20.0f;

	/** 상인 퇴장 후 다음 등장까지의 대기 간격(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant", meta = (ClampMin = "0.1"))
	float SpawnIntervalSeconds = 40.0f;

	/** 등장한 상인이 맵에 머무는 유지 시간(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant", meta = (ClampMin = "0.1"))
	float ActiveDurationSeconds = 25.0f;

	/** 유효한 위치를 찾지 못했을 때 재시도할 대기 시간(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant", meta = (ClampMin = "0.1"))
	float RetryDelayOnPlacementFailureSeconds = 5.0f;

	/** RandomReachable 모드에서 탐색 기준점 기준 최대 탐색 반경(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement", meta = (ClampMin = "100.0"))
	float SearchRadiusCm = 1600.0f;

	/** RandomReachable 모드에서 플레이어와 유지할 최소 수평 거리(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement", meta = (ClampMin = "0.0"))
	float MinDistanceFromPlayerCm = 350.0f;

	/** 스폰 위치 충돌 여유 검사에 사용할 캡슐 반경(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement", meta = (ClampMin = "10.0"))
	float PlacementClearanceRadiusCm = 55.0f;

	/** 스폰 위치 충돌 여유 검사에 사용할 캡슐 반높이(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement", meta = (ClampMin = "10.0"))
	float PlacementClearanceHalfHeightCm = 90.0f;

	/** 지면/스폰 포인트 위치에 추가로 더할 Z 오프셋(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement")
	float GroundZOffsetCm = 0.0f;

	/** 랜덤 위치 탐색 최대 시도 횟수입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement", meta = (ClampMin = "1", ClampMax = "64"))
	int32 MaxPlacementAttempts = 16;

	/** true이면 플레이어 현재 위치를 탐색 기준점으로 사용합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement")
	bool bUsePlayerAsSearchCenter = true;

	/** 플레이어를 기준으로 쓰지 않거나 플레이어가 없을 때 사용할 월드 탐색 원점입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement")
	FVector SearchOrigin = FVector::ZeroVector;

	/** true이면 RandomReachable 스폰 시 플레이어 방향을 바라보도록 Yaw를 맞춥니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement")
	bool bFacePlayerOnSpawn = true;

	/** true이면 FixedCandidatePoints 후보에도 충돌 여유 검사를 적용합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant|Placement")
	bool bValidateClearanceOnFixedPoints = true;

	/** true이면 주기적 상인이 활성화된 월드에서 맵에 미리 배치된 상인을 숨기고 상호작용을 비활성화합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	bool bSuppressMapPlacedMerchantsWhenPeriodicEnabled = true;

	/** true이면 상인 등장·퇴장 시 공용 안내 배너를 방송합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	bool bBroadcastAnnouncements = true;
};

/** 상인 스폰 위치 탐색 결과입니다. */
struct BORNTOENDURE_API FMerchantSpawnCandidateResult
{
	bool bFound = false;
	FTransform SpawnTransform = FTransform::Identity;
	TWeakObjectPtr<AMerchantSpawnPoint> SelectedPoint;
	EMerchantSpawnLocationMode ResolvedMode = EMerchantSpawnLocationMode::RandomReachable;
};

/** 상인 스폰 위치 선택을 추상화하는 전략 인터페이스입니다. */
class BORNTOENDURE_API IMerchantSpawnLocationProvider
{
public:
	virtual ~IMerchantSpawnLocationProvider() = default;

	/**
	 * 다음 상인이 스폰될 유효한 월드 Transform을 결정합니다.
	 * @param World 대상 월드
	 * @param Settings 주기적 상인 스폰 설정
	 * @param ReferenceActor 플레이어 등 기준 액터(nullable)
	 * @param LastSelectedPoint 직전에 선택된 고정 스폰 포인트(연속 중복 회피용, nullable)
	 * @param OutResult 성공 시 채워지는 위치·선택 포인트 결과
	 * @return 유효한 스폰 위치를 찾았으면 true
	 */
	virtual bool TryResolveSpawnTransform(
		UWorld& World,
		const FMerchantSpawnSettings& Settings,
		const AActor* ReferenceActor,
		const AMerchantSpawnPoint* LastSelectedPoint,
		FMerchantSpawnCandidateResult& OutResult) const = 0;
};
