/**
 * @file WeaponEffectExecutor.h
 * @brief 공격 스펙의 효과를 피해 적용 전과 피격 결과 확정 후에 실행합니다.
 */
#pragma once

#include "Data/WeaponEffectTypes.h"
#include "Data/CombatDamageEvent.h"

class UAreaWeaponEffectDataAsset;
class UExplosionWeaponEffectDataAsset;
class UWorld;
struct FCombatAttackSpec;
struct FCombatDamageContext;
struct FCombatHitRequest;
struct FCombatHitResult;
struct FRootAttackRuntimeState;

struct FAreaTickResult
{
	int32 CandidateCount = 0;
	int32 AcceptedCount = 0;
	int32 RngDrawCount = 0;
	TArray<FCombatTargetRef> HitTargets;
};

struct BORNTOENDURE_API FWeaponEffectExecutor
{
	/** 대상별 피해 보정 전에 유효한 배율 효과를 순서대로 적용합니다. */
	static float ApplyBeforeDamage(const FCombatAttackSpec& AttackSpec, FRootAttackRuntimeState& State);

	/** 수신자가 확정한 명중, 실피해 또는 처치 기록과 발동 조건을 비교합니다. */
	static bool MatchesHitTrigger(EWeaponEffectTrigger Trigger, const FCombatHitResult& Hit);

	/** 확정된 피격 결과로 상태이상을 적용하거나 충돌점에서 폭발을 실행합니다. */
	static void HandleResolvedHit(UWorld& World, const FCombatHitRequest& Request, const FCombatAttackSpec& AttackSpec,
		const FCombatHitResult& Hit, const FCombatDamageContext& Context, FRootAttackRuntimeState& State);

	/** 장판 스냅샷으로 독립 연쇄를 만들고 한 번의 구체 조회 결과에 피해를 적용합니다. */
	static FAreaTickResult ExecuteAreaTick(UWorld& World, AActor& DamageCauser, const FVector& Center,
		const UAreaWeaponEffectDataAsset& Area, const FCombatAttackSpec& Snapshot);

	/** 액티브 스킬의 단발 범위 피해를 대상별로 한 번 처리합니다. */
	static FAreaTickResult ExecuteSkillAreaHit(UWorld& World, AActor& DamageCauser, const FVector& Center,
		float RadiusCm, const FCombatAttackSpec& AttackSpec);

private:
	/** 한 번의 구체 조회로 폭발 대상을 모으고 공통 Resolver로 파생 피해를 적용합니다. */
	static void ExecuteExplosion(UWorld& World, const FCombatHitRequest& Request, const FCombatAttackSpec& AttackSpec,
		const FCombatDamageContext& Context, const UExplosionWeaponEffectDataAsset& Explosion, FRootAttackRuntimeState& State);
};
