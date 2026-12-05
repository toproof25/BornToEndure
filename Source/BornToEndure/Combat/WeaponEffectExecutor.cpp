/**
 * @file WeaponEffectExecutor.cpp
 * @brief 피해 배율·상태이상·폭발·장판을 실행하고 같은 공격의 발동 결과를 공유합니다.
 */
#include "Combat/WeaponEffectExecutor.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponAreaActor.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Subsystem/WeaponAreaSubsystem.h"

#if !UE_BUILD_SHIPPING
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"
#endif

namespace
{
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> DebugWeaponEffectQueries(TEXT("p.BornToEndure.DebugWeaponEffectQueries"), 0,
	TEXT("Draw the collision shapes and traces used by weapon effects."), ECVF_Default);
#endif

bool RollBinding(const FCombatAttackSpec& AttackSpec, const FWeaponEffectBinding& Binding, FRootAttackRuntimeState& State,
	bool bEligibleHitEffect = false)
{
	const FWeaponProcKey Key{AttackSpec.ProcAttackScopeId, AttackSpec.EffectOwnerId, Binding.BindingId};
	const int32 PreviousDrawCount = State.GetRngDrawCount();
	const float Chance = bEligibleHitEffect && AttackSpec.bGuaranteeEligibleHitEffects && Binding.Chance > 0.f && Binding.Chance < 1.f
		? 1.f : Binding.Chance;
	const bool bTriggered = State.TryRoll(Key, Binding.ProcScope, Chance, Binding.CooldownSeconds);
	UE_LOG(LogTemp, Verbose, TEXT("[WeaponEffectExecutor::RollBinding] [P07][M01] 발동 판정 루트=%s 공격범위=%s 연쇄=%s 소유자=%s 효과=%s 바인딩=%s 범위=%d 원본확률=%.3f 적용확률=%.3f 추첨=%d 발동=%d"),
		*AttackSpec.RootAttackId.ToString(), *Key.ProcAttackScopeId.ToString(), *AttackSpec.CascadeId.ToString(),
		*Key.EffectOwnerId.ToString(), *Binding.EffectId.ToString(), *Key.BindingId.ToString(),
		static_cast<int32>(Binding.ProcScope), Binding.Chance, Chance, State.GetRngDrawCount() - PreviousDrawCount, bTriggered);
	return bTriggered;
}

struct FAreaTarget
{
	FCombatTargetRef Target;
	double DistanceSquared;
	FString ActorPath;
};

TArray<FAreaTarget> CollectAreaTargets(UWorld& World, const FVector& Center, const FCollisionShape& Sphere, int32& OutOverlapCount)
{
	TArray<FOverlapResult> Overlaps;
	World.OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_GameTraceChannel3), Sphere);
	OutOverlapCount = Overlaps.Num();

	// 컴포넌트 중복 제거 후 피해 콜백 전에 대상 세대와 정렬 기준 고정
	TSet<ABaseEnemyCharacter*> SeenEnemies;
	TArray<FAreaTarget> Targets;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Overlap.GetActor());
		if (!IsValid(Enemy))
		{
			continue;
		}
		bool bAlreadySeen = false;
		SeenEnemies.Add(Enemy, &bAlreadySeen);
		if (bAlreadySeen)
		{
			continue;
		}
		const FCombatTargetRef Target = FCombatTargetRef::Capture(Enemy);
		if (Target.IsCurrent())
		{
			Targets.Add({Target, FVector::DistSquared(Center, Enemy->GetActorLocation()), Enemy->GetPathName()});
		}
	}
	Targets.Sort([](const FAreaTarget& A, const FAreaTarget& B)
	{
		return A.DistanceSquared == B.DistanceSquared
			? A.ActorPath.Compare(B.ActorPath, ESearchCase::CaseSensitive) < 0
			: A.DistanceSquared < B.DistanceSquared;
	});
	return Targets;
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

