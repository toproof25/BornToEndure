/**
 * @file MerchantSpawnLocationResolver.cpp
 * @brief 고정 후보 스폰 포인트와 NavMesh 기반 랜덤 위치 선택 로직을 구현합니다.
 */

#include "Core/MerchantSpawnLocationResolver.h"

#include "Actors/MerchantSpawnPoint.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "Item/EnemySpawner.h"
#include "NavigationSystem.h"

bool FDefaultMerchantSpawnLocationProvider::TryResolveSpawnTransform(
	UWorld& World,
	const FMerchantSpawnSettings& Settings,
	const AActor* ReferenceActor,
	const AMerchantSpawnPoint* LastSelectedPoint,
	FMerchantSpawnCandidateResult& OutResult) const
{
	OutResult = FMerchantSpawnCandidateResult();

	// 설정된 위치 선택 모드에 따라 고정 포인트 또는 랜덤 NavMesh 탐색 분기
	switch (Settings.LocationMode)
	{
	case EMerchantSpawnLocationMode::FixedCandidatePoints:
		return TryResolveFixedCandidatePoint(World, Settings, LastSelectedPoint, OutResult);

	case EMerchantSpawnLocationMode::FixedPointsWithRandomFallback:
		if (TryResolveFixedCandidatePoint(World, Settings, LastSelectedPoint, OutResult))
		{
			return true;
		}
		return TryResolveRandomReachableLocation(World, Settings, ReferenceActor, OutResult);

	case EMerchantSpawnLocationMode::RandomReachable:
	default:
		return TryResolveRandomReachableLocation(World, Settings, ReferenceActor, OutResult);
	}
}

bool FDefaultMerchantSpawnLocationProvider::IsLocationClearForMerchant(
	const UWorld& World,
	const FVector& FloorLocation,
	const FMerchantSpawnSettings& Settings,
	const AActor* IgnoredActor)
{
	const float Radius = FMath::IsFinite(Settings.PlacementClearanceRadiusCm)
		? FMath::Max(10.f, Settings.PlacementClearanceRadiusCm)
		: 55.f;
	const float HalfHeight = FMath::IsFinite(Settings.PlacementClearanceHalfHeightCm)
		? FMath::Max(10.f, Settings.PlacementClearanceHalfHeightCm)
		: 90.f;

	// 지면 접점 바로 위에서 장애물·폰 겹침 여부 검사
	const FVector CapsuleCenter = FloorLocation + FVector(0.0, 0.0, HalfHeight + 5.0);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(MerchantSpawnClearance), false);
	if (IsValid(IgnoredActor))
	{
		QueryParams.AddIgnoredActor(IgnoredActor);
	}

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);
	ObjectParams.AddObjectTypesToQuery(ECC_GameTraceChannel3);
	ObjectParams.AddObjectTypesToQuery(ECC_GameTraceChannel4);

	return !World.OverlapAnyTestByObjectType(CapsuleCenter, FQuat::Identity, ObjectParams, Capsule, QueryParams);
}

bool FDefaultMerchantSpawnLocationProvider::TryResolveFixedCandidatePoint(
	UWorld& World,
	const FMerchantSpawnSettings& Settings,
	const AMerchantSpawnPoint* LastSelectedPoint,
	FMerchantSpawnCandidateResult& OutResult)
{
	// 유효하고 활성화된 고정 스폰 포인트 수집
	TArray<AMerchantSpawnPoint*> EligiblePoints;
	for (TActorIterator<AMerchantSpawnPoint> It(&World); It; ++It)
	{
		AMerchantSpawnPoint* Point = *It;
		if (!IsValid(Point) || !Point->IsSpawnCandidateEligible())
		{
			continue;
		}

		if (Settings.bValidateClearanceOnFixedPoints
			&& !IsLocationClearForMerchant(World, Point->GetActorLocation(), Settings, Point))
		{
			continue;
		}

		EligiblePoints.Add(Point);
	}

	if (EligiblePoints.IsEmpty())
	{
		return false;
	}

	// 후보가 2개 이상이면 직전 스폰 포인트의 연속 재선택 방지
	TArray<AMerchantSpawnPoint*> FilteredPoints;
	if (EligiblePoints.Num() > 1 && IsValid(LastSelectedPoint))
	{
		for (AMerchantSpawnPoint* Point : EligiblePoints)
		{
			if (Point != LastSelectedPoint)
			{
				FilteredPoints.Add(Point);
			}
		}
	}
	const TArray<AMerchantSpawnPoint*>& Pool = FilteredPoints.IsEmpty() ? EligiblePoints : FilteredPoints;

	// 가중치 합산 후 랜덤 선택
	double TotalWeight = 0.0;
	for (const AMerchantSpawnPoint* Point : Pool)
	{
		TotalWeight += static_cast<double>(Point->Weight);
	}
	if (TotalWeight <= 0.0)
	{
		return false;
	}

	double Roll = FMath::FRand() * TotalWeight;
	AMerchantSpawnPoint* Chosen = Pool.Last();
	for (AMerchantSpawnPoint* Point : Pool)
	{
		Roll -= static_cast<double>(Point->Weight);
		if (Roll <= 0.0)
		{
			Chosen = Point;
			break;
		}
	}

	const float GroundOffset = FMath::IsFinite(Settings.GroundZOffsetCm) ? Settings.GroundZOffsetCm : 0.f;
	const FVector FinalLocation = Chosen->GetActorLocation() + FVector(0.0, 0.0, GroundOffset);

	OutResult.bFound = true;
	OutResult.SpawnTransform = FTransform(Chosen->GetActorRotation(), FinalLocation, FVector::OneVector);
	OutResult.SelectedPoint = Chosen;
	OutResult.ResolvedMode = EMerchantSpawnLocationMode::FixedCandidatePoints;
	return true;
}

