/**
 * @file StateTreeTransitionProbeTask.cpp
 * @brief P03 시험 전용 Probe 태스크와 Controller별 격리 관찰 레지스트리를 구현합니다.
 */
#include "StateTreeTransitionProbeTask.h"

#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "StateTreeExecutionContext.h"

uint64 FPetSTProbeRegistry::NextTokenId = 0;

TMap<TWeakObjectPtr<const APetCompanionAIController>, FPetSTProbeControllerRecord>& FPetSTProbeRegistry::GetRecords()
{
	static TMap<TWeakObjectPtr<const APetCompanionAIController>, FPetSTProbeControllerRecord> Records;
	return Records;
}

void FPetSTProbeRegistry::ResetAll()
{
	GetRecords().Reset();
	NextTokenId = 0;
}

void FPetSTProbeRegistry::ClearController(const APetCompanionAIController* Controller)
{
	if (Controller)
	{
		GetRecords().Remove(Controller);
	}
}

FPetSTProbeControllerRecord FPetSTProbeRegistry::GetRecord(const APetCompanionAIController* Controller)
{
	if (!Controller)
	{
		return {};
	}

	if (const FPetSTProbeControllerRecord* Found = GetRecords().Find(Controller))
	{
		return *Found;
	}

	return {};
}

void FPetSTProbeRegistry::InjectEnterStatus(const APetCompanionAIController* Controller, EStateTreeRunStatus Status, bool bResetDesiredToIdle)
{
	if (!Controller)
	{
		return;
	}

	FPetSTProbeControllerRecord& Record = GetRecords().FindOrAdd(Controller);
	Record.PendingEnterStatus = Status;
	Record.bResetDesiredToIdleOnComplete = bResetDesiredToIdle;
}

void FPetSTProbeRegistry::InjectTickStatus(const APetCompanionAIController* Controller, EStateTreeRunStatus Status, bool bResetDesiredToIdle)
{
	if (!Controller)
	{
		return;
	}

	FPetSTProbeControllerRecord& Record = GetRecords().FindOrAdd(Controller);
	Record.PendingTickStatus = Status;
	Record.bResetDesiredToIdleOnComplete = bResetDesiredToIdle;
}

uint64 FPetSTProbeRegistry::RecordEnter(const APetCompanionAIController* Controller, EPetAIAction ProbeAction,
	const FPetAIExecutionKey& Key, TOptional<EStateTreeRunStatus>& OutInjectedStatus, bool& OutResetToIdle)
{
	OutInjectedStatus.Reset();
	OutResetToIdle = true;
	if (!Controller)
	{
		return 0;
	}

	FPetSTProbeControllerRecord& Record = GetRecords().FindOrAdd(Controller);
	const uint64 Token = ++NextTokenId;
	++Record.EnterCount;
	Record.ActiveTokenId = Token;
	Record.LastEnteredTokenId = Token;
	Record.LastEnteredKey = Key;
	Record.LastEnteredAction = ProbeAction;

	if (Record.PendingEnterStatus.IsSet())
	{
		OutInjectedStatus = Record.PendingEnterStatus;
		OutResetToIdle = Record.bResetDesiredToIdleOnComplete;
		Record.LastCompletionStatus = Record.PendingEnterStatus.GetValue();
		Record.PendingEnterStatus.Reset();
	}

	return Token;
}

bool FPetSTProbeRegistry::ConsumeTickInjection(const APetCompanionAIController* Controller,
	EStateTreeRunStatus& OutInjectedStatus, bool& OutResetToIdle)
{
	OutInjectedStatus = EStateTreeRunStatus::Running;
	OutResetToIdle = true;
	if (!Controller)
	{
		return false;
	}

	FPetSTProbeControllerRecord& Record = GetRecords().FindOrAdd(Controller);
	++Record.TickCount;
	if (!Record.PendingTickStatus.IsSet())
	{
		return false;
	}

	OutInjectedStatus = Record.PendingTickStatus.GetValue();
	OutResetToIdle = Record.bResetDesiredToIdleOnComplete;
	Record.LastCompletionStatus = OutInjectedStatus;
	Record.PendingTickStatus.Reset();
	return true;
}

void FPetSTProbeRegistry::RecordExit(const APetCompanionAIController* Controller, uint64 TokenId, const FPetAIExecutionKey& Key)
{
	if (!Controller)
	{
		return;
	}

	FPetSTProbeControllerRecord& Record = GetRecords().FindOrAdd(Controller);
	++Record.ExitCount;
	Record.LastExitedTokenId = TokenId;
	Record.LastExitedKey = Key;
	if (Record.ActiveTokenId == TokenId)
	{
		Record.ActiveTokenId = 0;
	}
}

