/**
 * @file PetStateTreeTasks.h
 * @brief Pet StateTree 실행 키, 공통 조건 및 운영 호환 Idle 태스크 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"
#include "GameplayTagContainer.h"
#include "StateTreeConditionBase.h"
#include "StateTreeTaskBase.h"
#include "PetStateTreeTasks.generated.h"

class AActor;

/** Pet StateTree Leaf 선택용 행동 식별자입니다. */
UENUM(BlueprintType)
enum class EPetAIAction : uint8
{
	Idle = 0,
	ProbeA,
	ProbeB,
	Returning
};

/** 공통 이동 및 접근 요청의 목적 식별자입니다. */
UENUM(BlueprintType)
enum class EPetAIApproachPurpose : uint8
{
	None = 0,
	NormalAttack,
	ActiveSkill,
	Interaction,
	Return,
	Roam
};

/**
 * Controller와 StateTree Leaf가 공유하는 단일 실행 식별 키입니다.
 * 동일 키는 전환 없이 유지하며 키 변경만 재선택·세대 교체를 유발합니다.
 */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FPetAIExecutionKey
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	EPetAIAction Action = EPetAIAction::Idle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	EPetAIApproachPurpose ApproachPurpose = EPetAIApproachPurpose::None;

	uint64 OrderSequence = 0;
	uint64 LifeGeneration = 0;
	uint64 ActionGeneration = 0;
	uint64 DestinationRevision = 0;
	TWeakObjectPtr<AActor> TargetActor;
	uint64 TargetGeneration = 0;

	bool IsValid() const
	{
		return LifeGeneration != 0;
	}

	void Reset()
	{
		Action = EPetAIAction::Idle;
		ApproachPurpose = EPetAIApproachPurpose::None;
		OrderSequence = 0;
		LifeGeneration = 0;
		ActionGeneration = 0;
		DestinationRevision = 0;
		TargetActor.Reset();
		TargetGeneration = 0;
	}

	bool operator==(const FPetAIExecutionKey& Other) const
	{
		return Action == Other.Action
			&& ApproachPurpose == Other.ApproachPurpose
			&& OrderSequence == Other.OrderSequence
			&& LifeGeneration == Other.LifeGeneration
			&& ActionGeneration == Other.ActionGeneration
			&& DestinationRevision == Other.DestinationRevision
			&& TargetActor == Other.TargetActor
			&& TargetGeneration == Other.TargetGeneration;
	}

	bool operator!=(const FPetAIExecutionKey& Other) const
	{
		return !(*this == Other);
	}
};

/** Pet StateTree 재평가 이벤트에 사용하는 기본 GameplayTag를 반환합니다. */
BORNTOENDURE_API FGameplayTag GetPetAIReevaluateEventTag();

/**
 * 이동 요청의 발행·조기 완료·동기 교체·늦은 종료(ExitState)를 단일 소유권으로 추적합니다.
 * Controller와 순수 단위 테스트(Test Double)가 동일한 상태 전이 규칙을 공유합니다.
 */
struct BORNTOENDURE_API FPetMoveRequestTracker
{
	FPetAIExecutionKey Key;
	uint64 PossessGeneration = 0;
	FAIRequestID RequestId = FAIRequestID::InvalidRequest;
	TOptional<bool> bPathSucceeded;
	TMap<uint32, bool> EarlyResults;
	bool bIssuing = false;

	/** 소유 상태를 먼저 비우고, 진행 중이던 요청 ID를 반환합니다. */
	FAIRequestID ResetAndExtractInFlightRequest();

	/** 새 이동 요청 발행 구간을 시작합니다. */
	void BeginIssue(const FPetAIExecutionKey& InKey, uint64 InPossessGeneration);

	/** MoveTo 반환 전후 완료 콜백을 수락하며 요청당 최대 1회만 기록합니다. */
	void RecordCompletion(FAIRequestID InRequestId, bool bSucceeded);

	/**
	 * MoveTo 반환 결과를 확정하고 조기 통지와 합류합니다.
	 * @return 발행 도중 소유권이 교체되지 않고 정상 확정되었는지 여부
	 */
	bool CommitIssuedRequest(const FPetAIExecutionKey& ExpectedKey, uint64 ExpectedGeneration,
		FAIRequestID IssuedRequestId, bool bRequestSuccessful, bool bAlreadyAtGoal);

