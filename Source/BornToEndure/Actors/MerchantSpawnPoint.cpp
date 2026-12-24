/**
 * @file MerchantSpawnPoint.cpp
 * @brief 주기적 상인 후보 스폰 포인트 액터의 기본 컴포넌트와 유효성 검사를 구현합니다.
 */

#include "Actors/MerchantSpawnPoint.h"

#include "Components/SceneComponent.h"

AMerchantSpawnPoint::AMerchantSpawnPoint()
{
	PrimaryActorTick.bCanEverTick = false;

	RootSceneComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootSceneComponent"));
	SetRootComponent(RootSceneComponent);
}

bool AMerchantSpawnPoint::IsSpawnCandidateEligible() const
{
	return bEnabled && FMath::IsFinite(Weight) && Weight > 0.f && !IsActorBeingDestroyed();
}
