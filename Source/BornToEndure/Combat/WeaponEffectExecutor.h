/**
 * @file WeaponEffectExecutor.h
 * @brief 공격 스펙의 효과를 피해 적용 전과 피격 결과 확정 후에 실행합니다.
 */
#pragma once

#include "Combat/CombatHitResolver.h"
#include "Data/CombatTypes.h"

class UAreaWeaponEffectDataAsset;
class UNiagaraSystem;
class USoundBase;
class UWeaponEffectDataAsset;
class UWorld;
struct FCombatStatusEffectSpec;

/** 한 바인딩의 피격 정보와 공통 계약을 통과하는 후속 동작입니다. 실행 중에만 사용합니다. */
class BORNTOENDURE_API FWeaponEffectExecution
{
public:
	FWeaponEffectExecution(const FWeaponEffectExecution&) = delete;
	FWeaponEffectExecution& operator=(const FWeaponEffectExecution&) = delete;

	UWorld& GetWorld() const { return World; }
	const FCombatHitResult& GetHit() const { return Hit; }
	const FCombatDamageContext& GetSource() const { return Context; }
	bool CanApplyStatus() const;
	bool ApplyStatus(
		const FCombatStatusEffectSpec& Spec,
		const FPresentationCue* LoopCue = nullptr,
		const FPresentationCue* TickCue = nullptr) const;
	bool ApplyStatusWithMetadata(
		const FCombatStatusEffectSpec& Spec,
		FName StatusSourceId,
		const FText& StatusDisplayName,
		const FPresentationCue* LoopCue = nullptr,
		const FPresentationCue* TickCue = nullptr) const;

	bool CanCreateChild(float DamageMultiplier) const;
	/** 후보를 탐색하고 실제로 제출할 단일 자식 요청으로 수신 가능 여부를 검사합니다. */
	bool PrepareOtherTarget(float RadiusCm, float DamageMultiplier);
	/** 공통 발동 게이트를 통과한 후 준비한 요청을 최대 한 번 제출합니다. */
	FCombatHitResult HitSelectedTarget();
	void HitRadialTargets(float RadiusCm, float DamageMultiplier, bool bRequireClearPath,
		float KnockbackSpeedCmPerSecond, const FPresentationCue& ExplosionCue);

	bool PrepareArea(const UAreaWeaponEffectDataAsset& Area);
	void ActivateArea(const UAreaWeaponEffectDataAsset& Area);

private:
	friend struct FWeaponEffectExecutor;
	FWeaponEffectExecution(UWorld& InWorld, const FCombatHitRequest& InRequest, const FCombatAttackSpec& InAttack,
		const FCombatHitResult& InHit, const FCombatDamageContext& InContext,
		FRootAttackRuntimeState& InState, const UWeaponEffectDataAsset& InDefinition);

	FCombatHitRequest MakeChildRequest(const FCombatTargetRef& Target, const FCombatAttackSpec& Child) const;
	UWorld& World;
	const FCombatHitRequest& Request;
	const FCombatAttackSpec& Attack;
	const FCombatHitResult& Hit;
	const FCombatDamageContext& Context;
	FRootAttackRuntimeState& State;
	const UWeaponEffectDataAsset& Definition;
	FCombatAttackSpec SelectedChild;
	TOptional<FCombatHitRequest> SelectedRequest;
	TOptional<FVector> AreaCenter;
	bool bExecutionAuthorized = false;
};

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
		const UAreaWeaponEffectDataAsset& Area, const FCombatAttackSpec& Snapshot,
		const TSharedPtr<const class FWeaponEffectAssetLease>& AssetLease);

	/** 액티브 스킬의 단발 범위 피해를 대상별로 한 번 처리합니다. */
	static FAreaTickResult ExecuteSkillAreaHit(UWorld& World, AActor& DamageCauser, const FVector& Center,
		float RadiusCm, const FCombatAttackSpec& AttackSpec);

	/** 정의에 명시된 적중 효과만 연결하고 부모의 공격 슬롯은 전달하지 않습니다. */
	static FCombatAttackSpec MakeChildSpec(const FCombatAttackSpec& Parent, const FCombatDamageContext& Context,
		const UWeaponEffectDataAsset& Definition, float Damage, ECombatAttackOrigin Origin);
};
