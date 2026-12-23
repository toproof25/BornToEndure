/**
 * @file PetCommandPolicyTests.cpp
 * @brief 월드 없는 사건 순서로 Pet 명령 종결, 권한 및 재개의 불변 조건을 검사합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "AI/Pet/PetCommandPolicy.h"
#include "Misc/AutomationTest.h"
#include <limits>

namespace
{
using EKind = EPetCommandKind;
using EOutcome = EPetCommandOutcome;
using EReason = EPetCommandReason;
using ESignal = EPetCommandSignal;
using EStage = EPetCommandStage;

struct FPolicyFixture
{
	FPetCommandState State;
	FPetCommandContext Context;
	FPetCommandDecision Last;
	TArray<FPetCommandResult> History;

	FPolicyFixture()
	{
		State.PetId = FGuid(1, 2, 3, 4);
		State.LifeGeneration = 5;
		Context.bOwnedInWorld = Context.bReady = Context.bAlive = true;
		Context.Incoming.bTargetCurrent = Context.Incoming.bSkillAvailable = true;
		Context.Pending = Context.Resume = Context.Incoming;
	}

	FPetCommand Make(uint64 Sequence, EKind Kind) const
	{
		FPetCommand Command;
		Command.PetId = State.PetId;
		Command.OrderSequence = Sequence;
		Command.Kind = Kind;
		Command.SkillId = TEXT("TestSkill");
		Command.Enemy.ActivationGeneration = 7;
		Command.InteractionLifetime = 11;
		Command.Tactic = EPetTactic::Guard;
		Command.GuardLocation = FVector(120, 0, 0);
		Command.bEnabled = true;
		return Command;
	}

	void Apply(const FPetCommandEvent& Event)
	{
		Last = ReducePetCommand(State, Event, Context);
		State = Last.NextState;
		History.Append(Last.Results);
	}

	void Send(const FPetCommand& Command)
	{
		FPetCommandEvent Event;
		Event.Command = Command;
		Event.LifeGeneration = State.LifeGeneration;
		Apply(Event);
	}

	void Send(uint64 Sequence, EKind Kind)
	{
		Send(Make(Sequence, Kind));
	}

	void Signal(ESignal SignalKind, uint64 Sequence, uint64 Generation,
		EStage Stage = EStage::Approach, EReason Reason = EReason::None)
	{
		FPetCommandEvent Event;
		Event.Command = Make(Sequence, EKind::Attack);
		Event.LifeGeneration = State.LifeGeneration;
		Event.ActionGeneration = Generation;
		Event.Signal = SignalKind;
		Event.Stage = Stage;
		Event.Reason = Reason;
		Apply(Event);
	}

	int32 Count(uint64 Sequence, EOutcome Outcome) const
	{
		return History.FilterByPredicate([=](const FPetCommandResult& Result)
		{
			return Result.OrderSequence == Sequence && Result.Outcome == Outcome;
		}).Num();
	}

	bool Running(uint64 Sequence) const
	{
		return State.Active.IsSet() && State.Active->Command.OrderSequence == Sequence;
	}
	bool Waiting(uint64 Sequence) const
	{
		return State.Pending.IsSet() && State.Pending->OrderSequence == Sequence;
	}
	bool ReasonIs(EReason Reason) const
	{
		return Last.Results.Num() == 1 && Last.Results[0].Reason == Reason;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyQueueTest, "BornToEndure.Pet.CommandPolicy.T01a",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyQueueTest::RunTest(const FString& Parameters)
{
	FPolicyFixture F;
	F.Send(1, EKind::EnemySkill);
	F.Signal(ESignal::EnterStage, 1, 1, EStage::Casting);
	F.Send(2, EKind::SetTactic);
	F.Send(3, EKind::SetStop);
	F.Send(4, EKind::Attack);
	F.Send(5, EKind::Recall);
	F.Send(6, EKind::SupportSkill);
	F.Send(7, EKind::EnemySkill);
	TestTrue(TEXT("Only the latest order waits"), F.Running(1) && F.Waiting(7) && !F.Last.Start.IsSet());
	F.Signal(ESignal::Success, 1, 1);
	TestTrue(TEXT("Newest order starts under latest settings"), F.Running(7) && F.State.bStop && F.State.Tactic == EPetTactic::Guard);
	for (uint64 Sequence = 4; Sequence <= 6; ++Sequence)
	{
		TestEqual(TEXT("Each displaced order ends once"), F.Count(Sequence, EOutcome::Superseded), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyResetTest, "BornToEndure.Pet.CommandPolicy.T01b",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyResetTest::RunTest(const FString& Parameters)
{
	FPolicyFixture F;
	FPetCommand Auto = F.Make(1, EKind::SetAutoSkill);
	Auto.bEnabled = false;
	F.Send(Auto);
	F.Send(2, EKind::SetTactic);
	F.Send(3, EKind::Attack);
	F.Send(4, EKind::SetStop);
	TestTrue(TEXT("Stop cancels older attack and maintains Guard"), F.Count(3, EOutcome::Cancelled) == 1 && F.Last.bMaintainAnchor);
	F.Send(5, EKind::Attack);
	TestTrue(TEXT("New attack owns only direct permission"), F.Running(5) && !F.Last.bAllowAutonomousCombat);
	F.Signal(ESignal::Success, 5, 2);
	TestTrue(TEXT("D01 preserves Stop"), F.State.bStop);
	F.Send(6, EKind::Attack);
	F.Send(7, EKind::Reset);
	TestTrue(TEXT("Reset releases Guard and preserves AutoSkill"), !F.State.bAutoSkill && !F.State.bStop &&
		F.State.Tactic == EPetTactic::Follow && !F.State.GuardLocation.IsSet() && !F.State.Active.IsSet());
	F.Send(8, EKind::Attack);
	TestTrue(TEXT("Attack after Reset accepted"), F.Running(8));
	F.Signal(ESignal::Downed, 8, 3);
	F.Send(9, EKind::Recall);
	TestTrue(TEXT("Downed refuses new action"), F.ReasonIs(EReason::Downed) && !F.Last.Start.IsSet());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyValidationTest, "BornToEndure.Pet.CommandPolicy.T01c",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyValidationTest::RunTest(const FString& Parameters)
{
	FPolicyFixture F;
	F.Send(1, EKind::EnemySkill);
	F.Signal(ESignal::EnterStage, 1, 1, EStage::Casting);
	FPetCommand Pending = F.Make(2, EKind::Attack);
	Pending.ExpiresAtSeconds = 3.0;
	F.Send(Pending);
	FPetCommand Guard = F.Make(3, EKind::SetTactic);
	Guard.GuardLocation = FVector::ZeroVector;
	Guard.GuardLocation->X = std::numeric_limits<double>::quiet_NaN();
	F.Send(Guard);
	TestTrue(TEXT("Invalid Guard preserves pending"), F.Waiting(2) && F.ReasonIs(EReason::InvalidPayload));
	F.Context.Incoming.bTargetCurrent = false;
	F.Send(4, EKind::Attack);
	TestTrue(TEXT("Lost target preserves pending"), F.Waiting(2) && F.ReasonIs(EReason::TargetLost));
	F.Context.Incoming.bSupportedTarget = false;
	F.Send(5, EKind::Interact);
	TestTrue(TEXT("Unsupported target distinguished"), F.Waiting(2) && F.ReasonIs(EReason::UnsupportedTarget));
	F.Send(5, EKind::Interact);
	TestTrue(TEXT("Replay has no effect"), F.Waiting(2) && F.ReasonIs(EReason::Duplicate));
	F.Signal(ESignal::Expire, 2, 0);
	TestTrue(TEXT("Early timer preserves order"), F.Waiting(2));
	F.Context.NowSeconds = 3.0;
	F.Signal(ESignal::Expire, 2, 0);
	F.Signal(ESignal::Expire, 2, 0);
	TestTrue(TEXT("Deadline settles exactly once"), !F.State.Pending.IsSet() && F.Count(2, EOutcome::Expired) == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyCompletionTest, "BornToEndure.Pet.CommandPolicy.T01d",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyCompletionTest::RunTest(const FString& Parameters)
{
	for (EKind Kind : { EKind::EnemySkill, EKind::SupportSkill, EKind::Interact, EKind::Attack })
	{
		for (ESignal End : { ESignal::Success, ESignal::Failure, ESignal::Cancel })
		{
			FPolicyFixture F;
			F.Send(1, EKind::SetTactic);
			F.Send(2, EKind::SetStop);
			F.Send(3, Kind);
			const bool bEnemySkill = Kind == EKind::EnemySkill;
			TestEqual(TEXT("D02/D06 Guard boundary permission"), F.Last.bBypassBoundary, bEnemySkill || Kind == EKind::Interact);
			TestFalse(TEXT("No autonomous cast during direct action"), F.Last.bAllowAutoSkill);
			F.Signal(End, 3, 1);
			const bool bRestore = bEnemySkill && End == ESignal::Success;
			TestEqual(TEXT("D01/D02/D03/D05/D07 final Stop"), F.State.bStop, !bRestore);
			TestTrue(TEXT("Final anchor and tactic agree"), F.State.GuardLocation.IsSet() == !bRestore &&
				F.State.Tactic == (bRestore ? EPetTactic::Follow : EPetTactic::Guard));
		}
	}

	FPolicyFixture Free;
	FPetCommand Tactic = Free.Make(1, EKind::SetTactic);
	Tactic.Tactic = EPetTactic::Free;
	Free.Send(Tactic);
	TestTrue(TEXT("Free permits roaming"), Free.Last.bAllowRoaming);
	Free.Send(2, EKind::SetStop);
	TestTrue(TEXT("D04 Free idles"), !Free.Last.bAllowRoaming && !Free.Last.bMaintainAnchor);

	// 중단 당시 순번 보존 및 이전 실행 세대의 콜백 차단
	for (ESignal End : { ESignal::Success, ESignal::Failure })
	{
		FPolicyFixture F;
		F.Send(100, EKind::Attack);
		F.Send(101, EKind::EnemySkill);
		TestTrue(TEXT("Suspension only revokes execution"), F.Last.Revoke.IsSet() && F.State.Resume.IsSet() && F.Last.Results.Num() == 1);
		F.Signal(End, 101, 2);
		TestTrue(TEXT("D08 original sequence, fresh execution"), F.Running(100) && F.State.Active->ActionGeneration == 3);
		F.Signal(ESignal::Success, 100, 1);
		TestTrue(TEXT("Old execution cannot settle resumed order"), F.Running(100) && F.Last.Results.IsEmpty());
		F.Signal(ESignal::Success, 100, 3);
		TestTrue(TEXT("Single acceptance and terminal result"), F.Count(100, EOutcome::Accepted) == 1 && F.Count(100, EOutcome::Completed) == 1);
	}

	FPolicyFixture Lost;
	Lost.Send(100, EKind::Attack);
	Lost.Send(101, EKind::EnemySkill);
	Lost.Context.Resume.bTargetCurrent = false;
	Lost.Signal(ESignal::Success, 101, 2);
	TestTrue(TEXT("Stale target life terminates suspended order"), !Lost.State.Active.IsSet() && Lost.Count(100, EOutcome::Failed) == 1 &&
		Lost.Last.Results.Last().Reason == EReason::TargetLost);

	// 대기 중 Stop을 해제해도 발령 시점의 스킬 완료 계약을 보존
	FPolicyFixture Deferred;
	Deferred.Send(1, EKind::SetTactic);
	Deferred.Send(2, EKind::SetStop);
	Deferred.Send(3, EKind::SupportSkill);
	Deferred.Signal(ESignal::EnterStage, 3, 1, EStage::Casting);
	Deferred.Send(4, EKind::EnemySkill);
	FPetCommand Allow = Deferred.Make(5, EKind::SetStop);
	Allow.bEnabled = false;
	Deferred.Send(Allow);
	Deferred.Signal(ESignal::Success, 3, 1);
	Deferred.Signal(ESignal::Success, 4, 2);
	TestTrue(TEXT("Deferred skill uses Stop at issue time"), Deferred.State.Tactic == EPetTactic::Follow && !Deferred.State.bStop);

	for (EKind Newer : { EKind::SetTactic, EKind::SetStop, EKind::Reset, EKind::Recall })
	{
		FPolicyFixture F;
		F.Send(1, EKind::SetTactic);
		F.Send(2, EKind::SetStop);
		F.Send(3, EKind::EnemySkill);
		F.Signal(ESignal::EnterStage, 3, 1, EStage::Casting);
		F.Send(4, Newer);
		F.Signal(ESignal::Success, 3, 1);
		TestEqual(TEXT("Newer tactic survives old completion"), F.State.Tactic == EPetTactic::Guard,
			Newer == EKind::SetTactic || Newer == EKind::Recall);
		TestEqual(TEXT("Newer Stop survives old completion"), F.State.bStop, Newer == EKind::SetStop || Newer == EKind::Recall);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyReplacementTest, "BornToEndure.Pet.CommandPolicy.T01e",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyReplacementTest::RunTest(const FString& Parameters)
{
	FPolicyFixture F;
	F.Send(1, EKind::Attack);
	F.Send(2, EKind::Interact);
	F.Send(3, EKind::Attack);
	F.Send(4, EKind::Recall);
	F.Send(5, EKind::Attack);
	F.Send(6, EKind::EnemySkill);
	F.Send(7, EKind::Recall);
	TestTrue(TEXT("Recall replaces skill approach"), F.Running(7) && F.Count(6, EOutcome::Superseded) == 1);
	F.Send(9, EKind::Interact);
	F.Send(8, EKind::Recall);
	TestTrue(TEXT("Late dispatch after reentry ignored"), F.Running(9) && F.ReasonIs(EReason::Stale));
	F.Signal(ESignal::EnterStage, 9, 8, EStage::Interaction);
	F.Signal(ESignal::EnterStage, 9, 8, EStage::CommittedInteraction);
	F.Send(10, EKind::Recall);
	TestTrue(TEXT("Committed interaction defers recall"), F.Waiting(10) && F.Running(9));
	F.Signal(ESignal::Removed, 9, 8);
	F.Signal(ESignal::Success, 9, 8);
	TestTrue(TEXT("Removal invalidates late completion"), F.Count(9, EOutcome::Cancelled) == 1 && F.Count(10, EOutcome::Cancelled) == 1 &&
		!F.Last.Start.IsSet() && F.Last.Results.IsEmpty());
	F.Send(11, EKind::Attack);
	TestTrue(TEXT("Removed receiver refuses orders"), F.ReasonIs(EReason::Gone));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetPolicyMovementTest, "BornToEndure.Pet.CommandPolicy.T01m",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPetPolicyMovementTest::RunTest(const FString& Parameters)
{
	for (EKind Kind : { EKind::Attack, EKind::EnemySkill, EKind::Recall })
	{
		for (bool bNeedsMovement : { false, true })
		{
			FPolicyFixture F;
			F.Context.bPlayerOwnsMovement = true;
			F.Context.Incoming.bNeedsMovement = bNeedsMovement;
			F.Send(1, Kind);
			if (bNeedsMovement || Kind == EKind::Recall)
			{
				TestTrue(TEXT("Player owns movement"), F.ReasonIs(EReason::MovementOwnedByPlayer) && !F.Last.Start.IsSet());
			}
			else
			{
				TestTrue(TEXT("Eligible stationary action"), F.Running(1) && !F.State.Active->bMayApproachTarget);
			}
			TestTrue(TEXT("No autonomous movement"), !F.Last.bMaintainAnchor && !F.Last.bAllowRoaming);
			F.Signal(ESignal::Downed, 1, 1);
			F.Send(2, Kind);
			TestTrue(TEXT("Life rejection precedes movement"), F.ReasonIs(EReason::Downed));
		}
	}
	return true;
}

#endif
