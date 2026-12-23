/**
 * @file StateTreeTransitionProbeTask.h
 * @brief P03 시험 StateTree 전용 Probe 태스크와 인스턴스별 관찰 레지스트리를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "StateTreeTaskBase.h"
#include "StateTreeTransitionProbeTask.generated.h"

class APetCompanionAIController;

/** Controller별 Probe 진입·종료·토큰·완료 결과를 수집하는 시험 전용 관찰 기록입니다. */
struct BORNTOENDUREPETAITESTS_API FPetSTProbeControllerRecord
{
	int32 EnterCount = 0;
	int32 ExitCount = 0;
	int32 TickCount = 0;
	uint64 ActiveTokenId = 0;
	uint64 LastEnteredTokenId = 0;
	uint64 LastExitedTokenId = 0;
	FPetAIExecutionKey LastEnteredKey;
	FPetAIExecutionKey LastExitedKey;
	EPetAIAction LastEnteredAction = EPetAIAction::Idle;
	EStateTreeRunStatus LastCompletionStatus = EStateTreeRunStatus::Unset;
	TOptional<EStateTreeRunStatus> PendingEnterStatus;
	TOptional<EStateTreeRunStatus> PendingTickStatus;
	bool bResetDesiredToIdleOnComplete = true;
};

/**
 * 시험 전용 Probe 태스크의 관찰 기록과 결과 주입을 Controller 단위로 격리 보관합니다.
 * 공유 Task 정의에 가변 런타임 데이터를 남기지 않기 위해 테스트 수명 동안만 사용합니다.
 */
class BORNTOENDUREPETAITESTS_API FPetSTProbeRegistry
{
public:
	static void ResetAll();
	static void ClearController(const APetCompanionAIController* Controller);
	static FPetSTProbeControllerRecord GetRecord(const APetCompanionAIController* Controller);
	static void InjectEnterStatus(const APetCompanionAIController* Controller, EStateTreeRunStatus Status, bool bResetDesiredToIdle = true);
	static void InjectTickStatus(const APetCompanionAIController* Controller, EStateTreeRunStatus Status, bool bResetDesiredToIdle = true);

	static uint64 RecordEnter(const APetCompanionAIController* Controller, EPetAIAction ProbeAction,
		const FPetAIExecutionKey& Key, TOptional<EStateTreeRunStatus>& OutInjectedStatus, bool& OutResetToIdle);
	static bool ConsumeTickInjection(const APetCompanionAIController* Controller,
		EStateTreeRunStatus& OutInjectedStatus, bool& OutResetToIdle);
	static void RecordExit(const APetCompanionAIController* Controller, uint64 TokenId, const FPetAIExecutionKey& Key);

private:
	static TMap<TWeakObjectPtr<const APetCompanionAIController>, FPetSTProbeControllerRecord>& GetRecords();
	static uint64 NextTokenId;
};

/** Pawn별 Probe 실행 토큰과 확정 실행 키를 보관하는 Instance Data입니다. */
USTRUCT()
struct BORNTOENDUREPETAITESTS_API FPetSTProbeTaskInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EPetAIAction ProbeAction = EPetAIAction::ProbeA;

	FPetAIExecutionKey CommittedKey;
	uint64 CommittedPossessGeneration = 0;
	uint64 TokenId = 0;
	bool bHasCommittedKey = false;
};

/**
 * 시험 StateTree(ST_PetTransitionProbe) 전용 전환·동일 Leaf 재선택 검증 태스크입니다.
 * 운영 Runtime DA나 운영 StateTree에서 참조하면 안 됩니다.
 */
USTRUCT(DisplayName = "Pet Transition Probe (Test Only)", meta = (Category = "Pet|AI|Test"))
struct BORNTOENDUREPETAITESTS_API FPetSTTask_TransitionProbe : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPetSTProbeTaskInstanceData;

	FPetSTTask_TransitionProbe();

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