bool FDefaultMerchantSpawnLocationProvider::TryResolveRandomReachableLocation(
	UWorld& World,
	const FMerchantSpawnSettings& Settings,
	const AActor* ReferenceActor,
	FMerchantSpawnCandidateResult& OutResult)
{
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
	const float SearchRadius = FMath::IsFinite(Settings.SearchRadiusCm) ? Settings.SearchRadiusCm : 0.f;
	if (!Navigation || SearchRadius <= 0.f)
	{
		return false;
	}

	// 탐색 기준점 후보 구성 (플레이어 -> 설정 원점 -> PlayerStart -> EnemySpawner -> 월드 원점)
	TArray<FVector> AnchorCandidates;
	if (Settings.bUsePlayerAsSearchCenter && IsValid(ReferenceActor))
	{
		AnchorCandidates.Add(ReferenceActor->GetActorLocation());
	}
	AnchorCandidates.Add(Settings.SearchOrigin);
	for (TActorIterator<APlayerStart> It(&World); It; ++It)
	{
		if (IsValid(*It))
		{
			AnchorCandidates.Add(It->GetActorLocation());
			break;
		}
	}
	for (TActorIterator<AEnemySpawner> It(&World); It; ++It)
	{
		if (IsValid(*It))
		{
			AnchorCandidates.Add(It->GetActorLocation());
			break;
		}
	}
	AnchorCandidates.Add(FVector::ZeroVector);

	FNavLocation NavAnchor;
	bool bHasNavAnchor = false;
	const FVector ProjectExtent(300.f, 300.f, 500.f);
	for (const FVector& Anchor : AnchorCandidates)
	{
		if (!Anchor.ContainsNaN() && Navigation->ProjectPointToNavigation(Anchor, NavAnchor, ProjectExtent))
		{
			bHasNavAnchor = true;
			break;
		}
	}
	if (!bHasNavAnchor)
	{
		return false;
	}

	// 최소 거리 및 충돌 여유 조건을 만족하는 랜덤 도달 가능 위치 탐색
	const int32 Attempts = FMath::Clamp(Settings.MaxPlacementAttempts, 1, 64);
	const float MinPlayerDistSq = (IsValid(ReferenceActor) && FMath::IsFinite(Settings.MinDistanceFromPlayerCm) && Settings.MinDistanceFromPlayerCm > 0.f)
		? FMath::Square(Settings.MinDistanceFromPlayerCm)
		: 0.f;
	const float GroundOffset = FMath::IsFinite(Settings.GroundZOffsetCm) ? Settings.GroundZOffsetCm : 0.f;

	bool bHasFallback = false;
	FVector FallbackFloor = FVector::ZeroVector;

	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		FNavLocation CandidateNav;
		if (!Navigation->GetRandomReachablePointInRadius(NavAnchor.Location, SearchRadius, CandidateNav))
		{
			continue;
		}

		if (!IsLocationClearForMerchant(World, CandidateNav.Location, Settings))
		{
			continue;
		}

		if (MinPlayerDistSq > 0.f && IsValid(ReferenceActor))
		{
			const double Dist2DSq = FVector::DistSquared2D(CandidateNav.Location, ReferenceActor->GetActorLocation());
			if (Dist2DSq < static_cast<double>(MinPlayerDistSq))
			{
				// 최소 거리 미달이라도 여유 공간은 확보된 예비 후보로 보관
				if (!bHasFallback)
				{
					bHasFallback = true;
					FallbackFloor = CandidateNav.Location;
				}
				continue;
			}
		}

		const FVector FinalLocation = CandidateNav.Location + FVector(0.0, 0.0, GroundOffset);
		OutResult.bFound = true;
		OutResult.SpawnTransform = FTransform(ComputeSpawnRotation(FinalLocation, Settings, ReferenceActor), FinalLocation, FVector::OneVector);
		OutResult.SelectedPoint.Reset();
		OutResult.ResolvedMode = EMerchantSpawnLocationMode::RandomReachable;
		return true;
	}

	if (bHasFallback)
	{
		const FVector FinalLocation = FallbackFloor + FVector(0.0, 0.0, GroundOffset);
		OutResult.bFound = true;
		OutResult.SpawnTransform = FTransform(ComputeSpawnRotation(FinalLocation, Settings, ReferenceActor), FinalLocation, FVector::OneVector);
		OutResult.SelectedPoint.Reset();
		OutResult.ResolvedMode = EMerchantSpawnLocationMode::RandomReachable;
		return true;
	}

	return false;
}

FRotator FDefaultMerchantSpawnLocationProvider::ComputeSpawnRotation(
	const FVector& SpawnLocation,
	const FMerchantSpawnSettings& Settings,
	const AActor* ReferenceActor)
{
	if (!Settings.bFacePlayerOnSpawn || !IsValid(ReferenceActor))
	{
		return FRotator::ZeroRotator;
	}

	FVector ToPlayer = ReferenceActor->GetActorLocation() - SpawnLocation;
	ToPlayer.Z = 0.0;
	if (ToPlayer.IsNearlyZero())
	{
		return FRotator::ZeroRotator;
	}

	return ToPlayer.Rotation();
}
