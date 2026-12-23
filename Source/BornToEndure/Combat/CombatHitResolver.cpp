/**
 * @file CombatHitResolver.cpp
 * @brief 피해 입장, 수신자 확정과 기존 효과 실행을 연결합니다.
 */
#include "Combat/CombatHitResolver.h"

#include "Combat/CombatDamageMath.h"
#include "Combat/CombatReceiver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Data/CombatTypes.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/DamageType.h"

namespace
{
	// 발급된 요청의 GUID는 토큰을 잃은 채 레거시 경로로 들어갈 수 없습니다.
	constexpr uint32 IssuedHitIdPrefix = 0x42544501;

	bool IsInWorld(const AActor* Actor, const UWorld* World)
	{
		return !Actor || Actor->GetWorld() == World;
	}

	FCombatHitResult NewResult(const FCombatDamageContext& Context)
	{
		FCombatHitResult Result;
		Result.Target = Context.Target;
		Result.AttackId = Context.AttackId;
		return Result;
	}

	float GetUEInputDamage(float Amount, const FDamageEvent& Event)
	{
		if (!Event.IsOfType(FRadialDamageEvent::ClassID))
		{
			return Amount;
		}

		// UE 5.8 AActor::InternalTakeRadialDamage와 같은 가장 가까운 충돌점 및 최소 피해.
		const FRadialDamageEvent& Radial = static_cast<const FRadialDamageEvent&>(Event);
		float ClosestSquared = UE_MAX_FLT;
		for (const FHitResult& Hit : Radial.ComponentHits)
		{
			const float Squared = (Hit.ImpactPoint - Radial.Origin).SizeSquared();
			if (Squared < ClosestSquared)
			{
				ClosestSquared = Squared;
			}
		}
		const float Scale = Radial.Params.GetDamageScale(FMath::Sqrt(ClosestSquared));
		return FMath::IsFinite(Scale) && FMath::IsFinite(Radial.Params.MinimumDamage)
			? FMath::Lerp(Radial.Params.MinimumDamage, Amount, FMath::Max(0.f, Scale)) : 0.f;
	}
}

struct FCombatIssuedHit
{
	FCombatTargetRef Target;
	FGuid AttackId;
	FGuid AttackInstanceId;
	bool bSpent = false;
};

struct FCombatHitDispatch
{
	const FCombatHitRequest Request;
	const FCombatAttackSpec& Spec;
	FRootAttackRuntimeState* State;
	float Amount;
	bool bUseRuntime = false;
	FCombatHitResult Result;
	const FCombatDamageEvent* Event = nullptr;
};

FCombatHitRequest FCombatHitRequest::Issue(const FCombatTargetRef& Target, const FGuid& AttackInstanceId)
{
	FCombatHitRequest Request;
	Request.Target = Target;
	Request.AttackId = FGuid::NewGuid();
	Request.AttackId.A = IssuedHitIdPrefix;
	Request.IssuedHit = MakeShared<FCombatIssuedHit>(FCombatIssuedHit{ Target, Request.AttackId, AttackInstanceId });
	return Request;
}

bool ICombatReceiver::CanAcceptLegacyCombatId(const FGuid& AttackId) const
{
	return AttackId.IsValid() && AttackId.A != IssuedHitIdPrefix
		&& LegacyCombatHits.Num() < MaxLegacyCombatHits && !LegacyCombatHits.Contains(AttackId);
}

bool FCombatHitResolver::CanAdmit(AActor& Target, ICombatReceiver& Receiver, float Amount,
	const FCombatDamageContext& Context, AController* EventInstigator, AActor* DamageCauser, bool bCompletingReservedHit)
{
	const UWorld* World = Target.GetWorld();
	if (!World || World->bIsTearingDown || !Target.HasAuthority() || !Target.CanBeDamaged()
		|| Receiver.IsCombatHitInProgress() != bCompletingReservedHit || Context.Target.Actor.Get() != &Target || !Context.Target.IsCurrent()
		|| !FMath::IsFinite(Amount) || Amount <= 0.f || !Context.AttackId.IsValid()
		|| !IsInWorld(Context.SourceActor.Get(), World) || !IsInWorld(Context.SourceController.Get(), World)
		|| !IsInWorld(EventInstigator, World) || !IsInWorld(DamageCauser, World)
		|| !IsInWorld(DamageCauser ? DamageCauser->GetOwner() : nullptr, World))
	{
		return false;
	}

	ECombatSide SourceSide = Context.GetSourceSide();
	if (SourceSide == ECombatSide::Unspecified && EventInstigator)
	{
		SourceSide = ICombatReceiver::GetSide(EventInstigator->GetPawn());
	}
	if (SourceSide == ECombatSide::Unspecified && DamageCauser)
	{
		SourceSide = ICombatReceiver::GetSide(DamageCauser);
		if (SourceSide == ECombatSide::Unspecified)
		{
			SourceSide = ICombatReceiver::GetSide(DamageCauser->GetOwner());
		}
	}
	return (SourceSide == ECombatSide::Unspecified || SourceSide != Receiver.GetCombatSide())
		&& Receiver.CanWriteCombatHealth(Context, EventInstigator, DamageCauser);
}

