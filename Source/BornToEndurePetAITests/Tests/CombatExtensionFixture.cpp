/**
 * @file CombatExtensionFixture.cpp
 * @brief 독립 수신자의 피해·상태와 신규 단발 파생 효과를 구현합니다.
 */
#include "CombatExtensionFixture.h"

#include "Combat/CombatDamageMath.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Components/SphereComponent.h"

ACombatExtensionReceiver::ACombatExtensionReceiver()
{
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("CombatBody"));
	SetRootComponent(Sphere);
	Sphere->SetSphereRadius(28.f);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_GameTraceChannel3);
	Sphere->SetCollisionResponseToAllChannels(ECR_Block);
	Status = CreateDefaultSubobject<UCombatStatusEffectComponent>(TEXT("Status"));
}

float ACombatExtensionReceiver::TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer)
{
	return FCombatHitResolver::ReceiveDamage(*this, *this, Amount, Event, EventInstigator, Causer);
}

bool ACombatExtensionReceiver::WasCombatGenerationKilled(uint32 InGeneration) const
{
	return InGeneration != 0 && InGeneration == KilledGeneration;
}

bool ACombatExtensionReceiver::TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context)
{
	return Status->TryApplyStatus(Spec, Context, 100.f);
}

void ACombatExtensionReceiver::ReuseLife()
{
	++Generation;
	ResetLegacyCombatHits();
	Status->ClearAllEffects();
	LastSource = {};
	Health = 100.f;
}

bool ACombatExtensionReceiver::CanWriteCombatHealth(const FCombatDamageContext& Context, AController*, AActor*) const
{
	return IsCombatLifeReady() && !bBlockHealthWrite && (!bBlockEffectChild || Context.Origin != ECombatAttackOrigin::EffectChild);
}

FCombatHitResult ACombatExtensionReceiver::CommitCombatHit(float Amount, const FCombatDamageContext& Context,
	const FDamageEvent&, AController*, AActor*)
{
	const float Previous = Health;
	Health -= BTECombatDamage::Calculate(Amount, 0.f, 0.0, Health);
	LastSource = Context;
	FCombatHitResult Result;
	Result.AttackId = Context.AttackId;
	Result.Target = Context.Target;
	Result.AppliedDamage = Previous - Health;
	Result.bAcceptedHit = true;
	Result.bKilled = Health <= 0.f;
	if (Result.bKilled)
	{
		KilledGeneration = Generation;
	}
	if (OnCommitted)
	{
		OnCommitted();
	}
	return Result;
}

bool UCombatExtensionSingleHopEffect::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

bool UCombatExtensionSingleHopEffect::SupportsScope(EWeaponProcScope Scope) const
{
	return Scope == EWeaponProcScope::PerAttack;
}

bool UCombatExtensionSingleHopEffect::PrepareOnHit(FWeaponEffectExecution& Execution) const
{
	const bool bHasTarget = Execution.PrepareOtherTarget(300.f, 1.f);
	if (bHasTarget && bProbeUnauthorizedPreparation)
	{
		Execution.HitSelectedTarget();
	}
	return bHasTarget;
}

void UCombatExtensionSingleHopEffect::ExecuteOnHit(FWeaponEffectExecution& Execution) const
{
	Execution.HitSelectedTarget();
}