void FWeaponEffectExecutor::HandleResolvedHit(UWorld& World, const FCombatHitRequest& Request,
	const FCombatAttackSpec& AttackSpec, const FCombatHitResult& Hit,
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

		// 직접 타격으로 처치한 경우에도 저장한 좌표에서 폭발 실행
		const UWeaponEffectDataAsset* Effect = Binding.EffectDefinition.Get();
		if (const UExplosionWeaponEffectDataAsset* Explosion = Cast<UExplosionWeaponEffectDataAsset>(Effect))
		{
			const FWeaponProcKey Key{AttackSpec.ProcAttackScopeId, AttackSpec.EffectOwnerId, Binding.BindingId};
			if (Explosion->SupportsTrigger(Binding.Trigger) && Binding.ProcScope == EWeaponProcScope::PerAttack
				&& Explosion->HasValidParameters() && Request.ImpactPoint.IsSet() && !Request.ImpactPoint->ContainsNaN()
				&& RollBinding(AttackSpec, Binding, State, true) && State.TryMarkEffectExecuted(Key))
			{
				ExecuteExplosion(World, Request, AttackSpec, Context, *Explosion, State);
			}
			continue;
		}

		// 설치 좌표와 슬롯 확인 후 장판 생성 확률 판정
		if (const UAreaWeaponEffectDataAsset* Area = Cast<UAreaWeaponEffectDataAsset>(Effect))
		{
			const double AreaDamage = static_cast<double>(AttackSpec.DamageBeforeTargetModifiers) * Area->DamageMultiplier;
			UWeaponAreaSubsystem* Areas = World.GetSubsystem<UWeaponAreaSubsystem>();
			if (World.bIsTearingDown || !Areas || !Context.SourcePetInstanceId.IsValid()
				|| (!Request.AssetLease && !AttackSpec.ActiveSkillAssetLease)
				|| !Area->SupportsTrigger(Binding.Trigger) || Binding.ProcScope != EWeaponProcScope::PerAttack
				|| !Area->HasValidParameters() || !Request.ImpactPoint.IsSet() || Request.ImpactPoint->ContainsNaN()
				|| !FMath::IsFinite(AreaDamage) || AreaDamage > MAX_flt || static_cast<float>(AreaDamage) <= 0.f)
			{
				continue;
			}

			const FVector Start = *Request.ImpactPoint + FVector(0.0, 0.0, 10.0);
			const FVector End = *Request.ImpactPoint - FVector(0.0, 0.0, 500.0);
			FHitResult FloorHit;
			const bool bFoundFloor = World.LineTraceSingleByObjectType(FloorHit, Start, End,
				FCollisionObjectQueryParams(ECC_WorldStatic));
			const bool bUsableFloor = bFoundFloor && !FloorHit.bStartPenetrating && FloorHit.ImpactNormal.Z > 0.0;
#if !UE_BUILD_SHIPPING
			if (DebugWeaponEffectQueries.GetValueOnGameThread() != 0)
			{
				DrawDebugLine(&World, Start, End, bUsableFloor ? FColor::Green : FColor::Red, false, 2.f);
				if (bFoundFloor)
				{
					DrawDebugPoint(&World, FloorHit.ImpactPoint, 12.f, FColor::Orange, false, 2.f);
				}
			}
#endif
			if (!bUsableFloor)
			{
				continue;
			}
			if (!Areas->CanReserveArea(Context.SourcePetInstanceId, *Area))
			{
				UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M03][B1] 장판 슬롯 제한 Pet=%s 효과=%s"),
					*Context.SourcePetInstanceId.ToString(), *Area->GetPathName());
				continue;
			}
			const FWeaponProcKey Key{AttackSpec.ProcAttackScopeId, AttackSpec.EffectOwnerId, Binding.BindingId};
			if (RollBinding(AttackSpec, Binding, State, true) && State.TryMarkEffectExecuted(Key))
			{
				Areas->TryActivateArea(FloorHit.ImpactPoint, *Area, AttackSpec, Request.AssetLease);
			}
			continue;
		}

		// 앞선 효과의 콜백 이후에도 대상 세대 재검증
		ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Hit.Target.Actor.Get());
		if (!Enemy || !Hit.Target.IsCurrent())
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 효과 대상 무효 타격=%s 대상세대=%u"),
				*Hit.AttackId.ToString(), Hit.Target.ActivationGeneration);
			continue;
		}

		const UStatusWeaponEffectDataAsset* Definition = Cast<UStatusWeaponEffectDataAsset>(Effect);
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

		if (RollBinding(AttackSpec, Binding, State, true))
		{
			const bool bApplied = Enemy->TryApplyWeaponStatus(Status->EffectSpec, Context);
			UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M01] 피격 후 상태 처리 타격=%s 대상세대=%u 상태=%s 적용=%d"),
				*Hit.AttackId.ToString(), Hit.Target.ActivationGeneration, *Status->EffectSpec.StatusTag.ToString(), bApplied);
		}
	}
}