	/** 발행 실패 등 경로 시작 전 즉시 실패 결과를 기록합니다. */
	void SetImmediateResult(bool bSucceeded);

	bool Matches(const FPetAIExecutionKey& InKey, uint64 InPossessGeneration) const
	{
		return Key == InKey && PossessGeneration == InPossessGeneration;
	}

	bool IsInFlight() const
	{
		return Key.IsValid() && !bPathSucceeded.IsSet();
	}

	bool HasResult() const
	{
		return bPathSucceeded.IsSet();
	}

	bool GetResultValue() const
	{
		return bPathSucceeded.Get(false);
	}

	FAIRequestID GetRequestId() const
	{
		return RequestId;
	}
};

/** 5개 이동 목적별 도착 판정에 사용하는 순수 입력값입니다. 거리 단위는 cm입니다. */
struct BORNTOENDURE_API FPetArrivalCheckInput
{
	float DistanceXYCm = 0.f;
	float Distance3DCm = 0.f;
	float AttackRangeCm = 0.f;
	float SkillCastRangeCm = 0.f;
	float InteractionRangeCm = 0.f;
	float ArrivalRadiusCm = 0.f;
	float RoamAcceptanceRadiusCm = 0.f;
	bool bHasLineOfSight = false;
	bool bSkillSightValid = false;
	bool bSkillReady = false;
	bool bInteractionEligible = false;
	bool bHasCompletePath = false;
	bool bWithinGuardBoundary = true;
};

/** 이동 목적별 실제 도착 완료 조건을 평가합니다. */
BORNTOENDURE_API bool EvaluatePetApproachArrival(EPetAIApproachPurpose Purpose, const FPetArrivalCheckInput& Input);

/** Guard 전술에서 외부→내부 복귀 경로와 일반 전투 내부 경계 제한을 구분해 평가합니다. */
BORNTOENDURE_API bool EvaluatePetGuardBoundary(EPetAIApproachPurpose Purpose, bool bCurrentlyInsideGuard, bool bDestinationInsideGuard);

USTRUCT()
struct BORNTOENDURE_API FPetSTCondition_PetAliveInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/**
 * Parent 상태용 읽기 전용 생존·준비·Owner 검증 조건입니다.
 * 실행 상태를 변경하지 않고 Pet 원본 상태만 조회합니다.
 */
USTRUCT(DisplayName = "Pet Alive And Ready", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTCondition_PetAlive : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPetSTCondition_PetAliveInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT()
struct BORNTOENDURE_API FPetSTCondition_ExecutionKeyChangedInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/**
 * Autonomous 공통 OnEvent 전이에서 목표 실행 키와 현재 활성 실행 키의 차이를 판정합니다.
 * 동일 키면 전이를 차단하여 불필요한 재시작을 막습니다.
 */
USTRUCT(DisplayName = "Pet Execution Key Changed", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTCondition_ExecutionKeyChanged : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPetSTCondition_ExecutionKeyChangedInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT()
struct BORNTOENDURE_API FPetSTCondition_DesiredActionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EPetAIAction RequiredAction = EPetAIAction::Idle;
};

/** Leaf 진입 시 Controller가 확정한 목표 행동과 일치하는지 판정합니다. */
USTRUCT(DisplayName = "Pet Desired Action Matches", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTCondition_DesiredAction : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPetSTCondition_DesiredActionInstanceData;

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;
};

USTRUCT()
struct BORNTOENDURE_API FPetSTTask_IdleInstanceData
{
	GENERATED_BODY()

	FPetAIExecutionKey CommittedKey;
	uint64 CommittedPossessGeneration = 0;
	bool bHasCommittedKey = false;
};

/**
 * 유효 명령이나 경계 변화가 없을 때 현재 위치를 유지하는 기본 Leaf 태스크입니다.
 * 진입 시 자신의 실행 키만 확정하고 이동·공격 호출 없이 대기합니다.
 */
USTRUCT(DisplayName = "Pet Idle", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Idle : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FPetSTTask_IdleInstanceData;

	FPetSTTask_Idle();

	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 런타임 트리에서 대기하며 복귀 진입 조건을 확인합니다. */
USTRUCT(DisplayName = "Pet Idle With Return", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_ReturnAwareIdle : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_ReturnAwareIdle();
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

/** 현재 Controller의 복귀 요청을 자신의 Leaf 키로 실행하고 정리합니다. */
USTRUCT(DisplayName = "Pet Returning", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Returning : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Returning();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
