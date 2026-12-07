/**
 * @file PetStateTreeTasks.cpp
 * @brief Pet StateTree 공통 조건 및 Idle 태스크의 실행 키 계약을 구현합니다.
 */
#include "AI/Pet/PetStateTreeTasks.h"

#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "NativeGameplayTags.h"
#include "StateTreeExecutionContext.h"

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_Pet_AI_Event_Reevaluate, "Pet.AI.Event.Reevaluate");

	APetCompanionAIController* ResolvePetAIController(const FStateTreeExecutionContext& Context)
	{
		return Cast<APetCompanionAIController>(Context.GetOwner());
	}
}

FGameplayTag GetPetAIReevaluateEventTag()
{
	return TAG_Pet_AI_Event_Reevaluate.GetTag();
}

FAIRequestID FPetMoveRequestTracker::ResetAndExtractInFlightRequest()
{
	const FAIRequestID PreviousId = RequestId;
	const bool bWasInFlight = PreviousId.IsValid() && !bPathSucceeded.IsSet();

	// 동기 Abort 콜백 재진입 시 새 상태를 오염시키지 않도록 먼저 소유권 해제
	*this = FPetMoveRequestTracker();
	return bWasInFlight ? PreviousId : FAIRequestID::InvalidRequest;
}

void FPetMoveRequestTracker::BeginIssue(const FPetAIExecutionKey& InKey, uint64 InPossessGeneration)
{
	Key = InKey;
	PossessGeneration = InPossessGeneration;
	RequestId = FAIRequestID::InvalidRequest;
	bPathSucceeded.Reset();
	EarlyResults.Reset();
	bIssuing = true;
}

void FPetMoveRequestTracker::RecordCompletion(FAIRequestID InRequestId, bool bSucceeded)
{
	if (!Key.IsValid() || !InRequestId.IsValid())
	{
		return;
	}

	if (bIssuing)
	{
		EarlyResults.FindOrAdd(static_cast<uint32>(InRequestId), bSucceeded);
		return;
	}

	if (InRequestId == RequestId && !bPathSucceeded.IsSet())
	{
		bPathSucceeded = bSucceeded;
	}
}

bool FPetMoveRequestTracker::CommitIssuedRequest(const FPetAIExecutionKey& ExpectedKey, uint64 ExpectedGeneration,
	FAIRequestID IssuedRequestId, bool bRequestSuccessful, bool bAlreadyAtGoal)
{
	if (Key != ExpectedKey || PossessGeneration != ExpectedGeneration)
	{
		return false;
	}

	bIssuing = false;
	RequestId = IssuedRequestId;
	const bool* Early = IssuedRequestId.IsValid()
		? EarlyResults.Find(static_cast<uint32>(IssuedRequestId))
		: nullptr;

	if (!bRequestSuccessful)
	{
		bPathSucceeded = bAlreadyAtGoal && (!Early || *Early);
	}
	else if (Early)
	{
		bPathSucceeded = *Early;
	}

	EarlyResults.Reset();
	return true;
}

void FPetMoveRequestTracker::SetImmediateResult(bool bSucceeded)
{
	bIssuing = false;
	RequestId = FAIRequestID::InvalidRequest;
	bPathSucceeded = bSucceeded;
	EarlyResults.Reset();
}

bool EvaluatePetApproachArrival(EPetAIApproachPurpose Purpose, const FPetArrivalCheckInput& Input)
{
	switch (Purpose)
	{
	case EPetAIApproachPurpose::NormalAttack:
		return FMath::IsFinite(Input.DistanceXYCm) && FMath::IsFinite(Input.AttackRangeCm)
			&& Input.AttackRangeCm >= 0.f && Input.DistanceXYCm <= Input.AttackRangeCm
			&& Input.bHasLineOfSight && Input.bWithinGuardBoundary;

	case EPetAIApproachPurpose::ActiveSkill:
		return FMath::IsFinite(Input.Distance3DCm) && FMath::IsFinite(Input.SkillCastRangeCm)
			&& Input.SkillCastRangeCm >= 0.f && Input.Distance3DCm <= Input.SkillCastRangeCm
			&& Input.bSkillSightValid && Input.bSkillReady && Input.bWithinGuardBoundary;

	case EPetAIApproachPurpose::Interaction:
		return FMath::IsFinite(Input.Distance3DCm) && FMath::IsFinite(Input.InteractionRangeCm)
			&& Input.InteractionRangeCm >= 0.f && Input.Distance3DCm <= Input.InteractionRangeCm
			&& Input.bInteractionEligible;

	case EPetAIApproachPurpose::Return:
		return FMath::IsFinite(Input.Distance3DCm) && FMath::IsFinite(Input.ArrivalRadiusCm)
			&& Input.ArrivalRadiusCm >= 0.f && Input.Distance3DCm <= Input.ArrivalRadiusCm
			&& Input.bHasCompletePath;

	case EPetAIApproachPurpose::Roam:
		return FMath::IsFinite(Input.Distance3DCm) && FMath::IsFinite(Input.RoamAcceptanceRadiusCm)
			&& Input.RoamAcceptanceRadiusCm >= 0.f && Input.Distance3DCm <= Input.RoamAcceptanceRadiusCm
			&& Input.bHasCompletePath;

	default:
		return false;
	}
}

