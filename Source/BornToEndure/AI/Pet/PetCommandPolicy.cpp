/**
 * @file PetCommandPolicy.cpp
 * @brief Pet 명령의 수명과 입력 순서로 실행 교체, 완료 효과와 공격 재개를 판정합니다.
 */
#include "AI/Pet/PetCommandPolicy.h"

namespace
{
using EKind = EPetCommandKind;
using EReason = EPetCommandReason;
using EOutcome = EPetCommandOutcome;
using EStage = EPetCommandStage;

bool IsSkill(EKind Kind)
{
	return Kind == EKind::EnemySkill || Kind == EKind::SupportSkill;
}

bool IsProtected(EStage Stage)
{
	return Stage == EStage::Casting || Stage == EStage::CommittedInteraction;
}

EReason Validate(const FPetCommand& Command, const FPetCommandEligibility& Input, const FPetCommandContext& Context)
{
	if (Command.ExpiresAtSeconds.IsSet())
	{
		const double Deadline = Command.ExpiresAtSeconds.GetValue();
		if (!FMath::IsFinite(Deadline) || !FMath::IsFinite(Context.NowSeconds))
		{
			return EReason::InvalidPayload;
		}
		if (Context.NowSeconds >= Deadline)
		{
			return EReason::Deadline;
		}
	}

	// 전술 위치와 발령 시 캡처한 대상·스킬 자격 확인
	if (Command.Kind == EKind::SetTactic && Command.Tactic == EPetTactic::Guard &&
		(!Command.GuardLocation.IsSet() || Command.GuardLocation->ContainsNaN()))
	{
		return EReason::InvalidPayload;
	}
	if (Command.Kind == EKind::Attack || IsSkill(Command.Kind) || Command.Kind == EKind::Interact)
	{
		if (!Input.bSupportedTarget)
		{
			return EReason::UnsupportedTarget;
		}
		if (Command.Kind != EKind::SupportSkill && !Input.bTargetSpecified)
		{
			return EReason::InvalidTarget;
		}
		if (Command.Kind != EKind::SupportSkill && !Input.bTargetCurrent)
		{
			return EReason::TargetLost;
		}
		if (IsSkill(Command.Kind) && (Command.SkillId.IsNone() || !Input.bSkillAvailable))
		{
			return EReason::SkillUnavailable;
		}
		if (!Input.bTacticAllows)
		{
			return EReason::SettingsChanged;
		}
		if (Context.bPlayerOwnsMovement && Input.bNeedsMovement)
		{
			return EReason::MovementOwnedByPlayer;
		}
	}
	if (Context.bPlayerOwnsMovement && Command.Kind == EKind::Recall)
	{
		return EReason::MovementOwnedByPlayer;
	}
	return EReason::None;
}

void Record(FPetCommandDecision& Decision, const FPetCommand& Command, EOutcome Outcome, EReason Reason = EReason::None)
{
	Decision.Results.Add({ Command.PetId, Command.OrderSequence, Outcome, Reason });
}

void FinishSlot(FPetCommandDecision& Decision, TOptional<FPetCommand>& Slot, EOutcome Outcome, EReason Reason)
{
	if (Slot.IsSet())
	{
		Record(Decision, Slot.GetValue(), Outcome, Reason);
		Slot.Reset();
	}
}

void RevokeActive(FPetCommandDecision& Decision)
{
	Decision.Revoke = Decision.NextState.Active;
	Decision.NextState.Active.Reset();
}

void CancelActive(FPetCommandDecision& Decision, EOutcome Outcome, EReason Reason)
{
	if (Decision.NextState.Active.IsSet())
	{
		Record(Decision, Decision.NextState.Active->Command, Outcome, Reason);
		RevokeActive(Decision);
	}
}

void Start(FPetCommandDecision& Decision, const FPetCommand& Command, const FPetCommandEligibility& Input, bool bIssuedUnderStop)
{
	FPetCommandState& State = Decision.NextState;
	FPetCommandExecution Execution;
	Execution.Command = Command;
	Execution.ActionGeneration = ++State.LastActionGeneration;
	Execution.bIssuedUnderStop = bIssuedUnderStop;
	Execution.bMayApproachTarget = Input.bNeedsMovement;
	if (Command.Kind == EKind::Recall)
	{
		Execution.Stage = EStage::Returning;
	}
	else if (Command.Kind == EKind::Attack && !Input.bNeedsMovement)
	{
		Execution.Stage = EStage::Attack;
	}
	// 스킬 발동·상호작용 확정은 실행자의 실제 진입 통지에서 보호한다.
	State.Active = Execution;
	Decision.Start = Execution;
}

void ContinueAfterEnd(FPetCommandDecision& Decision, const FPetCommandContext& Context)
{
	FPetCommandState& State = Decision.NextState;
	auto TryContinue = [&](TOptional<FPetCommand>& Slot, const FPetCommandEligibility& Input, bool bIssuedUnderStop)
	{
		if (Slot.IsSet())
		{
			const FPetCommand Command = Slot.GetValue();
			Slot.Reset();
			const EReason Reason = Validate(Command, Input, Context);
			if (Reason == EReason::None)
			{
				Start(Decision, Command, Input, bIssuedUnderStop);
			}
			else
			{
				Record(Decision, Command, Reason == EReason::Deadline ? EOutcome::Expired : EOutcome::Failed, Reason);
			}
		}
	};

	// 최신 대기 명령 우선, 남은 공격은 원래 대상과 현재 권한으로 재검증
	TryContinue(State.Pending, Context.Pending, State.bPendingIssuedUnderStop);
	State.bPendingIssuedUnderStop = false;
	if (!State.Active.IsSet())
	{
		TryContinue(State.Resume, Context.Resume, State.bStop);
	}
}

bool ApplySetting(FPetCommandDecision& Decision, const FPetCommand& Command)
{
	FPetCommandState& State = Decision.NextState;
	bool bCancelOlder = false;
	switch (Command.Kind)
	{
	case EKind::SetAutoSkill:
		State.bAutoSkill = Command.bEnabled;
		State.LastAutoSkillSequence = Command.OrderSequence;
		break;
	case EKind::SetTactic:
		State.Tactic = Command.Tactic;
		State.GuardLocation = Command.Tactic == EPetTactic::Guard ? Command.GuardLocation : TOptional<FVector>();
		State.LastTacticSequence = Command.OrderSequence;
		bCancelOlder = true;
		break;
	case EKind::SetStop:
		State.bStop = Command.bEnabled;
		State.LastStopSequence = Command.OrderSequence;
		bCancelOlder = State.bStop;
		break;
	case EKind::Reset:
		State.Tactic = EPetTactic::Follow;
		State.GuardLocation.Reset();
		State.bStop = false;
		State.LastResetSequence = Command.OrderSequence;
		State.LastStopSequence = Command.OrderSequence;
		State.LastTacticSequence = Command.OrderSequence;
		bCancelOlder = true;
		break;
	default:
		return false;
	}

	// 보호 구간의 실제 실행은 유지하고 오래된 후속 의도만 폐기
	if (bCancelOlder)
	{
		FinishSlot(Decision, State.Pending, EOutcome::Cancelled, EReason::SettingsChanged);
		FinishSlot(Decision, State.Resume, EOutcome::Cancelled, EReason::SettingsChanged);
		if (State.Active.IsSet() && !IsProtected(State.Active->Stage))
		{
			CancelActive(Decision, EOutcome::Cancelled, EReason::SettingsChanged);
		}
	}
	Record(Decision, Command, EOutcome::Accepted);
	Record(Decision, Command, EOutcome::Completed);
	return true;
}

void Submit(FPetCommandDecision& Decision, const FPetCommand& Command, const FPetCommandContext& Context)
{
	FPetCommandState& State = Decision.NextState;
	if (Command.OrderSequence == 0 || Command.OrderSequence <= State.LastSeenSequence)
	{
		Record(Decision, Command, EOutcome::Rejected,
			Command.OrderSequence == State.LastSeenSequence ? EReason::Duplicate : EReason::Stale);
		return;
	}
	State.LastSeenSequence = Command.OrderSequence;
	const EReason Reason = Validate(Command, Context.Incoming, Context);
	if (Reason != EReason::None)
	{
		Record(Decision, Command, Reason == EReason::Deadline ? EOutcome::Expired : EOutcome::Rejected, Reason);
		return;
	}
	if (ApplySetting(Decision, Command))
	{
		return;
	}

	// 새 직접 지시가 기존 재개 후보와 대기 주문을 대체
	State.LastDirectSequence = Command.OrderSequence;
	FinishSlot(Decision, State.Resume, EOutcome::Superseded, EReason::Replaced);
	if (State.Active.IsSet() && IsProtected(State.Active->Stage))
	{
		FinishSlot(Decision, State.Pending, EOutcome::Superseded, EReason::Replaced);
		State.Pending = Command;
		State.bPendingIssuedUnderStop = State.bStop;
		Record(Decision, Command, EOutcome::Deferred);
		return;
	}

	// 수동 스킬에 양보한 공격은 주문을 종결하지 않고 실행만 회수
	if (State.Active.IsSet() && State.Active->Command.Kind == EKind::Attack && IsSkill(Command.Kind))
	{
		State.Resume = State.Active->Command;
		RevokeActive(Decision);
	}
	else
	{
		CancelActive(Decision, EOutcome::Superseded, EReason::Replaced);
	}
	Record(Decision, Command, EOutcome::Accepted);
	Start(Decision, Command, Context.Incoming, State.bStop);
}

void HandleEvent(FPetCommandDecision& Decision, const FPetCommandEvent& Event, const FPetCommandContext& Context)
{
	FPetCommandState& State = Decision.NextState;
	const FPetCommand& Command = Event.Command;
	const bool bSubmit = Event.Signal == EPetCommandSignal::Submit;
	if (!State.PetId.IsValid() || Command.PetId != State.PetId || Event.LifeGeneration != State.LifeGeneration)
	{
		if (bSubmit)
		{
			Record(Decision, Command, EOutcome::Rejected, EReason::WrongRecipient);
		}
		return;
	}

	// 종료 사건은 준비·소유 해제 이후에도 실행 권한을 회수
	if (Event.Signal == EPetCommandSignal::Downed || Event.Signal == EPetCommandSignal::Removed)
	{
		State.EndReason = Event.Signal == EPetCommandSignal::Removed || State.EndReason == EReason::Gone ?
			EReason::Gone : EReason::Downed;
		CancelActive(Decision, EOutcome::Cancelled, State.EndReason);
		FinishSlot(Decision, State.Pending, EOutcome::Cancelled, State.EndReason);
		FinishSlot(Decision, State.Resume, EOutcome::Cancelled, State.EndReason);
		return;
	}
	if (State.EndReason != EReason::None || !Context.bAlive || !Context.bReady || !Context.bOwnedInWorld)
	{
		if (bSubmit)
		{
			EReason Reason = State.EndReason;
			if (Reason == EReason::None)
			{
				Reason = !Context.bAlive ? EReason::Downed : EReason::NotReady;
			}
			Record(Decision, Command, EOutcome::Rejected, Reason);
		}
		return;
	}
	if (bSubmit)
	{
		Submit(Decision, Command, Context);
		return;
	}

	// 아직 실행되지 않은 대기·재개 주문의 기한 확인
	if (Event.Signal == EPetCommandSignal::Expire)
	{
		for (TOptional<FPetCommand>* Slot : { &State.Pending, &State.Resume })
		{
			if (Slot->IsSet() && Slot->GetValue().OrderSequence == Command.OrderSequence &&
				Slot->GetValue().ExpiresAtSeconds.IsSet() && Context.NowSeconds >= Slot->GetValue().ExpiresAtSeconds.GetValue())
			{
				FinishSlot(Decision, *Slot, EOutcome::Expired, EReason::Deadline);
				return;
			}
		}
	}

	// 낡은 실행 통지와 잘못된 단계 변경 차단
	if (!State.Active.IsSet() || State.Active->Command.OrderSequence != Command.OrderSequence ||
		State.Active->ActionGeneration != Event.ActionGeneration)
	{
		return;
	}
	FPetCommandExecution& Execution = State.Active.GetValue();
	const EKind Kind = Execution.Command.Kind;
	if (Event.Signal == EPetCommandSignal::EnterStage)
	{
		if ((Execution.Stage == EStage::Approach && ((IsSkill(Kind) && Event.Stage == EStage::Casting) ||
			(Kind == EKind::Attack && Event.Stage == EStage::Attack) ||
			(Kind == EKind::Interact && Event.Stage == EStage::Interaction))) ||
			(Execution.Stage == EStage::Interaction && Event.Stage == EStage::CommittedInteraction))
		{
			Execution.Stage = Event.Stage;
		}
		return;
	}

	// 적 스킬의 정상 완료 효과는 필드별 최신 설정을 존중
	const uint64 Sequence = Execution.Command.OrderSequence;
	if (Event.Signal == EPetCommandSignal::Success && Kind == EKind::EnemySkill && Execution.bIssuedUnderStop &&
		State.LastDirectSequence == Sequence && State.LastResetSequence < Sequence)
	{
		if (State.LastTacticSequence < Sequence)
		{
			State.Tactic = EPetTactic::Follow;
			State.GuardLocation.Reset();
		}
		if (State.LastStopSequence < Sequence)
		{
			State.bStop = false;
		}
	}
	if (Event.Signal == EPetCommandSignal::Expire)
	{
		if (IsProtected(Execution.Stage) || !Execution.Command.ExpiresAtSeconds.IsSet() ||
			!(Context.NowSeconds >= Execution.Command.ExpiresAtSeconds.GetValue()))
		{
			return;
		}
		CancelActive(Decision, EOutcome::Expired, EReason::Deadline);
	}
	else
	{
		const EOutcome Outcome = Event.Signal == EPetCommandSignal::Success ? EOutcome::Completed :
			(Event.Signal == EPetCommandSignal::Failure ? EOutcome::Failed : EOutcome::Cancelled);
		Record(Decision, Execution.Command, Outcome, Event.Reason);
		State.Active.Reset();
	}
	ContinueAfterEnd(Decision, Context);
}
}