bool FCombatHitResolver::CanReceiveHit(const FCombatHitRequest& Request, const FCombatAttackSpec& Spec)
{
	if (!IsInGameThread())
	{
		return false;
	}
	AActor* Target = Request.Target.Actor.Get();
	ICombatReceiver* Receiver = Cast<ICombatReceiver>(Target);
	FCombatDamageContext Context = Spec.DamageContext;
	Context.AttackId = Request.AttackId;
	Context.Target = Request.Target;
	return Request.IsDeliveryCurrent() && Receiver && CanAdmit(*Target, *Receiver, Spec.DamageBeforeTargetModifiers, Context,
		Context.SourceController.Get(), Request.DamageCauser.Get());
}

float FCombatHitResolver::ReceiveDamage(AActor& Target, ICombatReceiver& Receiver, float Amount,
	const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser)
{
	if (!IsInGameThread())
	{
		return 0.f;
	}
	const FCombatDamageEvent* CombatEvent = Event.IsOfType(FCombatDamageEvent::ClassID)
		? &static_cast<const FCombatDamageEvent&>(Event) : nullptr;
	if (CombatEvent && CombatEvent->bInternalDispatch)
	{
		FCombatHitDispatch* Dispatch = Receiver.PendingCombatDispatch;
		if (!Dispatch || Dispatch->Event != CombatEvent)
		{
			return 0.f;
		}
		Receiver.PendingCombatDispatch = nullptr;

		// 원래 스펙과 현재 생명을 검증한 예약만 확률과 HP 쓰기를 완료합니다.
		Dispatch->Result = CompleteReservedHit(Target, Receiver, *CombatEvent, *Dispatch);
		return Dispatch->Result.AppliedDamage;
	}

	FCombatDamageContext Context;
	if (CombatEvent)
	{
		Context = CombatEvent->Context;
	}
	else
	{
		Context.Target = FCombatTargetRef::Capture(&Target);
		Context.AttackId = FGuid::NewGuid();
		Context.Origin = ECombatAttackOrigin::Direct;
		Context.CapturePlayerCredit(EventInstigator ? EventInstigator->GetPawn() : DamageCauser);
		if (!Context.CreditPlayerState.IsValid() && DamageCauser)
		{
			Context.CapturePlayerCredit(DamageCauser->GetOwner());
		}
	}
	if (!FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return 0.f;
	}
	if (Event.IsOfType(FPointDamageEvent::ClassID))
	{
		const UPrimitiveComponent* HitComponent = static_cast<const FPointDamageEvent&>(Event).HitInfo.GetComponent();
		if (HitComponent && HitComponent->GetOwner() != &Target)
		{
			return 0.f;
		}
	}
	Amount = GetUEInputDamage(Amount, Event);
	if (!CanAdmit(Target, Receiver, Amount, Context, EventInstigator, DamageCauser)
		|| (CombatEvent && !Receiver.CanAcceptLegacyCombatId(Context.AttackId)))
	{
		return 0.f;
	}

	FCombatHitResult Result;
	{
		TGuardValue<bool> HitGuard(Receiver.bCombatHitInProgress, true);
		if (CombatEvent)
		{
			Receiver.LegacyCombatHits.Add(Context.AttackId);
		}
		Result = Receiver.CommitCombatHit(Amount, Context, Event, EventInstigator, DamageCauser);
	}
	if (IsValid(&Target) && !Target.IsActorBeingDestroyed())
	{
		Receiver.FinishCombatHit(Result);
	}
	return Result.AppliedDamage;
}

bool FCombatHitResolver::CanAcceptRequest(const ICombatReceiver& Receiver, const FCombatHitRequest& Request,
	const FCombatAttackSpec& Spec)
{
	const FCombatIssuedHit* Issued = Request.IssuedHit.Get();
	return Issued
		? !Issued->bSpent && Issued->Target.Actor == Request.Target.Actor
			&& Issued->Target.ActivationGeneration == Request.Target.ActivationGeneration && Issued->AttackId == Request.AttackId
			&& Issued->AttackInstanceId == Spec.AttackInstanceId && Spec.AttackInstanceId.IsValid()
		: Receiver.CanAcceptLegacyCombatId(Request.AttackId);
}

