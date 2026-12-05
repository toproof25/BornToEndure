/**
 * @file CombatHitResolver.cpp
 * @brief 타격 접수, 효과 실행과 적의 가상 TakeDamage 호출을 하나의 동기 경로로 연결합니다.
 */
#include "Combat/CombatHitResolver.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Data/CombatTypes.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"

FCombatHitResult FCombatHitResolver::ResolveHit(const FCombatHitRequest& Request, const FCombatAttackSpec& AttackSpec,
	FRootAttackRuntimeState* State)
{
	FCombatHitResult Result;
	Result.Target = Request.Target;
	Result.AttackId = Request.AttackId;

	// 확률과 예산을 소비하기 전 대상·중복·기본 피해 검증
	ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Request.Target.Actor.Get());
	const float BaseDamage = AttackSpec.DamageBeforeTargetModifiers;
	if (Enemy && FMath::IsFinite(BaseDamage) && BaseDamage > 0.f && Enemy->CanAcceptCombatHit(Request.Target, Request.AttackId))
	{
		const ECombatAttackOrigin Origin = AttackSpec.DamageContext.Origin;
		const bool bDerivedHit = AttackSpec.EffectDepth > 0 || Origin == ECombatAttackOrigin::EffectChild || Origin == ECombatAttackOrigin::AreaTick;
		const bool bRuntimeReady = State && AttackSpec.CascadeId.IsValid() && State->CascadeBudget.GetCascadeId() == AttackSpec.CascadeId;
		if ((bDerivedHit && !bRuntimeReady) || (bRuntimeReady && !State->CascadeBudget.TryConsumeHitRequest(bDerivedHit)))
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FCombatHitResolver] [P07][M01] 파생 타격 제한 연쇄=%s 타격=%s 깊이=%d 상태일치=%d"),
				*AttackSpec.CascadeId.ToString(), *Request.AttackId.ToString(), AttackSpec.EffectDepth, bRuntimeReady);
			return Result;
		}

		// 피해 전 효과, 동기 피해 처리, 결과 확정 후 효과
		const float Damage = bRuntimeReady ? FWeaponEffectExecutor::ApplyBeforeDamage(AttackSpec, *State) : BaseDamage;
		FCombatDamageContext Context = AttackSpec.DamageContext;
		Context.Target = Request.Target;
		Context.AttackId = Request.AttackId;
		FCombatDamageEvent Event(MoveTemp(Context), Result);
		UClass* DamageType = Request.DamageTypeClass.Get();
		Event.DamageTypeClass = DamageType ? DamageType : UDamageType::StaticClass();
		const TWeakObjectPtr<UWorld> WorldBeforeHit = Enemy->GetWorld();
		Enemy->TakeDamage(Damage, Event, Event.Context.SourceController.Get(), Request.DamageCauser.Get());
		if (UWorld* World = WorldBeforeHit.Get(); bRuntimeReady && World)
		{
			FWeaponEffectExecutor::HandleResolvedHit(*World, Request, AttackSpec, Result, Event.Context, *State);
		}
	}

	UE_LOG(LogTemp, Verbose, TEXT("[FCombatHitResolver] [P07][M01] 피격 결과 루트=%s 공격인스턴스=%s 타격=%s 대상세대=%u 유효명중=%d 실피해=%.2f 처치=%d"),
		*AttackSpec.RootAttackId.ToString(), *AttackSpec.AttackInstanceId.ToString(), *Result.AttackId.ToString(),
		Result.Target.ActivationGeneration, Result.bAcceptedHit, Result.AppliedDamage, Result.bKilled);
	return Result;
}
