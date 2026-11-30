/**
 * @file WeaponEffectExecutor.cpp
 * @brief 로드된 피해 배율·상태이상 효과를 평가하고 루트 공격의 발동 결과를 공유합니다.
 */
#include "Combat/WeaponEffectExecutor.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/WeaponEffectDataAsset.h"

namespace
{
bool RollBinding(const FCombatAttackSpec& AttackSpec, const FWeaponEffectBinding& Binding, FRootAttackRuntimeState& State)
{
	const FWeaponProcKey Key{AttackSpec.ProcAttackScopeId, AttackSpec.EffectOwnerId, Binding.BindingId};
	const int32 PreviousDrawCount = State.GetRngDrawCount();
	const bool bTriggered = State.TryRoll(Key, Binding.ProcScope, Binding.Chance, Binding.CooldownSeconds);
	UE_LOG(LogTemp, Verbose, TEXT("[WeaponEffectExecutor::RollBinding] [P07][M01] 발동 판정 루트=%s 공격범위=%s 연쇄=%s 소유자=%s 효과=%s 바인딩=%s 범위=%d 확률=%.3f 추첨=%d 발동=%d"),
		*AttackSpec.RootAttackId.ToString(), *Key.ProcAttackScopeId.ToString(), *AttackSpec.CascadeId.ToString(),
		*Key.EffectOwnerId.ToString(), *Binding.EffectId.ToString(), *Key.BindingId.ToString(),
		static_cast<int32>(Binding.ProcScope), Binding.Chance, State.GetRngDrawCount() - PreviousDrawCount, bTriggered);
	return bTriggered;
}
}

float FWeaponEffectExecutor::ApplyBeforeDamage(const FCombatAttackSpec& AttackSpec, FRootAttackRuntimeState& State)
{
	float Damage = AttackSpec.DamageBeforeTargetModifiers;
	for (const FWeaponEffectBinding& Binding : AttackSpec.BeforeDamageEffects)
	{
		if (Binding.Trigger != EWeaponEffectTrigger::BeforeDamage)
		{
			continue;
		}

		// 로드된 배율과 계산값 검증
		const UWeaponDamageModifierEffectDataAsset* Definition = Cast<UWeaponDamageModifierEffectDataAsset>(Binding.EffectDefinition.Get());
		if (!IsValid(Definition) || !FMath::IsFinite(Definition->DamageMultiplier) || Definition->DamageMultiplier <= 0.f)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 배율 정의 무효 연쇄=%s 바인딩=%s"),
				*AttackSpec.CascadeId.ToString(), *Binding.BindingId.ToString());
			continue;
		}

		const double ScaledDamage = static_cast<double>(Damage) * Definition->DamageMultiplier;
		if (!FMath::IsFinite(ScaledDamage) || ScaledDamage > MAX_flt || static_cast<float>(ScaledDamage) <= 0.f)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 배율 계산값 무효 연쇄=%s 바인딩=%s"),
				*AttackSpec.CascadeId.ToString(), *Binding.BindingId.ToString());
			continue;
		}

		if (RollBinding(AttackSpec, Binding, State))
		{
			const float PreviousDamage = Damage;
			Damage = static_cast<float>(ScaledDamage);
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 피해 전 배율 적용 연쇄=%s 바인딩=%s 이전=%.2f 이후=%.2f"),
				*AttackSpec.CascadeId.ToString(), *Binding.BindingId.ToString(), PreviousDamage, Damage);
		}
	}
	return Damage;
}

bool FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger Trigger, const FCombatHitResult& Hit)
{
	if (!Hit.bAcceptedHit)
	{
		return false;
	}

	switch (Trigger)
	{
	case EWeaponEffectTrigger::OnHitConfirmed:
		return true;
	case EWeaponEffectTrigger::OnDamageApplied:
		return Hit.AppliedDamage > 0.f;
	case EWeaponEffectTrigger::OnKill:
		return Hit.bKilled;
	default:
		return false;
	}
}

void FWeaponEffectExecutor::HandleResolvedHit(const FCombatAttackSpec& AttackSpec, const FCombatHitResult& Hit,
	const FCombatDamageContext& Context, FRootAttackRuntimeState& State)
{
	if (!Hit.bAcceptedHit || Context.Origin == ECombatAttackOrigin::DamageOverTime)
	{
		return;
	}

	for (const FWeaponEffectBinding& Binding : AttackSpec.OnHitEffects)
	{
		if (!MatchesHitTrigger(Binding.Trigger, Hit))
		{
			continue;
		}

		// 앞선 효과의 콜백 이후에도 대상 세대 재검증
		ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Hit.Target.Actor.Get());
		if (!Enemy || !Hit.Target.IsCurrent())
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 효과 대상 무효 타격=%s 대상세대=%u"),
				*Hit.AttackId.ToString(), Hit.Target.ActivationGeneration);
			return;
		}

		const UStatusWeaponEffectDataAsset* Definition = Cast<UStatusWeaponEffectDataAsset>(Binding.EffectDefinition.Get());
		if (!IsValid(Definition) || !Definition->SupportsTrigger(Binding.Trigger))
		{
			continue;
		}

		const UCombatStatusEffectDataAsset* Status = Definition->StatusDefinition.Get();
		if (!IsValid(Status) || !Status->IsEffectSpecValid())
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 상태 정의 무효 타격=%s 바인딩=%s"),
				*Hit.AttackId.ToString(), *Binding.BindingId.ToString());
			continue;
		}

		if (RollBinding(AttackSpec, Binding, State))
		{
			const bool bApplied = Enemy->TryApplyWeaponStatus(Status->EffectSpec, Context);
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 피격 후 상태 처리 타격=%s 대상세대=%u 상태=%s 적용=%d"),
				*Hit.AttackId.ToString(), Hit.Target.ActivationGeneration, *Status->EffectSpec.StatusTag.ToString(), bApplied);
		}
	}
}