void FWeaponEffectExecutor::ExecuteExplosion(UWorld& World, const FCombatHitRequest& Request,
	const FCombatAttackSpec& AttackSpec, const FCombatDamageContext& Context,
	const UExplosionWeaponEffectDataAsset& Explosion, FRootAttackRuntimeState& State)
{
	// 대상 보정 전 피해와 즉시 파생 공격 예산 확인
	const double ScaledDamage = static_cast<double>(AttackSpec.DamageBeforeTargetModifiers) * Explosion.DamageMultiplier;
	if (!FMath::IsFinite(ScaledDamage) || ScaledDamage > MAX_flt || static_cast<float>(ScaledDamage) <= 0.f
		|| World.bIsTearingDown || !State.CascadeBudget.TryBeginDerivedSpec(AttackSpec.EffectDepth + 1))
	{
		return;
	}

	// 한 번의 구체 조회와 실제 조회 형태의 디버그 표시
	const FVector Center = Request.ImpactPoint.GetValue();
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Explosion.RadiusCm);
	int32 OverlapCount = 0;
	const TArray<FAreaTarget> Targets = CollectAreaTargets(World, Center, Sphere, OverlapCount);

#if !UE_BUILD_SHIPPING
	const bool bDrawQueries = DebugWeaponEffectQueries.GetValueOnGameThread() != 0;
	if (bDrawQueries)
	{
		DrawDebugSphere(&World, Center, Sphere.GetSphereRadius(), 24, FColor::Orange, false, 2.f);
	}
