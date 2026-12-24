/**
 * @file MerchantSpawnLocationResolver.h
 * @brief NavMesh 랜덤 위치 및 배치된 AMerchantSpawnPoint 후보를 처리하는 기본 스폰 위치 제공자를 선언합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "Core/MerchantSpawnTypes.h"

/**
 * RandomReachable, FixedCandidatePoints, FixedPointsWithRandomFallback 모드를 지원하는 기본 위치 선택기입니다.
 */
class BORNTOENDURE_API FDefaultMerchantSpawnLocationProvider : public IMerchantSpawnLocationProvider
{
public:
	virtual bool TryResolveSpawnTransform(
		UWorld& World,
		const FMerchantSpawnSettings& Settings,
		const AActor* ReferenceActor,
		const AMerchantSpawnPoint* LastSelectedPoint,
		FMerchantSpawnCandidateResult& OutResult) const override;

	static bool IsLocationClearForMerchant(
		const UWorld& World,
		const FVector& FloorLocation,
		const FMerchantSpawnSettings& Settings,
		const AActor* IgnoredActor = nullptr);

private:
	static bool TryResolveFixedCandidatePoint(
		UWorld& World,
		const FMerchantSpawnSettings& Settings,
		const AMerchantSpawnPoint* LastSelectedPoint,
		FMerchantSpawnCandidateResult& OutResult);

	static bool TryResolveRandomReachableLocation(
		UWorld& World,
		const FMerchantSpawnSettings& Settings,
		const AActor* ReferenceActor,
		FMerchantSpawnCandidateResult& OutResult);

	static FRotator ComputeSpawnRotation(
		const FVector& SpawnLocation,
		const FMerchantSpawnSettings& Settings,
		const AActor* ReferenceActor);
};
