/**
 * @file CombatStatusEffectComponent.h
 * @brief 수신자별 상태이상의 중첩, 예약, 만료와 활성 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Data/CombatDamageEvent.h"
#include "Data/CombatStatusEffectTypes.h"
#include "Data/PresentationCueTypes.h"
#include "Engine/TimerHandle.h"
#include "CombatStatusEffectComponent.generated.h"

class UNiagaraComponent;
class USceneComponent;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnCombatStatusChanged, FGameplayTag, int32);

UCLASS()
class BORNTOENDURE_API UCombatStatusEffectComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/**
	 * 발동이 확정된 상태를 현재 대상에 부착하거나 갱신합니다.
	 * @param Spec 공통 수명과 적용할 효과 항목을 담은 상태 정의입니다.
	 * @param Context 공격 출처와 대상의 활성화 세대입니다.
	 * @param TargetMaxHealth 적용 시점의 대상 최대 체력입니다.
	 * @param LoopCue 상태 유지 동안 대상에 부착할 선택적 지속 연출 큐입니다.
	 * @param TickCue 주기 피해 실행 시 재생할 선택적 단발 연출 큐입니다.
	 * @return 부착 또는 갱신되면 true입니다.
	 */
	bool TryApplyStatus(
		const FCombatStatusEffectSpec& Spec,
		const FCombatDamageContext& Context,
		float TargetMaxHealth,
		const FPresentationCue* LoopCue = nullptr,
		const FPresentationCue* TickCue = nullptr);

	/** 현재 타이머와 효과, 부착된 지속 연출을 모두 회수합니다. 반복 호출해도 안전합니다. */
	void ClearAllEffects();

	bool HasStatus(FGameplayTag StatusTag) const;

	/** 지정 상태에 현재 부착된 지속 Niagara 컴포넌트를 반환합니다. 없으면 nullptr입니다. */
	UNiagaraComponent* GetActiveLoopComponent(FGameplayTag StatusTag) const;

	/** 현재 컴포넌트가 관리 중인 유효한 지속 Niagara 개수를 반환합니다. */
	int32 GetActiveLoopComponentCount() const;

	/** 현재 활성 상태의 만료 및 다음 주기 피해 게임 시각(초)을 읽습니다. */
	bool GetActiveStatusTiming(FGameplayTag StatusTag, double& OutExpiresAt, double& OutNextDamageAt) const;

#if !UE_BUILD_SHIPPING
	struct FActiveStatusDebugInfo
	{
		FGameplayTag StatusTag;
		int32 Stacks = 0;
		double RemainingSeconds = 0.0;
		TOptional<double> NextDamageInSeconds;
	};

	/** 출력 배열을 비우고 현재 대상 세대의 활성 상태와 게임 시간 기준 남은 초를 채웁니다. */
	void GetActiveStatusDebugInfo(TArray<FActiveStatusDebugInfo>& OutStatuses) const;
#endif

	/** 활성 효과의 스탯별 고정 증감과 비율 배율을 합성합니다. */
	bool GetStatAdjustment(ECombatStatusStat Stat, float& OutFlatDelta, float& OutMultiplier) const;

	/** 활성 이동 효과의 고정 감소량(cm/s)과 합성 배율을 반환합니다. */
	void GetMoveSpeedAdjustment(float& OutFlatReduction, float& OutMultiplier) const;

	FOnCombatStatusChanged OnStatusChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class FFireBurningMigrationTest;

	struct FActivePeriodicDamage
	{
		FCombatPeriodicDamageSpec Spec{};
		double NextDamageAt = TNumericLimits<double>::Max();
		double DamagePerStack = 0.0;
		int32 Executions = 0;
	};

	struct FActiveStatusEffect
	{
		FCombatStatusEffectSpec Spec;
		FCombatDamageContext Source;
		FPresentationCue LoopCue;
		FPresentationCue TickCue;
		TArray<FActivePeriodicDamage> PeriodicEffects{};
		TArray<FCombatStatModifierEntry> StatModifiers{};
		double ExpiresAt = 0.0;
		uint64 Revision = 0;
		int32 Stacks = 1;

		double GetNextDamageAt() const;
	};

	USceneComponent* ResolveLoopAttachComponent() const;
	void SyncLoopVisual(FGameplayTag StatusTag, const FPresentationCue& LoopCue, bool bPlayInitialSound);
	void DestroyLoopVisual(FGameplayTag StatusTag);
	void DestroyAllLoopVisuals();

	void ScheduleNextEvent();
	void ProcessDueEffects();

	TMap<FGameplayTag, FActiveStatusEffect> ActiveEffects;

	/** 상태 태그별로 대상 메시(또는 루트)에 부착해 수명을 관리하는 지속 Niagara 컴포넌트입니다. */
	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UNiagaraComponent>> ActiveLoopComponents;

	FTimerHandle EffectTimerHandle;
	uint64 NextRevision = 0;
};