FPetSTTask_TransitionProbe::FPetSTTask_TransitionProbe()
{
	bShouldCallTick = true;
	bShouldCopyBoundPropertiesOnTick = false;
	bShouldCopyBoundPropertiesOnExitState = false;
	bShouldStateChangeOnReselect = true;
}

EStateTreeRunStatus FPetSTTask_TransitionProbe::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	InstanceData.bHasCommittedKey = false;
	InstanceData.CommittedKey.Reset();
	InstanceData.CommittedPossessGeneration = 0;
	InstanceData.TokenId = 0;

	// 소유 Controller 및 Pet 준비 상태 검증
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Context.GetOwner());
	const APetCompanionCharacter* Pet = AI ? Cast<APetCompanionCharacter>(AI->GetPawn()) : nullptr;
	if (!IsValid(AI) || !IsValid(Pet) || !Pet->IsPetReady() || !Pet->IsPetAlive())
	{
		return EStateTreeRunStatus::Failed;
	}

	// 현재 실행 키 확정 및 Instance Data 토큰 발급
	const uint64 PossessGeneration = AI->GetPossessGeneration();
	const FPetAIExecutionKey Key = AI->GetDesiredExecutionKey();
	if (!AI->CommitActiveExecutionKey(Key, PossessGeneration))
	{
		return EStateTreeRunStatus::Failed;
	}

	TOptional<EStateTreeRunStatus> InjectedStatus;
	bool bResetToIdle = true;
	const uint64 TokenId = FPetSTProbeRegistry::RecordEnter(AI, InstanceData.ProbeAction, Key, InjectedStatus, bResetToIdle);

	InstanceData.CommittedKey = Key;
	InstanceData.CommittedPossessGeneration = PossessGeneration;
	InstanceData.TokenId = TokenId;
	InstanceData.bHasCommittedKey = true;

	// 조기 완료·실패 주입 시 다음 의도를 Idle로 되돌려 OnStateCompleted 재선택 유도
	if (InjectedStatus.IsSet())
	{
		if (bResetToIdle)
		{
			FPetAIExecutionKey IdleKey;
			IdleKey.Action = EPetAIAction::Idle;
			IdleKey.LifeGeneration = Pet->GetCommandState().LifeGeneration;
			AI->SetDesiredExecutionKey(IdleKey, PossessGeneration);
		}
		return InjectedStatus.GetValue();
	}

	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FPetSTTask_TransitionProbe::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Context.GetOwner());
	const APetCompanionCharacter* Pet = AI ? Cast<APetCompanionCharacter>(AI->GetPawn()) : nullptr;
	if (!IsValid(AI) || !IsValid(Pet) || !InstanceData.bHasCommittedKey
		|| AI->GetPossessGeneration() != InstanceData.CommittedPossessGeneration)
	{
		return EStateTreeRunStatus::Failed;
	}

	// 테스트 주입 완료·실패 처리
	EStateTreeRunStatus InjectedStatus = EStateTreeRunStatus::Running;
	bool bResetToIdle = true;
	if (FPetSTProbeRegistry::ConsumeTickInjection(AI, InjectedStatus, bResetToIdle))
	{
		if (bResetToIdle)
		{
			FPetAIExecutionKey IdleKey;
			IdleKey.Action = EPetAIAction::Idle;
			IdleKey.LifeGeneration = Pet->GetCommandState().LifeGeneration;
			AI->SetDesiredExecutionKey(IdleKey, InstanceData.CommittedPossessGeneration);
		}
		return InjectedStatus;
	}

	return EStateTreeRunStatus::Running;
}

void FPetSTTask_TransitionProbe::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& InstanceData = Context.GetInstanceData(*this);
	if (!InstanceData.bHasCommittedKey)
	{
		return;
	}

	// 자신이 열었던 토큰과 실행 키만 소유 세대 대조 후 해제
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(Context.GetOwner()))
	{
		FPetSTProbeRegistry::RecordExit(AI, InstanceData.TokenId, InstanceData.CommittedKey);
		AI->ClearActiveExecutionKey(InstanceData.CommittedKey, InstanceData.CommittedPossessGeneration);
	}

	InstanceData.bHasCommittedKey = false;
	InstanceData.CommittedKey.Reset();
	InstanceData.CommittedPossessGeneration = 0;
	InstanceData.TokenId = 0;
}
