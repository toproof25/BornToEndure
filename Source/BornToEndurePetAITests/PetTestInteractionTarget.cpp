/**
 * @file PetTestInteractionTarget.cpp
 * @brief P07 직접 상호작용 검증용 에디터 전용 IPetInteractable 시험 액터를 구현합니다.
 */
#include "PetTestInteractionTarget.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

APetTestInteractionTarget::APetTestInteractionTarget()
{
	PrimaryActorTick.bCanEverTick = false;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
}

void APetTestInteractionTarget::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoCompleteTimerHandle);
	}
	ActiveCallback.Unbind();
	LastRegisteredCallback.Unbind();
	Super::EndPlay(EndPlayReason);
}

bool APetTestInteractionTarget::QueryPetInteraction(const APetCompanionCharacter* Pet, FPetInteractionQuery& OutQuery) const
{
	++QueryCount;
	OutQuery = FPetInteractionQuery();
	OutQuery.LifetimeToken = LifetimeToken;
	OutQuery.ApproachLocation = GetActorLocation() + ApproachOffset;
	OutQuery.InteractionRangeCm = InteractionRangeCm;
	OutQuery.bCancellableAfterStart = bCancellableAfterStart;
	OutQuery.bEligible = bEligible && !IsActorBeingDestroyed() && IsValid(Pet);
	return true;
}

bool APetTestInteractionTarget::TryReservePetInteraction(const APetCompanionCharacter* Pet, uint64 ExpectedLifetimeToken, uint64& OutReservationId)
{
	++ReserveAttemptCount;
	OutReservationId = 0;

	if (!IsValid(Pet) || IsActorBeingDestroyed() || !bEligible || ExpectedLifetimeToken != LifetimeToken)
	{
		++ReserveDeniedCount;
		return false;
	}

	const FGuid PetId = Pet->GetPetInstanceId();
	if (!PetId.IsValid())
	{
		++ReserveDeniedCount;
		return false;
	}

	// 단일 소유자 예약 강제: 다른 Pet이 예약 또는 실행 중이면 거부
	if (ActiveReservationId != 0)
	{
		if (ReservedPetId == PetId && !bExecutionInProgress)
		{
			OutReservationId = ActiveReservationId;
			++ReserveSuccessCount;
			return true;
		}
		++ReserveDeniedCount;
		return false;
	}

	ActiveReservationId = ++NextReservationId;
	ReservedPetId = PetId;
	OutReservationId = ActiveReservationId;
	++ReserveSuccessCount;
	return true;
}

bool APetTestInteractionTarget::HasValidPetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken) const
{
	return IsValid(Pet)
		&& !IsActorBeingDestroyed()
		&& ReservationId != 0
		&& ActiveReservationId == ReservationId
		&& ReservedPetId == Pet->GetPetInstanceId()
		&& ExpectedLifetimeToken == LifetimeToken;
}

bool APetTestInteractionTarget::TryStartPetInteraction(APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExpectedLifetimeToken,
	uint64 ExecutionId, const FOnPetInteractionFinished& OnFinished, bool& bOutIsCancellable,
	TOptional<FPetInteractionResult>& OutImmediateResult)
{
	++StartAttemptCount;
	bOutIsCancellable = bCancellableAfterStart;
	OutImmediateResult.Reset();

	if (!HasValidPetReservation(Pet, ReservationId, ExpectedLifetimeToken) || !bEligible || ExecutionId == 0)
	{
		return false;
	}

	// 동일 ExecutionId 중복 시작 차단
	if (bExecutionInProgress || StartedExecutionIds.Contains(ExecutionId))
	{
		++DuplicateStartBlockedCount;
		return false;
	}

	StartedExecutionIds.Add(ExecutionId);
	ActiveExecutionId = ExecutionId;
	bExecutionInProgress = true;
	ActiveCallback = OnFinished;
	LastRegisteredCallback = OnFinished;
	++StartSuccessCount;

	if (bAutoCompleteSynchronously)
	{
		FPetInteractionResult Immediate;
		Immediate.ExecutionId = ExecutionId;
		Immediate.LifetimeToken = LifetimeToken;
		Immediate.PetId = ReservedPetId;
		Immediate.Kind = EPetInteractionResultKind::Succeeded;
		Immediate.Reason = EPetCommandReason::None;

		bExecutionInProgress = false;
		ActiveExecutionId = 0;
		ActiveReservationId = 0;
		ReservedPetId.Invalidate();
		ActiveCallback.Unbind();
		++ReservationReleaseCount;
		++CompletedExecutionCount;
		OutImmediateResult = Immediate;
		return true;
	}

	if (AutoCompleteDelaySeconds > 0.f)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				AutoCompleteTimerHandle,
				this,
				&APetTestInteractionTarget::HandleAutoCompleteTimer,
				AutoCompleteDelaySeconds,
				false);
		}
	}

	return true;
}

