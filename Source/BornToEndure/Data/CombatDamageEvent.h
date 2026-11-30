/**
 * @file CombatDamageEvent.h
 * @brief 공격 출처와 대상 활성화 세대 및 피격 결과를 보존하는 공통 피해 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DamageEvents.h"
#include "Data/CombatStatusEffectTypes.h"
#include "GameplayTagContainer.h"

class AActor;
class ABaseEnemyCharacter;
class AController;
struct FCombatHitResolver;

enum class ECombatAttackOrigin : uint8
{
	BasicAttack,
	Direct,
	Area,
	DamageOverTime,
	EffectChild,
	AreaTick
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

/** 대상의 활성화 세대와 수신자가 확정한 피해·처치 결과입니다. */
struct BORNTOENDURE_API FCombatHitResult
{
	FCombatTargetRef Target;
	FGuid AttackId;
	float AppliedDamage = 0.f;

	/** 실피해가 0이어도 수신자가 유효한 타격을 처리하면 true입니다. */
	bool bAcceptedHit = false;
	bool bKilled = false;
};

/** TakeDamage 호출 동안 소유하는 불변 문맥이며 UObject 수명을 연장하지 않습니다. */
struct BORNTOENDURE_API FCombatDamageEvent : public FDamageEvent
{
	static constexpr int32 ClassID = 0x42544503;
	const FCombatDamageContext Context;

	explicit FCombatDamageEvent(const FCombatDamageContext& InContext);
	virtual int32 GetTypeID() const override;
	virtual bool IsOfType(int32 InID) const override;

private:
	friend class ABaseEnemyCharacter;
	friend struct FCombatHitResolver;

	/** OutResult는 이 이벤트를 사용하는 동기 TakeDamage 호출이 끝날 때까지 유효해야 합니다. */
	FCombatDamageEvent(FCombatDamageContext&& InContext, FCombatHitResult& OutResult);

	FCombatHitResult* const CapturedResult = nullptr;
};
