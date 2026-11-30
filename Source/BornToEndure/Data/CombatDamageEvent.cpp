/**
 * @file CombatDamageEvent.cpp
 * @brief 공통 피해 이벤트의 타입과 현재 활성화된 대상의 유효성을 판정합니다.
 */
#include "Data/CombatDamageEvent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"

FCombatTargetRef FCombatTargetRef::Capture(AActor* InActor)
{
	FCombatTargetRef Result;
	Result.Actor = InActor;
	if (const ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(InActor))
	{
		Result.ActivationGeneration = Enemy->GetActivationGeneration();
	}
	return Result;
}

bool FCombatTargetRef::IsCurrent() const
{
	const AActor* Target = Actor.Get();
	if (!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->CanBeDamaged())
	{
		return false;
	}
	if (const ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Target))
	{
		return Enemy->IsCombatReady() && ActivationGeneration == Enemy->GetActivationGeneration();
	}
	return true;
}

FCombatDamageEvent::FCombatDamageEvent(const FCombatDamageContext& InContext)
	: Context(InContext)
{
}

int32 FCombatDamageEvent::GetTypeID() const
{
	return ClassID;
}

bool FCombatDamageEvent::IsOfType(int32 InID) const
{
	return InID == ClassID || FDamageEvent::IsOfType(InID);
}
