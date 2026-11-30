/**
 * @file CombatDamageEvent.h
 * @brief 공격 출처와 대상 활성화 세대를 값으로 보존하는 공통 피해 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DamageEvents.h"
#include "Data/CombatStatusEffectTypes.h"
#include "GameplayTagContainer.h"

class AActor;
class AController;

enum class ECombatAttackOrigin : uint8
{
	BasicAttack,
	Direct,
	Area,
	DamageOverTime
};

/** 풀 재사용 이전에 캡처한 대상은 같은 Actor라도 다시 유효해지지 않습니다. */
struct BORNTOENDURE_API FCombatTargetRef
{
	TWeakObjectPtr<AActor> Actor;
	uint32 ActivationGeneration = 0;

	static FCombatTargetRef Capture(AActor* InActor);
	bool IsCurrent() const;
};

/** 발사 시 생성한 Pet 식별자는 원본 Actor가 사라진 뒤에도 피해 귀속에 사용합니다. */
struct BORNTOENDURE_API FCombatDamageContext
{
	FGuid AttackId;
	TWeakObjectPtr<AActor> SourceActor;
	TWeakObjectPtr<AController> SourceController;
	FName SourcePetRowName = NAME_None;
	FGuid SourcePetInstanceId;
	FGameplayTag Element;
	ECombatAttackOrigin Origin = ECombatAttackOrigin::BasicAttack;
	FCombatTargetRef Target;
	TArray<FCombatStatusApplication> StatusEffects;
};

/** TakeDamage 호출 동안 소유하는 불변 문맥이며 UObject 수명을 연장하지 않습니다. */
struct BORNTOENDURE_API FCombatDamageEvent : public FDamageEvent
{
	static constexpr int32 ClassID = 0x42544503;
	const FCombatDamageContext Context;

	explicit FCombatDamageEvent(const FCombatDamageContext& InContext);
	virtual int32 GetTypeID() const override;
	virtual bool IsOfType(int32 InID) const override;
};
