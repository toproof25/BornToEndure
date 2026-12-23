/**
 * @file PetStateTreeTasks.h
 * @brief Pet StateTree 실행 키, 공통 조건 및 운영 호환 Idle 태스크 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "AITypes.h"
#include "Data/CombatDamageEvent.h"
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
	Returning,
	Approaching,
	Attacking,
	Roaming,
	Casting,
	Interacting
};

/** 일반 공격 지점 탐색의 실패 사유 분류입니다. */
UENUM(BlueprintType)
enum class EPetAttackPointFailureReason : uint8
{
	None = 0,
	ProvenOutside,
	SearchExhausted,
	NavUnavailable,
	Unreachable,
	TargetLost,
	NoLineOfSight
};

/** 자율 행동 우선순위 평가 결과입니다. */
enum class EPetAutonomousChoice : uint8
{
	Idle = 0,
	Return,
	Combat,
	FutureInteraction,
	Roam
};

/** 자율 행동 우선순위 순수 평가 입력입니다. */
struct BORNTOENDURE_API FPetAutonomousPriorityInput
{
	bool bStop = false;
	bool bHasDirectOrder = false;
	bool bNeedsReturn = false;
	bool bHasCombatCandidate = false;
	bool bHasFutureInteractionCandidate = false;
	bool bAllowRoam = false;
	bool bHasRoamCandidate = false;
};

/**
 * 자율 행동 우선순위(Return > Combat > FutureInteraction > Roam > Idle)를 순수 평가합니다.
 * Stop 또는 직접 명령 활성 시 자율 전투·상호작용·배회를 차단합니다.
 */
BORNTOENDURE_API EPetAutonomousChoice EvaluatePetAutonomousPriority(const FPetAutonomousPriorityInput& Input);

/** 실패한 적 대상의 세대별 재탐색 유예 기록입니다. */
struct BORNTOENDURE_API FPetFailedTargetBackoff
{
	TWeakObjectPtr<AActor> TargetActor;
	uint32 ActivationGeneration = 0;
	EPetAttackPointFailureReason Reason = EPetAttackPointFailureReason::None;
	double RetryAfterSeconds = 0.0;
	FVector RecordedAnchor = FVector::ZeroVector;
	float RecordedAttackRange = 0.f;
	FVector RecordedTargetLocation = FVector::ZeroVector;
};

/** (Actor, ActivationGeneration) 키로 실패 대상의 재시도 유예를 관리합니다. */
struct BORNTOENDURE_API FPetFailedTargetBackoffTable
{
	TArray<FPetFailedTargetBackoff> Entries;

	/** 실패 사유와 재시도 조건 스냅샷을 기록합니다. TargetLost는 기존 항목을 즉시 제거합니다. */
	void RecordFailure(const FCombatTargetRef& TargetRef, EPetAttackPointFailureReason Reason,
		double NowSeconds, float RetrySeconds, const FVector& Anchor, float AttackRange, const FVector& TargetLocation);

	/** 동일 세대 대상이 현재 유예 중인지 판정합니다. 조건 변화·세대 변경·만료 시 false를 반환합니다. */
	bool IsSuppressed(const FCombatTargetRef& TargetRef, double NowSeconds,
		const FVector& CurrentAnchor, float CurrentAttackRange, const FVector& CurrentTargetLocation,
		bool bNavAvailable = true) const;

	/** 파괴되었거나 세대가 바뀐 잔여 항목을 정리합니다. */
	void PruneStaleEntries();

	void Clear() { Entries.Reset(); }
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
	uint64 AuthorityToken = 0;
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

/** 유효 공격 지점으로 접근 이동을 수행하는 Leaf 태스크입니다. */
USTRUCT(DisplayName = "Pet Approaching", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Approaching : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Approaching();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 고정 세대 대상에 대해 단일 일반 공격 발사 권한을 부여·유지·회수하는 Leaf 태스크입니다. */
USTRUCT(DisplayName = "Pet Attacking", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Attacking : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Attacking();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** Free 전술의 도달 가능 배회 이동을 수행하는 Leaf 태스크입니다. */
USTRUCT(DisplayName = "Pet Roaming", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Roaming : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Roaming();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 액티브 스킬 시전 보호 구간을 실행하고 종료를 수렴하는 Leaf 태스크입니다. */
USTRUCT(DisplayName = "Pet Casting", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Casting : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Casting();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};

/** 직접 상호작용 대상의 예약 재검증, 1회 시작, 보호 구간 및 종료를 수행하는 Leaf 태스크입니다. */
USTRUCT(DisplayName = "Pet Interacting", meta = (Category = "Pet|AI"))
struct BORNTOENDURE_API FPetSTTask_Interacting : public FPetSTTask_Idle
{
	GENERATED_BODY()

	FPetSTTask_Interacting();
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
};
