/**
 * @file CombatStatusEffectComponent.h
 * @brief 수신자별 상태이상의 중첩, 예약, 만료와 활성 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/CombatDamageEvent.h"
#include "Engine/TimerHandle.h"
#include "CombatStatusEffectComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCombatStatusChanged, FGameplayTag, int32);

UCLASS()
class BORNTOENDURE_API UCombatStatusEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** 검증된 공격 스냅샷을 적용합니다. MaxHealth는 적용 시점의 대상 최대 체력입니다. */
	bool TryApplyStatus(const FCombatStatusApplication& Application, const FCombatDamageContext& Context, float TargetMaxHealth);

	/** 현재 타이머와 효과를 회수합니다. 반복 호출해도 안전합니다. */
	void ClearAllEffects();

	bool HasStatus(FGameplayTag StatusTag) const;

	/** 활성 이동 효과의 고정 감소량(cm/s)과 합성 배율을 반환합니다. */
	void GetMoveSpeedAdjustment(float& OutFlatReduction, float& OutMultiplier) const;

	FOnCombatStatusChanged OnStatusChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FFireBurningMigrationTest;

	struct FActiveStatusEffect
	{
		FCombatStatusEffectSpec Spec;
		FCombatDamageContext Source;
		double ExpiresAt = 0.0;
		double NextDamageAt = TNumericLimits<double>::Max();
		double DamagePerStack = 0.0;
		uint64 Revision = 0;
		int32 Stacks = 1;
		int32 Executions = 0;
	};

	void ScheduleNextEvent();
	void ProcessDueEffects();

	TMap<FGameplayTag, FActiveStatusEffect> ActiveEffects;
	FTimerHandle EffectTimerHandle;
	uint64 NextRevision = 0;
};