bool EvaluatePetGuardBoundary(EPetAIApproachPurpose Purpose, bool bCurrentlyInsideGuard, bool bDestinationInsideGuard)
{
	switch (Purpose)
	{
	case EPetAIApproachPurpose::Return:
		// Guard 외부에서 내부 Anchor로 돌아오는 복귀 경로는 허용
		return bDestinationInsideGuard;

	case EPetAIApproachPurpose::NormalAttack:
		// 일반 자율 전투 이동은 현재 위치와 목적지 모두 Guard 내부로 제한
		return bCurrentlyInsideGuard && bDestinationInsideGuard;

	case EPetAIApproachPurpose::ActiveSkill:
		return bDestinationInsideGuard;

	case EPetAIApproachPurpose::Interaction:
		// D06: 직접 탐색 이동은 일시적으로 경계 제한 해제
		return true;

	case EPetAIApproachPurpose::Roam:
	default:
		return false;
	}
}

EPetAutonomousChoice EvaluatePetAutonomousPriority(const FPetAutonomousPriorityInput& Input)
{
	if (Input.bStop || Input.bHasDirectOrder)
	{
		return EPetAutonomousChoice::Idle;
	}

	if (Input.bNeedsReturn)
	{
		return EPetAutonomousChoice::Return;
	}

	if (Input.bHasCombatCandidate)
	{
		return EPetAutonomousChoice::Combat;
	}

	if (Input.bHasFutureInteractionCandidate)
	{
		return EPetAutonomousChoice::FutureInteraction;
	}

	if (Input.bAllowRoam && Input.bHasRoamCandidate)
	{
		return EPetAutonomousChoice::Roam;
	}

	return EPetAutonomousChoice::Idle;
}

void FPetFailedTargetBackoffTable::RecordFailure(const FCombatTargetRef& TargetRef, EPetAttackPointFailureReason Reason,
	double NowSeconds, float RetrySeconds, const FVector& Anchor, float AttackRange, const FVector& TargetLocation)
{
	AActor* TargetActor = TargetRef.Actor.Get();
	if (!TargetActor)
	{
		return;
	}

	const int32 ExistingIndex = Entries.IndexOfByPredicate([TargetActor](const FPetFailedTargetBackoff& Entry)
	{
		return Entry.TargetActor.Get() == TargetActor;
	});

	// 대상 상실 또는 정상 완료는 기존 유예 기록 제거
	if (Reason == EPetAttackPointFailureReason::TargetLost || Reason == EPetAttackPointFailureReason::None)
	{
		if (ExistingIndex != INDEX_NONE)
		{
			Entries.RemoveAtSwap(ExistingIndex);
		}
		return;
	}

	FPetFailedTargetBackoff& Entry = (ExistingIndex != INDEX_NONE) ? Entries[ExistingIndex] : Entries.AddDefaulted_GetRef();
	Entry.TargetActor = TargetRef.Actor;
	Entry.ActivationGeneration = TargetRef.ActivationGeneration;
	Entry.Reason = Reason;
	Entry.RetryAfterSeconds = NowSeconds + FMath::Max(0.f, RetrySeconds);
	Entry.RecordedAnchor = Anchor;
	Entry.RecordedAttackRange = AttackRange;
	Entry.RecordedTargetLocation = TargetLocation;
}