bool APetTestInteractionTarget::TryCancelPetInteraction(const APetCompanionCharacter* Pet, uint64 ReservationId, uint64 ExecutionId)
{
	if (!bExecutionInProgress || !bCancellableAfterStart
		|| ActiveReservationId != ReservationId
		|| ActiveExecutionId != ExecutionId
		|| (IsValid(Pet) && ReservedPetId != Pet->GetPetInstanceId()))
	{
		return false;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoCompleteTimerHandle);
	}

	// 취소 가능 구간 안전 취소 확정 및 예약 1회 해제
	bExecutionInProgress = false;
	ActiveExecutionId = 0;
	ActiveReservationId = 0;
	ReservedPetId.Invalidate();
	ActiveCallback.Unbind();
	++CancelSuccessCount;
	++ReservationReleaseCount;
	return true;
}

void APetTestInteractionTarget::ReleasePetReservation(const APetCompanionCharacter* Pet, uint64 ReservationId)
{
	// 실행 시작 전 접근 예약만 해제 (실행 중 취소 불가 예약은 실제 종료 시 해제)
	if (bExecutionInProgress || ReservationId == 0 || ActiveReservationId != ReservationId)
	{
		return;
	}
	if (IsValid(Pet) && ReservedPetId != Pet->GetPetInstanceId())
	{
		return;
	}

	ActiveReservationId = 0;
	ReservedPetId.Invalidate();
	++ReservationReleaseCount;
}

void APetTestInteractionTarget::InvalidateLifetimeToken()
{
	if (++LifetimeToken == 0)
	{
		++LifetimeToken;
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoCompleteTimerHandle);
	}
	if (ActiveReservationId != 0)
	{
		ActiveReservationId = 0;
		ReservedPetId.Invalidate();
		++ReservationReleaseCount;
	}
	bExecutionInProgress = false;
	ActiveExecutionId = 0;
	ActiveCallback.Unbind();
}

bool APetTestInteractionTarget::CompleteActiveExecution(EPetInteractionResultKind Kind, EPetCommandReason Reason)
{
	if (!bExecutionInProgress)
	{
		return false;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoCompleteTimerHandle);
	}

	FPetInteractionResult Result;
	Result.ExecutionId = ActiveExecutionId;
	Result.LifetimeToken = LifetimeToken;
	Result.PetId = ReservedPetId;
	Result.Kind = Kind;
	Result.Reason = Reason;

	FOnPetInteractionFinished CallbackToInvoke = ActiveCallback;
	bExecutionInProgress = false;
	ActiveExecutionId = 0;
	if (ActiveReservationId != 0)
	{
		ActiveReservationId = 0;
		ReservedPetId.Invalidate();
		++ReservationReleaseCount;
	}
	ActiveCallback.Unbind();
	++CompletedExecutionCount;

	CallbackToInvoke.ExecuteIfBound(Result);
	return true;
}

bool APetTestInteractionTarget::InjectLateCallback(uint64 StaleExecutionId, uint64 StaleLifetimeToken,
	const FGuid& StalePetId, EPetInteractionResultKind Kind)
{
	if (!LastRegisteredCallback.IsBound())
	{
		return false;
	}

	FPetInteractionResult StaleResult;
	StaleResult.ExecutionId = StaleExecutionId;
	StaleResult.LifetimeToken = StaleLifetimeToken;
	StaleResult.PetId = StalePetId;
	StaleResult.Kind = Kind;
	StaleResult.Reason = (Kind == EPetInteractionResultKind::Succeeded) ? EPetCommandReason::None : EPetCommandReason::EffectFailed;
	LastRegisteredCallback.Execute(StaleResult);
	return true;
}

void APetTestInteractionTarget::ResetStateForTest()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AutoCompleteTimerHandle);
	}
	if (++LifetimeToken == 0)
	{
		++LifetimeToken;
	}
	ActiveReservationId = 0;
	ReservedPetId.Invalidate();
	ActiveExecutionId = 0;
	bExecutionInProgress = false;
	ActiveCallback.Unbind();
	LastRegisteredCallback.Unbind();
	StartedExecutionIds.Reset();
	QueryCount = 0;
	ReserveAttemptCount = 0;
	ReserveSuccessCount = 0;
	ReserveDeniedCount = 0;
	StartAttemptCount = 0;
	StartSuccessCount = 0;
	CancelSuccessCount = 0;
	ReservationReleaseCount = 0;
	CompletedExecutionCount = 0;
	DuplicateStartBlockedCount = 0;
}

void APetTestInteractionTarget::HandleAutoCompleteTimer()
{
	CompleteActiveExecution(EPetInteractionResultKind::Succeeded, EPetCommandReason::None);
}
