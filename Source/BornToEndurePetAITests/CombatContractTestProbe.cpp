/**
 * @file CombatContractTestProbe.cpp
 * @brief 엔진 피해 알림값과 콜백 주입 순서를 검증에 전달합니다.
 */
#include "CombatContractTestProbe.h"

#include "Components/PrimitiveComponent.h"

void UCombatContractTestProbe::ReceiveAny(AActor*, float Damage, const UDamageType*, AController*, AActor*)
{
	++AnyCount;
	AnyDamage = Damage;
	if (OnAny)
	{
		OnAny();
	}
}

void UCombatContractTestProbe::ReceivePoint(AActor*, float Damage, AController*, FVector HitLocation,
	UPrimitiveComponent* HitComponent, FName Bone, FVector ShotDirection, const UDamageType*, AActor*)
{
	++PointCount;
	PointDamage = Damage;
	Location = HitLocation;
	Component = HitComponent;
	HitBone = Bone;
	Direction = ShotDirection;
	if (OnPoint)
	{
		OnPoint();
	}
}

void UCombatContractTestProbe::ReceiveRadial(AActor*, float Damage, const UDamageType*, FVector Origin,
	const FHitResult&, AController*, AActor*)
{
	++RadialCount;
	RadialDamage = Damage;
	Location = Origin;
	if (OnRadial)
	{
		OnRadial();
	}
}

void UCombatContractTestProbe::ReceiveOverlapEnd(AActor*, AActor*)
{
	if (OnOverlapEnded)
	{
		OnOverlapEnded();
	}
}

void UCombatContractTestProbe::ReceiveReward(const FEnemyRewardPayload&)
{
	if (OnReward)
	{
		OnReward();
	}
}

float ACombatContractForwardingEnemy::TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
	if (bSaveForwardedEvent && Event.IsOfType(FCombatDamageEvent::ClassID))
	{
		SavedForwardedEvent.Emplace(static_cast<const FCombatDamageEvent&>(Event));
	}
	if (OnForwarding)
	{
		OnForwarding();
	}
	return Super::TakeDamage(bPassZeroToSuper ? 0.f : Amount, Event, EventInstigator, Causer);
}

float ACombatContractForwardingPet::TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
	if (bRejectForwardedDamage)
	{
		return 0.f;
	}
	return Super::TakeDamage(Amount, Event, EventInstigator, Causer);
}