bool FPetFailedTargetBackoffTable::IsSuppressed(const FCombatTargetRef& TargetRef, double NowSeconds,
	const FVector& CurrentAnchor, float CurrentAttackRange, const FVector& CurrentTargetLocation, bool bNavAvailable) const
{
	const AActor* TargetActor = TargetRef.Actor.Get();
	if (!TargetActor)
	{
		return false;
	}

	const FPetFailedTargetBackoff* Entry = Entries.FindByPredicate([TargetActor](const FPetFailedTargetBackoff& Candidate)
	{
		return Candidate.TargetActor.Get() == TargetActor;
	});
	if (!Entry)
	{
		return false;
	}

	// 세대가 바뀌면 재활성화 대상으로 간주해 즉시 재평가 허용
	if (Entry->ActivationGeneration != TargetRef.ActivationGeneration)
	{
		return false;
	}

	constexpr double MaterialMoveToleranceSq = 50.0 * 50.0;
	const bool bConditionChanged =
		FVector::DistSquared(Entry->RecordedAnchor, CurrentAnchor) > MaterialMoveToleranceSq
		|| !FMath::IsNearlyEqual(Entry->RecordedAttackRange, CurrentAttackRange, 1.f)
		|| FVector::DistSquared(Entry->RecordedTargetLocation, CurrentTargetLocation) > MaterialMoveToleranceSq;

	switch (Entry->Reason)
	{
	case EPetAttackPointFailureReason::ProvenOutside:
		return !bConditionChanged;

	case EPetAttackPointFailureReason::SearchExhausted:
	case EPetAttackPointFailureReason::Unreachable:
	case EPetAttackPointFailureReason::NoLineOfSight:
		return !bConditionChanged && NowSeconds < Entry->RetryAfterSeconds;

	case EPetAttackPointFailureReason::NavUnavailable:
		return !bNavAvailable && NowSeconds < Entry->RetryAfterSeconds;

	case EPetAttackPointFailureReason::TargetLost:
	case EPetAttackPointFailureReason::None:
	default:
		return false;
	}
}

void FPetFailedTargetBackoffTable::PruneStaleEntries()
{
	Entries.RemoveAllSwap([](const FPetFailedTargetBackoff& Entry)
	{
		FCombatTargetRef Ref;
		Ref.Actor = Entry.TargetActor;
		Ref.ActivationGeneration = Entry.ActivationGeneration;
		return !Entry.TargetActor.IsValid() || !Ref.IsCurrent();
	});
}

bool FPetSTCondition_PetAlive::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	// Controller와 현재 소유 Pet 원본 상태 검증
	const APetCompanionAIController* AI = ResolvePetAIController(Context);
	const APetCompanionCharacter* Pet = AI ? Cast<APetCompanionCharacter>(AI->GetPawn()) : nullptr;
	const bool bAliveAndReady = IsValid(Pet)
		&& Pet->IsPetReady()
		&& Pet->IsPetAlive()
		&& IsValid(Pet->GetFollowPawn());

	return InstanceData.bInvert ? !bAliveAndReady : bAliveAndReady;
}

bool FPetSTCondition_ExecutionKeyChanged::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	// 목표 실행 키와 현재 활성 실행 키 대조
	const APetCompanionAIController* AI = ResolvePetAIController(Context);
	const bool bChanged = IsValid(AI) && (AI->GetDesiredExecutionKey() != AI->GetActiveExecutionKey());
	return InstanceData.bInvert ? !bChanged : bChanged;
}

bool FPetSTCondition_DesiredAction::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& InstanceData = Context.GetInstanceData(*this);

	// Controller가 확정한 목표 행동 일치 여부 판정
	const APetCompanionAIController* AI = ResolvePetAIController(Context);
	return IsValid(AI) && AI->GetDesiredExecutionKey().Action == InstanceData.RequiredAction;
}

FPetSTTask_Idle::FPetSTTask_Idle()
{
	bShouldCallTick = false;
	bShouldCopyBoundPropertiesOnTick = false;
	bShouldCopyBoundPropertiesOnExitState = false;
	bShouldStateChangeOnReselect = true;
}

EStateTreeRunStatus FPetSTTask_Idle::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.bHasCommittedKey = false;
	InstanceData.CommittedKey.Reset();
	InstanceData.CommittedPossessGeneration = 0;
	InstanceData.AuthorityToken = 0;

	// 소유 Controller 및 Pet 생존 상태 확인
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	const APetCompanionCharacter* Pet = AI ? Cast<APetCompanionCharacter>(AI->GetPawn()) : nullptr;
	if (!IsValid(AI) || !IsValid(Pet) || !Pet->IsPetReady() || !Pet->IsPetAlive())
	{
		return EStateTreeRunStatus::Failed;
	}

	// 현재 Idle 실행 키 확정 및 이동·공격 호출 없이 대기
	const uint64 PossessGeneration = AI->GetPossessGeneration();
	const FPetAIExecutionKey Key = AI->GetDesiredExecutionKey();
	if (AI->CommitActiveExecutionKey(Key, PossessGeneration))
	{
		InstanceData.CommittedKey = Key;
		InstanceData.CommittedPossessGeneration = PossessGeneration;
		InstanceData.bHasCommittedKey = true;
	}

	return EStateTreeRunStatus::Running;
}

