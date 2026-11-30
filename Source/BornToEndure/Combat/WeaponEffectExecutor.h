/**
 * @file WeaponEffectExecutor.h
 * @brief 공격 스펙의 효과를 피해 적용 전과 피격 결과 확정 후에 실행합니다.
 */
#pragma once

#include "Data/WeaponEffectTypes.h"

struct FCombatAttackSpec;
struct FCombatDamageContext;
struct FCombatHitResult;
struct FRootAttackRuntimeState;

struct BORNTOENDURE_API FWeaponEffectExecutor
{
	/** 대상별 피해 보정 전에 유효한 배율 효과를 순서대로 적용합니다. */
	static float ApplyBeforeDamage(const FCombatAttackSpec& AttackSpec, FRootAttackRuntimeState& State);

	/** 수신자가 확정한 명중, 실피해 또는 처치 기록과 발동 조건을 비교합니다. */
	static bool MatchesHitTrigger(EWeaponEffectTrigger Trigger, const FCombatHitResult& Hit);

	/** 로드된 효과로 살아 있는 같은 세대의 대상에게 상태이상을 적용합니다. */
	static void HandleResolvedHit(const FCombatAttackSpec& AttackSpec, const FCombatHitResult& Hit,
		const FCombatDamageContext& Context, FRootAttackRuntimeState& State);
};