FPetCommandDecision ReducePetCommand(const FPetCommandState& CurrentState, const FPetCommandEvent& Event,
	const FPetCommandContext& Context)
{
	FPetCommandDecision Decision;
	Decision.NextState = CurrentState;
	HandleEvent(Decision, Event, Context);

	// 확정 상태에서 자율 행동과 직접 지시의 경계 예외 산출
	if (!Decision.NextState.Pending.IsSet())
	{
		Decision.NextState.bPendingIssuedUnderStop = false;
	}
	const FPetCommandState& State = Decision.NextState;
	const bool bAvailable = Context.bReady && Context.bAlive && Context.bOwnedInWorld && State.EndReason == EReason::None;
	const bool bIdle = bAvailable && !State.Active.IsSet();
	Decision.bAllowAutonomousCombat = bIdle && !State.bStop;
	Decision.bAllowAutoSkill = Decision.bAllowAutonomousCombat && State.bAutoSkill;
	Decision.bMaintainAnchor = bIdle && !Context.bPlayerOwnsMovement && State.Tactic != EPetTactic::Free;
	Decision.bAllowRoaming = Decision.bAllowAutonomousCombat && !Context.bPlayerOwnsMovement && State.Tactic == EPetTactic::Free;
	if (bAvailable && State.Active.IsSet())
	{
		const EKind Kind = State.Active->Command.Kind;
		Decision.bBypassBoundary = Kind == EKind::Interact || Kind == EKind::Recall ||
			(Kind == EKind::Attack && State.Tactic == EPetTactic::Follow) ||
			(Kind == EKind::EnemySkill && State.Active->bIssuedUnderStop && State.Tactic == EPetTactic::Guard);
	}
	return Decision;
}
