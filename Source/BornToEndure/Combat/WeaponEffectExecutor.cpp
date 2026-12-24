/**
 * @file WeaponEffectExecutor.cpp
 * @brief 공통 확률과 연쇄 한도로 피격 효과와 파생 공격을 실행합니다.
 */
#include "Combat/WeaponEffectExecutor.h"

#include "Combat/CombatHitResolver.h"
#include "Combat/CombatReceiver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponAreaActor.h"
#include "Data/CombatStatusEffectTypes.h"
#include "Data/CombatTypes.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "Subsystem/EffectSubsystem.h"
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

bool RollBinding(const FCombatAttackSpec& Attack, const FWeaponEffectBinding& Binding, FRootAttackRuntimeState& State,
	bool bEligibleHitEffect = false)
{
	const FWeaponProcKey Key{Attack.ProcAttackScopeId, Attack.EffectOwnerId, Binding.BindingId};
	const float Chance = bEligibleHitEffect && Attack.bGuaranteeEligibleHitEffects && Binding.Chance > 0.f && Binding.Chance < 1.f
		? 1.f : Binding.Chance;
	return State.TryRoll(Key, Binding.ProcScope, Chance, Binding.CooldownSeconds);
}

float ScaleChildDamage(float Damage, float Multiplier)
{
	const double Scaled = static_cast<double>(Damage) * Multiplier;
	return FMath::IsFinite(Scaled) && Scaled > 0.0 && Scaled <= MAX_flt ? static_cast<float>(Scaled) : 0.f;
}

struct FAreaTarget
{
	FCombatTargetRef Target;
	double DistanceSquared;
	FString ActorPath;
};