#endif

	// 장착 준비에서 로드한 연출을 실제 폭발 중심에서 한 번 재생
	UNiagaraSystem* Niagara = Explosion.ExplosionNiagara.Get();
	USoundBase* Sound = Explosion.ExplosionSound.Get();
	if (IsValid(Niagara))
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, Niagara, Center, FRotator::ZeroRotator,
			FVector::OneVector, true, true, ENCPoolMethod::AutoRelease);
	}
	if (IsValid(Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(&World, Sound, Center);
	}
	if (IsValid(Niagara) || IsValid(Sound))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M03][A2] 폭발 연출 요청 타격=%s 시각=%s 소리=%s"),
			*Request.AttackId.ToString(), *GetNameSafe(Niagara), *GetNameSafe(Sound));
	}

	// 같은 연쇄에 스펙 하나를 구성하고 폭발 DA의 적중 효과만 연결
	FCombatAttackSpec ExplosionSpec;
	ExplosionSpec.DamageContext = Context;
	ExplosionSpec.DamageContext.Origin = ECombatAttackOrigin::EffectChild;
	ExplosionSpec.DamageBeforeTargetModifiers = static_cast<float>(ScaledDamage);
	ExplosionSpec.RootAttackId = AttackSpec.RootAttackId;
	ExplosionSpec.AttackInstanceId = FGuid::NewGuid();
	ExplosionSpec.ProcAttackScopeId = ExplosionSpec.AttackInstanceId;
	ExplosionSpec.CascadeId = AttackSpec.CascadeId;
	ExplosionSpec.EffectOwnerId = FSoftObjectPath(&Explosion);
	ExplosionSpec.OnHitEffects = Explosion.OnHitEffects;
	ExplosionSpec.EffectDepth = AttackSpec.EffectDepth + 1;
	ExplosionSpec.bGuaranteeEligibleHitEffects = AttackSpec.bGuaranteeEligibleHitEffects;
	ExplosionSpec.ActiveSkillAssetLease = AttackSpec.ActiveSkillAssetLease;

	const int32 MaxTargets = State.CascadeBudget.GetMaxTargetsPerAreaQuery();
	int32 AcceptedTargets = 0;
	int32 ObstructionTraceCount = 0;
	for (const FAreaTarget& Candidate : Targets)
	{
		if (AcceptedTargets >= MaxTargets || World.bIsTearingDown)
		{
			break;
		}

		ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Candidate.Target.Actor.Get());
		if (!Enemy || !Candidate.Target.IsCurrent())
		{
			continue;
		}

		// 정적 지형이 실제 선분을 막은 경우 해당 대상 제외
		const FVector TargetLocation = Enemy->GetActorLocation();
		if (Explosion.bRequireClearPath)
		{
			++ObstructionTraceCount;
			FHitResult Obstruction;
			const bool bBlocked = World.LineTraceSingleByObjectType(Obstruction, Center, TargetLocation,
				FCollisionObjectQueryParams(ECC_WorldStatic));
#if !UE_BUILD_SHIPPING
			if (bDrawQueries)
			{
				DrawDebugLine(&World, Center, TargetLocation, bBlocked ? FColor::Red : FColor::Green, false, 2.f);
				if (bBlocked)
				{
					DrawDebugPoint(&World, Obstruction.ImpactPoint, 12.f, FColor::Red, false, 2.f);
				}
			}
#endif
			if (bBlocked)
			{
				continue;
			}
		}

		// 공통 피격 처리 후 같은 세대의 생존 대상에게만 수평 넉백
		FCombatHitRequest ExplosionRequest;
		ExplosionRequest.Target = Candidate.Target;
		ExplosionRequest.AttackId = FGuid::NewGuid();
		ExplosionRequest.DamageTypeClass = Request.DamageTypeClass;
		ExplosionRequest.DamageCauser = Request.DamageCauser;
		const FCombatHitResult ExplosionHit = FCombatHitResolver::ResolveHit(ExplosionRequest, ExplosionSpec, &State);
		AcceptedTargets += ExplosionHit.bAcceptedHit ? 1 : 0;
		if (ExplosionHit.AppliedDamage > 0.f && !ExplosionHit.bKilled && Candidate.Target.IsCurrent()
			&& Explosion.KnockbackSpeedCmPerSecond > 0.f)
		{
			const FVector LaunchVelocity = (TargetLocation - Center).GetSafeNormal2D() * Explosion.KnockbackSpeedCmPerSecond;
			if (!LaunchVelocity.IsNearlyZero())
			{
				Enemy->LaunchCharacter(LaunchVelocity, true, false);
			}
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectExecutor] [P07][M03][A1] 폭발 범위 조회 연쇄=%s 타격=%s 중심=%s 반경=%.1f 겹침=%d 차단검사=%d 유효명중=%d"),
		*AttackSpec.CascadeId.ToString(), *Request.AttackId.ToString(), *Center.ToCompactString(), Sphere.GetSphereRadius(),
		OverlapCount, ObstructionTraceCount, AcceptedTargets);
}

FAreaTickResult FWeaponEffectExecutor::ExecuteSkillAreaHit(UWorld& World, AActor& DamageCauser,
	const FVector& Center, float RadiusCm, const FCombatAttackSpec& AttackSpec)
{
	FAreaTickResult Result;
	if (World.bIsTearingDown || Center.ContainsNaN() || !FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f
		|| !AttackSpec.CascadeId.IsValid())
	{
		return Result;
	}

	// 대상 세대와 범위 공격의 공통 연쇄 예산 확정
	int32 OverlapCount = 0;
	const TArray<FAreaTarget> Targets = CollectAreaTargets(
		World, Center, FCollisionShape::MakeSphere(RadiusCm), OverlapCount);
	Result.CandidateCount = Targets.Num();
	FRootAttackRuntimeState State(AttackSpec.CascadeId, static_cast<int32>(GetTypeHash(AttackSpec.CascadeId)),
		FCombatCascadeLimits{});

	// 유효 대상마다 독립 타격을 요청하고 적용 결과 집계
	for (const FAreaTarget& Candidate : Targets)
	{
		if (Result.AcceptedCount >= State.CascadeBudget.GetMaxTargetsPerAreaQuery()
			|| World.bIsTearingDown || DamageCauser.IsActorBeingDestroyed())
		{
			break;
		}
		FCombatHitRequest Request;
		Request.Target = Candidate.Target;
		Request.AttackId = FGuid::NewGuid();
		Request.DamageCauser = &DamageCauser;
		Request.ImpactPoint = Candidate.Target.Actor.IsValid()
			? Candidate.Target.Actor->GetActorLocation() : Center;
		if (FCombatHitResolver::ResolveHit(Request, AttackSpec, &State).bAcceptedHit)
		{
			++Result.AcceptedCount;
			Result.HitTargets.Add(Candidate.Target);
		}
	}
	Result.RngDrawCount = State.GetRngDrawCount();
	return Result;
}

