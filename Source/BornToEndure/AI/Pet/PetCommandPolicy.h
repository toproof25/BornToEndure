/**
 * @file PetCommandPolicy.h
 * @brief Pet 한 마리의 명령 순서, 보호 구간과 행동 권한을 값으로 판정하는 계약입니다.
 */
#pragma once

#include "Data/CombatDamageEvent.h"

enum class EPetCommandKind : uint8 { Attack, EnemySkill, SupportSkill, Interact, Recall, SetTactic, SetStop, SetAutoSkill, Reset };
enum class EPetTactic : uint8 { Follow, Guard, Free };
enum class EPetCommandStage : uint8 { Approach, Attack, Casting, Interaction, CommittedInteraction, Returning };
enum class EPetCommandSignal : uint8 { Submit, EnterStage, Success, Failure, Cancel, Expire, Downed, Removed };
enum class EPetCommandOutcome : uint8 { Accepted, Deferred, Rejected, Completed, Failed, Cancelled, Superseded, Expired };
enum class EPetCommandReason : uint8
{
	None, WrongRecipient, NotReady, Downed, Gone, Duplicate, Stale, InvalidPayload, TargetLost, UnsupportedTarget,
	SkillUnavailable, MovementOwnedByPlayer, Deadline, PathFailed, EffectFailed, Replaced, SettingsChanged,
	UnsupportedExecutor, InvalidTarget
};

/** 대상과 스킬은 발령 당시의 값입니다. ExpiresAtSeconds는 주입된 시계와 같은 단위입니다. */
struct FPetCommand
{
	FGuid PetId;
	uint64 OrderSequence = 0;
	EPetCommandKind Kind = EPetCommandKind::Attack;
	FCombatTargetRef Enemy;
	TWeakObjectPtr<AActor> InteractionTarget;
	uint64 InteractionLifetime = 0;
	FName SkillId;
	EPetTactic Tactic = EPetTactic::Follow;
	TOptional<FVector> GuardLocation;
	bool bEnabled = false;
	TOptional<double> ExpiresAtSeconds;
};

/** 호출자가 각 주문의 스냅샷으로 검사한 값입니다. 검증되지 않은 대상은 기본 거부합니다. */
struct FPetCommandEligibility
{
	bool bTargetSpecified = true;
	bool bTargetCurrent = false;
	bool bSupportedTarget = true;
	bool bSkillAvailable = false;
	bool bNeedsMovement = false;
	bool bTacticAllows = true;
};

struct FPetCommandContext
{
	double NowSeconds = 0.0;
	bool bOwnedInWorld = false;
	bool bReady = false;
	bool bAlive = false;
	bool bPlayerOwnsMovement = false;
	FPetCommandEligibility Incoming;
	FPetCommandEligibility Pending;
	FPetCommandEligibility Resume;
};

struct FPetCommandExecution
{
	FPetCommand Command;
	uint64 ActionGeneration = 0;
	EPetCommandStage Stage = EPetCommandStage::Approach;
	bool bIssuedUnderStop = false;
	bool bMayApproachTarget = false;
};

/** 수신자는 생성 시 PetId와 LifeGeneration을 설정하고 매 판정 후 NextState를 채택합니다. */
struct FPetCommandState
{
	FGuid PetId;
	uint64 LifeGeneration = 0;
	uint64 LastSeenSequence = 0;
	uint64 LastDirectSequence = 0;
	uint64 LastResetSequence = 0;
	uint64 LastTacticSequence = 0;
	uint64 LastStopSequence = 0;
	uint64 LastAutoSkillSequence = 0;
	uint64 LastActionGeneration = 0;
	EPetTactic Tactic = EPetTactic::Follow;
	TOptional<FVector> GuardLocation;
	bool bStop = false;
	bool bAutoSkill = true;
	EPetCommandReason EndReason = EPetCommandReason::None;
	TOptional<FPetCommandExecution> Active;
	TOptional<FPetCommand> Pending;
	bool bPendingIssuedUnderStop = false;
	TOptional<FPetCommand> Resume;
};

/** 실행 통지는 Command의 PetId·OrderSequence와 두 세대로 원래 실행을 식별합니다. */
struct FPetCommandEvent
{
	FPetCommand Command;
	uint64 LifeGeneration = 0;
	uint64 ActionGeneration = 0;
	EPetCommandSignal Signal = EPetCommandSignal::Submit;
	EPetCommandStage Stage = EPetCommandStage::Approach;
	EPetCommandReason Reason = EPetCommandReason::None;
};

struct FPetCommandResult
{
	FGuid PetId;
	uint64 OrderSequence;
	EPetCommandOutcome Outcome;
	EPetCommandReason Reason;
};

/** 명시 실행의 시작·회수 키와 다음 자율 행동 자격을 전달합니다. */
struct FPetCommandDecision
{
	FPetCommandState NextState;
	TArray<FPetCommandResult> Results;
	TOptional<FPetCommandExecution> Start;
	TOptional<FPetCommandExecution> Revoke;
	bool bAllowAutonomousCombat = false;
	bool bAllowAutoSkill = false;
	bool bAllowRoaming = false;
	bool bMaintainAnchor = false;
	bool bBypassBoundary = false;
};

/** 사건 한 건을 순수 판정합니다. 호출자는 결과 통지 전에 NextState부터 확정해야 합니다. */
BORNTOENDURE_API FPetCommandDecision ReducePetCommand(const FPetCommandState& CurrentState,
	const FPetCommandEvent& Event, const FPetCommandContext& Context);