TArray<FAreaTarget> CollectAreaTargets(UWorld& World, const FVector& Center, float RadiusCm, ECombatSide SourceSide,
	int32* OutOverlapCount = nullptr)
{
	const bool bEnemySource = SourceSide == ECombatSide::Enemy;
	FCollisionObjectQueryParams Objects(bEnemySource ? ECC_GameTraceChannel4 : ECC_GameTraceChannel3);
	if (bEnemySource)
	{
		Objects.AddObjectTypesToQuery(ECC_Pawn);
	}
	TArray<FOverlapResult> Overlaps;
	World.OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, Objects, FCollisionShape::MakeSphere(RadiusCm));
	if (OutOverlapCount)
	{
		*OutOverlapCount = Overlaps.Num();
	}

	// 콜백 전에 수신자 생명과 정렬 기준 고정
	const ECombatSide TargetSide = bEnemySource ? ECombatSide::PlayerSide : ECombatSide::Enemy;
	TSet<AActor*> Seen;
	TArray<FAreaTarget> Targets;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		if (!IsValid(Actor) || ICombatReceiver::GetSide(Actor) != TargetSide)
		{
			continue;
		}
		bool bAlreadySeen = false;
		Seen.Add(Actor, &bAlreadySeen);
		if (!bAlreadySeen)
		{
			const FCombatTargetRef Target = FCombatTargetRef::Capture(Actor);
			if (Target.IsCurrent())
			{
				Targets.Add({Target, FVector::DistSquared(Center, Actor->GetActorLocation()), Actor->GetPathName()});
			}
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

FWeaponEffectExecution::FWeaponEffectExecution(UWorld& InWorld, const FCombatHitRequest& InRequest,
	const FCombatAttackSpec& InAttack, const FCombatHitResult& InHit, const FCombatDamageContext& InContext,
	FRootAttackRuntimeState& InState, const UWeaponEffectDataAsset& InDefinition)
	: World(InWorld), Request(InRequest), Attack(InAttack), Hit(InHit), Context(InContext), State(InState), Definition(InDefinition)
{
}

bool FWeaponEffectExecution::CanApplyStatus() const
{
	const ICombatReceiver* Receiver = Cast<ICombatReceiver>(Hit.Target.Actor.Get());
	return !World.bIsTearingDown && Request.IsDeliveryCurrent() && Hit.Target.IsCurrent()
		&& Receiver && Receiver->SupportsCombatStatus();
}

bool FWeaponEffectExecution::ApplyStatus(
	const FCombatStatusEffectSpec& Spec,
	const FPresentationCue* LoopCue,
	const FPresentationCue* TickCue) const
{
	return ApplyStatusWithMetadata(Spec, Spec.StatusTag.GetTagName(), FText::GetEmpty(), LoopCue, TickCue);
}

bool FWeaponEffectExecution::ApplyStatusWithMetadata(
	const FCombatStatusEffectSpec& Spec,
	FName StatusSourceId,
	const FText& StatusDisplayName,
	const FPresentationCue* LoopCue,
	const FPresentationCue* TickCue) const
{
	if (!bExecutionAuthorized || !CanApplyStatus())
	{
		return false;
	}

	// 주기 피해(DoT) 귀속을 위해 상태이상 출처 메타데이터를 문맥 사본에 기록
	FCombatDamageContext StatusContext = Context;
	StatusContext.DamageSourceCategory = ECombatDamageSourceCategory::StatusEffect;
	StatusContext.DamageSourceId = !StatusSourceId.IsNone() ? StatusSourceId : Spec.StatusTag.GetTagName();
	StatusContext.DamageSourceDisplayName = !StatusDisplayName.IsEmpty()
		? StatusDisplayName
		: FText::FromName(StatusContext.DamageSourceId);

	return Cast<ICombatReceiver>(Hit.Target.Actor.Get())->TryApplyCombatStatusWithCues(
		Spec, StatusContext, LoopCue, TickCue);
}

bool FWeaponEffectExecution::CanCreateChild(float DamageMultiplier) const
{
	return !World.bIsTearingDown && Request.IsDeliveryCurrent() && Request.ImpactPoint.IsSet() && !Request.ImpactPoint->ContainsNaN()
		&& Definition.CanCreateHit() && State.CascadeBudget.CanBeginDerivedSpec(Attack.EffectDepth + 1)
		&& ScaleChildDamage(Attack.DamageBeforeTargetModifiers, DamageMultiplier) > 0.f;
}

bool FWeaponEffectExecution::PrepareOtherTarget(float RadiusCm, float DamageMultiplier)
{
	if (bExecutionAuthorized)
	{
		return false;
	}
	SelectedRequest.Reset();
	if (!FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f || !CanCreateChild(DamageMultiplier))
	{
		return false;
	}
	// 원본이 아닌 실제 자식의 피해, 출처와 피격 식별자로 입장 판정
	SelectedChild = FWeaponEffectExecutor::MakeChildSpec(Attack, Context, Definition,
		ScaleChildDamage(Attack.DamageBeforeTargetModifiers, DamageMultiplier), ECombatAttackOrigin::EffectChild);
	for (const FAreaTarget& Candidate : CollectAreaTargets(World, *Request.ImpactPoint, RadiusCm, Context.GetSourceSide()))
	{
		if (Candidate.Target.Actor == Hit.Target.Actor)
		{
			continue;
		}
		FCombatHitRequest ChildRequest = MakeChildRequest(Candidate.Target, SelectedChild);
		if (FCombatHitResolver::CanReceiveHit(ChildRequest, SelectedChild))
		{
			SelectedRequest.Emplace(MoveTemp(ChildRequest));
			return true;
		}
	}
	return false;
}

FCombatHitRequest FWeaponEffectExecution::MakeChildRequest(const FCombatTargetRef& Target, const FCombatAttackSpec& Child) const
{
	FCombatHitRequest HitRequest = FCombatHitRequest::Issue(Target, Child.AttackInstanceId);
	HitRequest.AssetLease = Request.AssetLease;
	HitRequest.DamageTypeClass = Request.DamageTypeClass;
	HitRequest.DamageCauser = Request.DamageCauser;
	HitRequest.DeliveryLifetime = Request.DeliveryLifetime;
	if (const AActor* Actor = Target.Actor.Get())
	{
		HitRequest.ImpactPoint = Actor->GetActorLocation();
	}
	return HitRequest;
}

FCombatHitResult FWeaponEffectExecution::HitSelectedTarget()
{
	if (!bExecutionAuthorized || !SelectedRequest.IsSet() || World.bIsTearingDown
		|| !SelectedRequest->IsDeliveryCurrent() || !SelectedRequest->Target.IsCurrent()
		|| !State.CascadeBudget.TryBeginDerivedSpec(SelectedChild.EffectDepth))
	{
		return {};
	}
	const FCombatHitRequest ChildRequest = MoveTemp(SelectedRequest.GetValue());
	SelectedRequest.Reset();
	return FCombatHitResolver::ResolveHit(ChildRequest, SelectedChild, &State);
}

void FWeaponEffectExecution::HitRadialTargets(float RadiusCm, float DamageMultiplier, bool bRequireClearPath,
	float KnockbackSpeedCmPerSecond, const FPresentationCue& ExplosionCue)
{
	if (!bExecutionAuthorized || !FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f || !CanCreateChild(DamageMultiplier)
		|| !State.CascadeBudget.TryBeginDerivedSpec(Attack.EffectDepth + 1))
	{
		return;
	}
	const FVector Center = *Request.ImpactPoint;
	int32 OverlapCount = 0;
	const TArray<FAreaTarget> Targets = CollectAreaTargets(World, Center, RadiusCm, Context.GetSourceSide(), &OverlapCount);
	const FCombatAttackSpec Child = FWeaponEffectExecutor::MakeChildSpec(Attack, Context, Definition,
		ScaleChildDamage(Attack.DamageBeforeTargetModifiers, DamageMultiplier), ECombatAttackOrigin::EffectChild);
#if !UE_BUILD_SHIPPING
	const bool bDrawQueries = DebugWeaponEffectQueries.GetValueOnGameThread() != 0;
	if (bDrawQueries)
	{
		DrawDebugSphere(&World, Center, RadiusCm, 24, FColor::Orange, false, 2.f);
	}
#endif

	// 저장한 대상 세대와 차폐를 검증한 뒤 깊이 우선으로 파생 타격 처리
	const int32 MaxTargets = State.CascadeBudget.GetMaxTargetsPerAreaQuery();
	int32 AcceptedTargets = 0;
	int32 ObstructionTraceCount = 0;
	for (const FAreaTarget& Candidate : Targets)
	{
		if (AcceptedTargets >= MaxTargets || World.bIsTearingDown || !Request.IsDeliveryCurrent())
		{
			break;
		}
		AActor* Actor = Candidate.Target.Actor.Get();
		if (!Actor || !Candidate.Target.IsCurrent())
		{
			continue;
		}
		const FVector Location = Actor->GetActorLocation();
		if (bRequireClearPath)
		{
			++ObstructionTraceCount;
			FHitResult Obstruction;
			const bool bBlocked = World.LineTraceSingleByObjectType(Obstruction, Center, Location,
				FCollisionObjectQueryParams(ECC_WorldStatic));
#if !UE_BUILD_SHIPPING
			if (bDrawQueries)
			{
				DrawDebugLine(&World, Center, Location, bBlocked ? FColor::Red : FColor::Green, false, 2.f);
			}
#endif
			if (bBlocked)
			{
				continue;
			}
		}
		const FCombatHitResult ChildHit = FCombatHitResolver::ResolveHit(MakeChildRequest(Candidate.Target, Child), Child, &State);
		AcceptedTargets += ChildHit.bAcceptedHit ? 1 : 0;
		if (World.bIsTearingDown || !Request.IsDeliveryCurrent())
		{
			break;
		}
		if (ChildHit.AppliedDamage > 0.f && !ChildHit.bKilled && !ChildHit.bDowned && Candidate.Target.IsCurrent()
			&& FMath::IsFinite(KnockbackSpeedCmPerSecond) && KnockbackSpeedCmPerSecond > 0.f)
		{
			if (ACharacter* Character = Cast<ACharacter>(Candidate.Target.Actor.Get()))
			{
				const FVector Velocity = (Location - Center).GetSafeNormal2D() * KnockbackSpeedCmPerSecond;
				if (!Velocity.IsNearlyZero())
				{
					Character->LaunchCharacter(Velocity, true, false);
				}
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectExecutor] [P07][M03][A1] 폭발 범위 조회 연쇄=%s 타격=%s 중심=%s 반경=%.1f 겹침=%d 차단검사=%d 유효명중=%d"),
		*Attack.CascadeId.ToString(), *Request.AttackId.ToString(), *Center.ToCompactString(), RadiusCm,
		OverlapCount, ObstructionTraceCount, AcceptedTargets);

	// 연출은 피해 처리 결과와 독립적으로 한 번 요청
	if (!World.bIsTearingDown && Request.IsDeliveryCurrent())
	{
		UEffectSubsystem::PlayCueAtLocation(&World, ExplosionCue, Center);
	}
}

bool FWeaponEffectExecution::PrepareArea(const UAreaWeaponEffectDataAsset& Area)
{
	UWeaponAreaSubsystem* Areas = World.GetSubsystem<UWeaponAreaSubsystem>();
	if (&Area != &Definition || !Areas || !Area.HasValidParameters() || !CanCreateChild(Area.DamageMultiplier)
		|| (!Request.AssetLease && !Attack.ActiveSkillAssetLease) || !State.CanReserveDelayedEmitter(World)
		|| !Areas->CanReserveArea(Context.GetSourceInstanceId(), Area))
	{
		return false;
	}
	const FVector Start = *Request.ImpactPoint + FVector(0.0, 0.0, 10.0);
	const FVector End = *Request.ImpactPoint - FVector(0.0, 0.0, 500.0);
	FHitResult Floor;
	const bool bUsable = World.LineTraceSingleByObjectType(Floor, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic))
		&& !Floor.bStartPenetrating && Floor.ImpactNormal.Z > 0.0;
#if !UE_BUILD_SHIPPING
	if (DebugWeaponEffectQueries.GetValueOnGameThread() != 0)
	{
		DrawDebugLine(&World, Start, End, bUsable ? FColor::Green : FColor::Red, false, 2.f);
	}
#endif
	if (bUsable)
	{
		AreaCenter = Floor.ImpactPoint;
	}
	return bUsable;
}

void FWeaponEffectExecution::ActivateArea(const UAreaWeaponEffectDataAsset& Area)
{
	UWeaponAreaSubsystem* Areas = World.GetSubsystem<UWeaponAreaSubsystem>();
	if (!bExecutionAuthorized || &Area != &Definition || !Areas || !AreaCenter.IsSet()
		|| !CanCreateChild(Area.DamageMultiplier) || !State.CascadeBudget.TryBeginDerivedSpec(Attack.EffectDepth + 1))
	{
		return;
	}
	FCombatAttackSpec Parent = Attack;
	Parent.DamageContext = Context;
	Parent.Continuation = State.ReserveDelayedEmitter(World);
	if (Parent.Continuation)
	{
		Areas->TryActivateArea(*AreaCenter, Area, Parent, Request.AssetLease);
	}
}

float FWeaponEffectExecutor::ApplyBeforeDamage(const FCombatAttackSpec& AttackSpec, FRootAttackRuntimeState& State)
{
	float Damage = AttackSpec.DamageBeforeTargetModifiers;
	for (const FWeaponEffectBinding& Binding : AttackSpec.BeforeDamageEffects)
	{
		const UWeaponEffectDataAsset* Definition = Binding.EffectDefinition.Get();
		if (Binding.Trigger != EWeaponEffectTrigger::BeforeDamage || !IsValid(Definition)
			|| !Definition->SupportsTrigger(Binding.Trigger) || !Definition->SupportsScope(Binding.ProcScope))
		{
			continue;
		}
		const float Modified = Definition->ModifyDamage(Damage);
		if (FMath::IsFinite(Modified) && Modified > 0.f && RollBinding(AttackSpec, Binding, State))
		{
			Damage = Modified;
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
		const UWeaponEffectDataAsset* Effect = Binding.EffectDefinition.Get();
		if (World.bIsTearingDown || !Request.IsDeliveryCurrent() || !MatchesHitTrigger(Binding.Trigger, Hit) || !IsValid(Effect)
			|| !Effect->SupportsTrigger(Binding.Trigger) || !Effect->SupportsScope(Binding.ProcScope))
		{
			continue;
		}
		FWeaponEffectExecution Execution(World, Request, AttackSpec, Hit, Context, State, *Effect);
		if (!Effect->PrepareOnHit(Execution) || !RollBinding(AttackSpec, Binding, State, true))
		{
			continue;
		}

		// 같은 공격의 상태 적용은 추첨만 공유하고 파생 생성은 한 번만 실행
		const FWeaponProcKey Key{AttackSpec.ProcAttackScopeId, AttackSpec.EffectOwnerId, Binding.BindingId};
		if (Effect->CanCreateHit() && Binding.ProcScope == EWeaponProcScope::PerAttack && !State.TryMarkEffectExecuted(Key))
		{
			continue;
		}
		Execution.bExecutionAuthorized = true;
		Effect->ExecuteOnHit(Execution);
	}
}

FCombatAttackSpec FWeaponEffectExecutor::MakeChildSpec(const FCombatAttackSpec& Parent, const FCombatDamageContext& Context,
	const UWeaponEffectDataAsset& Definition, float Damage, ECombatAttackOrigin Origin)
{
	FCombatAttackSpec Child;
	Child.DamageContext = Context;
	Child.DamageContext.SourceSide = Context.GetSourceSide();
	Child.DamageContext.Origin = Origin;
	Child.DamageContext.DamageSourceCategory = ECombatDamageSourceCategory::WeaponEffect;
	Child.DamageContext.DamageSourceId = Definition.GetFName();
	Child.DamageContext.DamageSourceDisplayName = FPetInstanceCombatStats::FormatWeaponEffectDisplayName(Definition.GetFName());
	Child.DamageContext.AttackId.Invalidate();
	Child.DamageContext.Target = {};
	Child.DamageBeforeTargetModifiers = Damage;
	Child.RootAttackId = Parent.RootAttackId;
	Child.AttackInstanceId = FGuid::NewGuid();
	Child.ProcAttackScopeId = Child.AttackInstanceId;
	Child.CascadeId = Parent.CascadeId;
	Child.EffectOwnerId = FSoftObjectPath(&Definition);
	Child.OnHitEffects = Definition.OnHitEffects;
	Child.EffectDepth = Parent.EffectDepth + 1;
	Child.bGuaranteeEligibleHitEffects = Parent.bGuaranteeEligibleHitEffects;
	Child.ActiveSkillAssetLease = Parent.ActiveSkillAssetLease;
	Child.Continuation = Parent.Continuation;
	return Child;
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
	const TArray<FAreaTarget> Targets = CollectAreaTargets(World, Center, RadiusCm, AttackSpec.DamageContext.GetSourceSide());
	Result.CandidateCount = Targets.Num();
	FRootAttackRuntimeState State(AttackSpec.CascadeId, static_cast<int32>(GetTypeHash(AttackSpec.CascadeId)), FCombatCascadeLimits{});

	for (const FAreaTarget& Candidate : Targets)
	{
		if (Result.AcceptedCount >= State.CascadeBudget.GetMaxTargetsPerAreaQuery()
			|| World.bIsTearingDown || DamageCauser.IsActorBeingDestroyed())
		{
			break;
		}
		FCombatHitRequest Request = FCombatHitRequest::Issue(Candidate.Target, AttackSpec.AttackInstanceId);
		Request.DamageCauser = &DamageCauser;
		Request.ImpactPoint = Candidate.Target.Actor.IsValid() ? Candidate.Target.Actor->GetActorLocation() : Center;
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
	const UAreaWeaponEffectDataAsset& Area, const FCombatAttackSpec& Snapshot,
	const TSharedPtr<const FWeaponEffectAssetLease>& AssetLease)
{
	FAreaTickResult Result;
	const AWeaponAreaActor* AreaActor = Cast<AWeaponAreaActor>(&DamageCauser);
	if (!AreaActor || !AreaActor->AreaInstanceId.IsValid() || World.bIsTearingDown)
	{
		return Result;
	}

	// 장판의 연쇄 깊이와 루트 지연 예산은 유지하고 틱 확률만 새로 시작
	const FGuid AreaId = AreaActor->AreaInstanceId;
	const uint32 Generation = AreaActor->ActivationGeneration;
	FCombatAttackSpec TickSpec = Snapshot;
	TickSpec.AttackInstanceId = FGuid::NewGuid();
	TickSpec.ProcAttackScopeId = TickSpec.AttackInstanceId;
	TickSpec.CascadeId = FGuid::NewGuid();
	FRootAttackRuntimeState State(TickSpec.CascadeId, static_cast<int32>(GetTypeHash(TickSpec.CascadeId)), FCombatCascadeLimits{});
	if ((TickSpec.Continuation && !State.RestoreContinuation(TickSpec.Continuation, World))
		|| !State.CascadeBudget.TryBeginDerivedSpec(TickSpec.EffectDepth))
	{
		return Result;
	}

	const TArray<FAreaTarget> Targets = CollectAreaTargets(World, Center, Area.RadiusCm, TickSpec.DamageContext.GetSourceSide());
	Result.CandidateCount = Targets.Num();
#if !UE_BUILD_SHIPPING
	if (DebugWeaponEffectQueries.GetValueOnGameThread() != 0)
	{
		DrawDebugCircle(&World, Center, Area.RadiusCm, 32, FColor::Orange, false, 1.25f,
			0, 0.f, FVector::ForwardVector, FVector::RightVector, false);
	}
#endif

	const int32 MaxTargets = State.CascadeBudget.GetMaxTargetsPerAreaQuery();
	for (const FAreaTarget& Candidate : Targets)
	{
		if (Result.AcceptedCount >= MaxTargets || World.bIsTearingDown
			|| AreaActor->ActivationGeneration != Generation || AreaActor->AreaInstanceId != AreaId)
		{
			break;
		}
		FCombatHitRequest Request = FCombatHitRequest::Issue(Candidate.Target, TickSpec.AttackInstanceId);
		Request.DamageCauser = &DamageCauser;
		Request.AssetLease = AssetLease;
		Request.DeliveryLifetime.Emplace(AreaActor->DeliveryLifetime);
		Request.ImpactPoint = Candidate.Target.Actor.IsValid() ? Candidate.Target.Actor->GetActorLocation() : Center;
		if (FCombatHitResolver::ResolveHit(Request, TickSpec, &State).bAcceptedHit)
		{
			++Result.AcceptedCount;
			Result.HitTargets.Add(Candidate.Target);
		}
	}
	Result.RngDrawCount = State.GetRngDrawCount();
	return Result;
}