FAreaTickResult FWeaponEffectExecutor::ExecuteAreaTick(UWorld& World, AActor& DamageCauser, const FVector& Center,
	const UAreaWeaponEffectDataAsset& Area, const FCombatAttackSpec& Snapshot)
{
	FAreaTickResult Result;
	const AWeaponAreaActor* AreaActor = Cast<AWeaponAreaActor>(&DamageCauser);
	if (!AreaActor || !AreaActor->AreaInstanceId.IsValid() || World.bIsTearingDown)
	{
		return Result;
	}

	// 기반 스냅샷에서 이 틱의 독립 공격과 예산 확정
	const FGuid AreaId = AreaActor->AreaInstanceId;
	FCombatAttackSpec TickSpec = Snapshot;
	TickSpec.AttackInstanceId = FGuid::NewGuid();
	TickSpec.ProcAttackScopeId = FGuid::NewGuid();
	TickSpec.CascadeId = FGuid::NewGuid();
	FRootAttackRuntimeState State(TickSpec.CascadeId, static_cast<int32>(GetTypeHash(TickSpec.CascadeId)), FCombatCascadeLimits{});
	if (!State.CascadeBudget.TryBeginDerivedSpec(TickSpec.EffectDepth))
	{
		return Result;
	}

	// 실제 구체 조회와 동일한 중심·반경의 수평 단면 표시
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Area.RadiusCm);
	int32 OverlapCount = 0;
	const TArray<FAreaTarget> Targets = CollectAreaTargets(World, Center, Sphere, OverlapCount);
	Result.CandidateCount = Targets.Num();
#if !UE_BUILD_SHIPPING
	if (DebugWeaponEffectQueries.GetValueOnGameThread() != 0)
	{
		DrawDebugCircle(&World, Center, Sphere.GetSphereRadius(), 32, FColor::Orange, false, 1.25f,
			0, 0.f, FVector::ForwardVector, FVector::RightVector, false);
	}
#endif

	// 대상마다 별도 타격으로 처리하고 콜백 중 장판 회수 시 중단
	const int32 MaxTargets = State.CascadeBudget.GetMaxTargetsPerAreaQuery();
	for (const FAreaTarget& Candidate : Targets)
	{
		if (Result.AcceptedCount >= MaxTargets || World.bIsTearingDown || AreaActor->AreaInstanceId != AreaId)
		{
			break;
		}
		FCombatHitRequest Request;
		Request.Target = Candidate.Target;
		Request.AttackId = FGuid::NewGuid();
		Request.DamageCauser = &DamageCauser;
		if (FCombatHitResolver::ResolveHit(Request, TickSpec, &State).bAcceptedHit)
		{
			++Result.AcceptedCount;
			Result.HitTargets.Add(Candidate.Target);
		}
	}
	Result.RngDrawCount = State.GetRngDrawCount();
	UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectExecutor] [P07][M03][B1] 장판 범위 조회 ID=%s 연쇄=%s 겹침=%d 후보=%d 유효명중=%d 추첨=%d"),
		*AreaId.ToString(), *TickSpec.CascadeId.ToString(), OverlapCount, Result.CandidateCount, Result.AcceptedCount, Result.RngDrawCount);
	return Result;
}