void FPetSTTask_Idle::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	if (!InstanceData.bHasCommittedKey)
	{
		return;
	}

	// 자신이 확정했던 실행 키만 소유 세대 대조 후 정리
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->ClearActiveExecutionKey(InstanceData.CommittedKey, InstanceData.CommittedPossessGeneration);
	}

	InstanceData.bHasCommittedKey = false;
	InstanceData.CommittedKey.Reset();
	InstanceData.CommittedPossessGeneration = 0;
	InstanceData.AuthorityToken = 0;
}

FPetSTTask_ReturnAwareIdle::FPetSTTask_ReturnAwareIdle()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_ReturnAwareIdle::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->EvaluateAutonomousBehavior();
	}
	return EStateTreeRunStatus::Running;
}

FPetSTTask_Returning::FPetSTTask_Returning()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Returning::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartReturn(Data.CommittedKey, Data.CommittedPossessGeneration)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Returning::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateReturn(Data.CommittedKey, Data.CommittedPossessGeneration) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Returning::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopReturn(Data.CommittedKey, Data.CommittedPossessGeneration);
	}
	FPetSTTask_Idle::ExitState(Context, Transition);
}

FPetSTTask_Approaching::FPetSTTask_Approaching()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Approaching::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartApproach(Data.CommittedKey, Data.CommittedPossessGeneration)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Approaching::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateApproach(Data.CommittedKey, Data.CommittedPossessGeneration) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Approaching::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopApproach(Data.CommittedKey, Data.CommittedPossessGeneration);
	}
	FPetSTTask_Idle::ExitState(Context, Transition);
}

FPetSTTask_Attacking::FPetSTTask_Attacking()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Attacking::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartNormalAttack(Data.CommittedKey, Data.CommittedPossessGeneration, Data.AuthorityToken)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Attacking::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateNormalAttack(Data.CommittedKey, Data.CommittedPossessGeneration, Data.AuthorityToken) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Attacking::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopNormalAttack(Data.CommittedKey, Data.CommittedPossessGeneration, Data.AuthorityToken);
	}
	Data.AuthorityToken = 0;
	FPetSTTask_Idle::ExitState(Context, Transition);
}

FPetSTTask_Roaming::FPetSTTask_Roaming()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Roaming::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartRoam(Data.CommittedKey, Data.CommittedPossessGeneration)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Roaming::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateRoam(Data.CommittedKey, Data.CommittedPossessGeneration) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Roaming::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopRoam(Data.CommittedKey, Data.CommittedPossessGeneration);
	}
	FPetSTTask_Idle::ExitState(Context, Transition);
}

FPetSTTask_Casting::FPetSTTask_Casting()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Casting::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartActiveSkillCast(Data.CommittedKey, Data.CommittedPossessGeneration)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Casting::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateActiveSkillCast(Data.CommittedKey, Data.CommittedPossessGeneration) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Casting::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopActiveSkillCast(Data.CommittedKey, Data.CommittedPossessGeneration);
	}
	FPetSTTask_Idle::ExitState(Context, Transition);
}

FPetSTTask_Interacting::FPetSTTask_Interacting()
{
	bShouldCallTick = true;
}

EStateTreeRunStatus FPetSTTask_Interacting::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const EStateTreeRunStatus Status = FPetSTTask_Idle::EnterState(Context, Transition);
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return Status == EStateTreeRunStatus::Running && Data.bHasCommittedKey && AI
		&& AI->StartInteraction(Data.CommittedKey, Data.CommittedPossessGeneration)
		? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FPetSTTask_Interacting::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = ResolvePetAIController(Context);
	return AI ? AI->UpdateInteraction(Data.CommittedKey, Data.CommittedPossessGeneration) : EStateTreeRunStatus::Failed;
}

void FPetSTTask_Interacting::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (APetCompanionAIController* AI = ResolvePetAIController(Context))
	{
		AI->StopInteraction(Data.CommittedKey, Data.CommittedPossessGeneration);
	}
	FPetSTTask_Idle::ExitState(Context, Transition);
}