FCombatHitResult FCombatHitResolver::CompleteReservedHit(AActor& Target, ICombatReceiver& Receiver,
	const FCombatDamageEvent& Event, FCombatHitDispatch& Dispatch)
{
	const FCombatDamageContext& Context = Event.Context;
	const FCombatAttackSpec& AttackSpec = Dispatch.Spec;
	const FCombatHitRequest& Request = Dispatch.Request;
	FRootAttackRuntimeState* State = Dispatch.State;
	const float BaseDamage = Dispatch.Amount;
	AController* SourceController = Context.SourceController.Get();
	AActor* DamageCauser = Request.DamageCauser.Get();
	if (!Request.IsDeliveryCurrent() || BaseDamage != AttackSpec.DamageBeforeTargetModifiers
		|| !CanAdmit(Target, Receiver, BaseDamage, Context, SourceController, DamageCauser, true)
		|| !CanAcceptRequest(Receiver, Request, AttackSpec))
	{
		return NewResult(Context);
	}

	const bool bTerminal = Context.Origin == ECombatAttackOrigin::DamageOverTime;
	const bool bDerived = AttackSpec.EffectDepth > 0 || Context.Origin == ECombatAttackOrigin::EffectChild
		|| Context.Origin == ECombatAttackOrigin::AreaTick;
	const bool bUseRuntime = !bTerminal && State && AttackSpec.CascadeId.IsValid() && State->CascadeBudget.GetCascadeId() == AttackSpec.CascadeId;
	const bool bRequireRuntime = bDerived || !AttackSpec.BeforeDamageEffects.IsEmpty() || !AttackSpec.OnHitEffects.IsEmpty();
	if ((!bTerminal && bRequireRuntime && !bUseRuntime) || (bUseRuntime
		&& (!State->CascadeBudget.IsDepthSupported(AttackSpec.EffectDepth) || !State->CascadeBudget.TryConsumeHitRequest(bDerived))))
	{
		return NewResult(Context);
	}

	// 이 지점부터 수신자 HP 쓰기까지 외부 호출 없이 값과 확률만 계산합니다.
	if (Request.IssuedHit)
	{
		Request.IssuedHit->bSpent = true;
	}
	else
	{
		Receiver.LegacyCombatHits.Add(Context.AttackId);
	}

	Dispatch.bUseRuntime = bUseRuntime;
	const float Damage = bUseRuntime ? FWeaponEffectExecutor::ApplyBeforeDamage(AttackSpec, *State) : BaseDamage;
	FCombatDamageEvent Notification(Context);
	Notification.DamageTypeClass = Event.DamageTypeClass;
	return Receiver.CommitCombatHit(Damage, Context, Notification, SourceController, DamageCauser);
}

FCombatHitResult FCombatHitResolver::ResolveHit(const FCombatHitRequest& Request, const FCombatAttackSpec& AttackSpec,
	FRootAttackRuntimeState* State)
{
	FCombatDamageContext Context = AttackSpec.DamageContext;
	Context.Target = Request.Target;
	Context.AttackId = Request.AttackId;
	if (!IsInGameThread())
	{
		return NewResult(Context);
	}
	FCombatHitDispatch Dispatch{ Request, AttackSpec, State, AttackSpec.DamageBeforeTargetModifiers, false, NewResult(Context) };

	AActor* Target = Request.Target.Actor.Get();
	ICombatReceiver* Receiver = Cast<ICombatReceiver>(Target);
	AController* SourceController = Context.SourceController.Get();
	AActor* DamageCauser = Request.DamageCauser.Get();
	Context.CapturePlayerCredit(Context.SourceActor.Get());
	const float BaseDamage = Dispatch.Amount;
	if (!Request.IsDeliveryCurrent() || !Receiver || !CanAdmit(*Target, *Receiver, BaseDamage, Context, SourceController, DamageCauser)
		|| !CanAcceptRequest(*Receiver, Request, AttackSpec))
	{
		return Dispatch.Result;
	}

	const TWeakObjectPtr<UWorld> World = Target->GetWorld();
	{
		TGuardValue<bool> HitGuard(Receiver->bCombatHitInProgress, true);
		FCombatDamageEvent Event(FCombatDamageContext(Context), true);
		Dispatch.Event = &Event;
		Event.DamageTypeClass = Request.DamageTypeClass.Get() ? Request.DamageTypeClass.Get() : UDamageType::StaticClass();
		TGuardValue<FCombatHitDispatch*> DispatchGuard(Receiver->PendingCombatDispatch, &Dispatch);
		Target->TakeDamage(BaseDamage, Event, SourceController, DamageCauser);
	}

	const FCombatHitResult& Result = Dispatch.Result;
	if (IsValid(Target) && !Target->IsActorBeingDestroyed())
	{
		Receiver->FinishCombatHit(Result);
	}
	if (UWorld* CurrentWorld = World.Get(); Dispatch.bUseRuntime && Dispatch.Request.IsDeliveryCurrent()
		&& CurrentWorld && !CurrentWorld->bIsTearingDown)
	{
		FWeaponEffectExecutor::HandleResolvedHit(*CurrentWorld, Dispatch.Request, AttackSpec, Result, Context, *State);
	}
	return Result;
}
