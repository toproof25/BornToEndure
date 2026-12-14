/**
 * @file PetCompanionAIController.h
 * @brief Pet의 준비 상태와 실행기(BT/StateTree) 단일 Brain 수명 및 실행 키를 관리합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "GameplayTagContainer.h"
#include "AI/Pet/PetCommandPolicy.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "Component/PetCombatComponent.h"
#include "Interface/PetInteractable.h"
#include "PetCompanionAIController.generated.h"

class ABaseEnemyCharacter;
class APawn;
class APetCompanionCharacter;
class UBehaviorTree;
class UPetActiveSkillDataAsset;
class UPetCombatComponent;
class UStateTree;
class UStateTreeAIComponent;
struct FPetActiveSkillCastResult;

UCLASS()
class BORNTOENDURE_API APetCompanionAIController : public AAIController
{
	GENERATED_BODY()
	

public:
	APetCompanionAIController();

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

public:
	/** Downed 상태에서 이동 요청·Focus·활성 Brain(BT/ST)을 중단합니다. */
	void StopForDowned();

	/**
	 * @brief 따라다닐 Player Pawn을 설정하는 함수
	 * @param NewOwnerPawn 새로 설정할 Player Pawn
	 */
	void SetPlayerTarget(APawn* NewOwnerPawn);

	/**
	 * @brief Behavior Tree Asset을 설정 함수
	 * @param NewBehaviorTree 설정할 Behavior Tree Asset
	 * @note StateTree 실행기를 사용하는 Pet에서는 BT 동시 실행을 방지하기 위해 거부합니다.
	 */
	void SetAndRunBehaviorTree(UBehaviorTree* NewBehaviorTree);

	/**
	 * 준비된 Pet의 선택된 AI 실행기(BT 또는 StateTree) 시작을 보장합니다.
	 * 초기 HP 0인 준비된 Pet은 등록을 유지하도록 true를 반환하고 AI를 정지합니다.
	 */
	bool TryStartPetAI();

	/** 정책 상태 변경을 반영하여 목표 실행 키를 갱신하고 필요 시 StateTree 재평가를 요청합니다. */
	void NotifyCommandStateChanged();

	/**
	 * 목표 실행 키를 설정하고 StateTree 재평가 이벤트를 발송합니다.
	 * @param NewKey 다음 실행 의도를 식별하는 실행 키
	 * @param ExpectedPossessGeneration 0이 아니면 현재 소유 세대와 일치할 때만 적용합니다.
	 * @return 목표 키가 유효하게 반영되었는지 여부
	 */
	bool SetDesiredExecutionKey(const FPetAIExecutionKey& NewKey, uint64 ExpectedPossessGeneration = 0);

	/**
	 * 실행 중인 StateTree에 재평가 이벤트를 전달합니다.
	 * @param EventTag 전달할 StateTree 이벤트 태그
	 * @param ExpectedPossessGeneration 0이 아니면 현재 소유 세대와 일치할 때만 전달합니다.
	 * @return 이벤트가 실제 실행 중인 StateTree로 전달되었는지 여부
	 */
	bool RequestStateTreeReevaluation(FGameplayTag EventTag, uint64 ExpectedPossessGeneration = 0);

	uint64 GetPossessGeneration() const { return PossessGeneration; }
	const FPetAIExecutionKey& GetDesiredExecutionKey() const { return DesiredExecutionKey; }
	const FPetAIExecutionKey& GetActiveExecutionKey() const { return ActiveExecutionKey; }
	UStateTreeAIComponent* GetStateTreeAIComponent() const { return StateTreeAIComp.Get(); }

	/** Leaf 진입 시 소유 세대를 확인한 뒤 활성 실행 키를 확정합니다. */
	bool CommitActiveExecutionKey(const FPetAIExecutionKey& Key, uint64 ExpectedPossessGeneration);

	/** Leaf 종료 시 자신이 확정했던 키와 소유 세대가 일치할 때만 활성 실행 키를 해제합니다. */
	void ClearActiveExecutionKey(const FPetAIExecutionKey& Key, uint64 ExpectedPossessGeneration);

	/** 현재 Pet Nav agent로 투영하며 부분 경로를 제외한 도달점을 반환합니다. */
	bool ResolveReachablePoint(const FVector& Candidate, FVector& OutLocation) const;

	/**
	 * 현재 Pet 위치에서 설정된 탐색 반경·최소 이동 거리·질의 상한 내의 배회 후보를 탐색합니다.
	 * @param OutLocation 완전 경로가 확인된 배회 후보 위치
	 * @param OutAttemptsUsed 실제 수행한 Nav 질의 횟수(최대 MaxRoamAttempts)
	 * @return 유효한 도달 가능 후보 발견 여부
	 */
	bool FindBoundedRoamPoint(FVector& OutLocation, int32& OutAttemptsUsed) const;

	/** 공통 Runtime 트리의 Leaf에서 복귀·전투·배회 자율 의도를 제한된 주기로 평가합니다. */
	void EvaluateAutonomousBehavior();

	/** 하위 호환용 진입점으로 EvaluateAutonomousBehavior()에 위임합니다. */
	void EvaluateReturn();

	/** 자신이 소유한 복귀 키의 요청만 발행하고, 도착 또는 실패를 한 번 처리합니다. */
	bool StartReturn(const FPetAIExecutionKey& Key, uint64 Generation);
	EStateTreeRunStatus UpdateReturn(const FPetAIExecutionKey& Key, uint64 Generation);
	void StopReturn(const FPetAIExecutionKey& Key, uint64 Generation);

	/** 일반 공격 접근 이동을 발행·갱신·취소합니다. */
	bool StartApproach(const FPetAIExecutionKey& Key, uint64 Generation);
	EStateTreeRunStatus UpdateApproach(const FPetAIExecutionKey& Key, uint64 Generation);
	void StopApproach(const FPetAIExecutionKey& Key, uint64 Generation);

	/** 고정 세대 대상의 일반 공격 발사 권한을 부여·유지·회수합니다. */
	bool StartNormalAttack(const FPetAIExecutionKey& Key, uint64 Generation, uint64& OutAuthorityToken);
	EStateTreeRunStatus UpdateNormalAttack(const FPetAIExecutionKey& Key, uint64 Generation, uint64 AuthorityToken);
	void StopNormalAttack(const FPetAIExecutionKey& Key, uint64 Generation, uint64 AuthorityToken);

	/** Free 전술 배회 이동을 발행·갱신·취소합니다. */
	bool StartRoam(const FPetAIExecutionKey& Key, uint64 Generation);
	EStateTreeRunStatus UpdateRoam(const FPetAIExecutionKey& Key, uint64 Generation);
	void StopRoam(const FPetAIExecutionKey& Key, uint64 Generation);

	/** 액티브 스킬 시전 보호 구간을 시작·갱신·정리합니다. */
	bool StartActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);
	EStateTreeRunStatus UpdateActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);
	void StopActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation);

	/** 직접 상호작용 대상의 예약 재검증, 1회 시작, 보호 구간 및 종료를 수행합니다. */
	bool StartInteraction(const FPetAIExecutionKey& Key, uint64 Generation);
	EStateTreeRunStatus UpdateInteraction(const FPetAIExecutionKey& Key, uint64 Generation);
	void StopInteraction(const FPetAIExecutionKey& Key, uint64 Generation);

	/**
	 * Downed·제거·UnPossess 시 Pet 측 상호작용 권한과 콜백만 즉시 회수합니다.
	 * 취소 불가 보호 구간(CommittedInteraction)의 대상 예약은 실제 실행 종료까지 조기 해제하지 않습니다.
	 */
	void RevokePetInteractionAuthority();

	/** 펫 중심 Enemy 객체 채널(ECC_GameTraceChannel3) 적격 후보를 결정적 순서로 탐지합니다. */
	void DetectCombatCandidates(TArray<FCombatTargetRef>& OutCandidates) const;

	/**
	 * 지정 대상에 대한 일반 공격 위치(현재 위치 즉시 공격 또는 Nav+LOS 접근 지점)를 탐색합니다.
	 * @param TargetRef 고정 세대 대상 참조
	 * @param OutLocation 유효한 공격/접근 위치
	 * @param bOutAlreadyInAttackPosition 현재 펫 위치에서 즉시 Attacking 진입 가능 여부
	 * @param bBypassBoundary Follow/Free 직접 공격 등에서 전술 경계 제한을 일시 해제할지 여부
	 * @param OutCandidatesChecked 선택적 진단 출력: 이번 배치에서 검사한 방사형 후보 수
	 * @return 실패 사유(성공 시 None)
	 */
	EPetAttackPointFailureReason FindNormalAttackPosition(const FCombatTargetRef& TargetRef,
		FVector& OutLocation, bool& bOutAlreadyInAttackPosition,
		bool bBypassBoundary = false, int32* OutCandidatesChecked = nullptr) const;

	/**
	 * 지정 스킬의 3D CastRangeCm과 LOS를 기준으로 시전 위치를 탐색합니다.
	 * @param Skill 유효 액티브 스킬 정의
	 * @param TargetRef 고정 세대 적 대상 참조
	 * @param bBypassBoundary Guard+Stop D02 예외처럼 경계 제한을 일시 해제할지 여부
	 * @param OutLocation 유효한 시전/접근 위치
	 * @param bOutAlreadyInCastPosition 현재 위치에서 즉시 시전 가능 여부
	 * @return 실패 사유(성공 시 None)
	 */
	EPetAttackPointFailureReason FindActiveSkillPosition(const UPetActiveSkillDataAsset& Skill,
		const FCombatTargetRef& TargetRef, bool bBypassBoundary,
		FVector& OutLocation, bool& bOutAlreadyInCastPosition) const;

	/** 지정 위치에서 대상 적까지 ECC_WorldStatic 시야선(LOS)이 확보되는지 검사합니다. */
	bool HasLineOfSightToEnemy(const FVector& FromWorldLocation, const AActor& Enemy) const;

	uint64 GetDestinationRevision() const { return DestinationRevision; }
	FAIRequestID GetActiveReturnMoveId() const { return ActiveMove.GetRequestId(); }
	FAIRequestID GetActiveMoveId() const { return ActiveMove.GetRequestId(); }
	const FCombatTargetRef& GetRetainedCombatTarget() const { return RetainedCombatTarget; }
	const FPetFailedTargetBackoffTable& GetFailedTargetBackoff() const { return FailedTargetBackoff; }
	int32 GetLastRoamAttemptsUsed() const { return LastRoamAttemptsUsed; }
	const FVector& GetRoamGoal() const { return RoamGoal; }
	double GetNextRoamRetryAfter() const { return NextRoamRetryAfter; }
	int32 GetLastDirectAttackBatchCount() const { return LastDirectAttackBatchCount; }
	int32 GetTotalDirectAttackBatchCount() const { return TotalDirectAttackBatchesExecuted; }
	EPetAttackPointFailureReason GetLastDirectAttackFailureReason() const { return LastDirectAttackFailureReason; }
	uint64 GetActiveInteractionExecutionId() const { return ActiveInteraction.ExecutionId; }

private:
	struct FActiveSkillCastTracking
	{
		FPetAIExecutionKey Key;
		uint64 PossessGeneration = 0;
		uint64 OrderSequence = 0;
		uint64 LifeGeneration = 0;
		uint64 ActionGeneration = 0;
		FName ExpectedSkillId = NAME_None;
		FCombatTargetRef TargetRef;
		uint32 CastGeneration = 0;
		bool bStartingCast = false;
		bool bCastActive = false;
		bool bFinalized = false;
		bool bLastCastSucceeded = false;
		TOptional<FPetActiveSkillCastResult> PendingResult;

		void Reset()
		{
			*this = FActiveSkillCastTracking();
		}
	};

	struct FDirectAttackOrderState
	{
		uint64 OrderSequence = 0;
		uint64 LifeGeneration = 0;
		uint64 ActionGeneration = 0;
		FCombatTargetRef TargetRef;
		TWeakObjectPtr<ABaseEnemyCharacter> BoundEnemy;
		FDelegateHandle DeathConfirmedHandle;
		bool bGuardConstrained = false;
		bool bSearchBatchExecuted = false;
		bool bResolvedPointValid = false;
		FVector ResolvedAttackLocation = FVector::ZeroVector;
		bool bTargetDeathConfirmed = false;
		int32 BatchCountForOrder = 0;

		bool MatchesOrder(uint64 InOrderSequence, uint64 InLifeGeneration, uint64 InActionGeneration) const
		{
			return OrderSequence != 0
				&& OrderSequence == InOrderSequence
				&& LifeGeneration == InLifeGeneration
				&& ActionGeneration == InActionGeneration;
		}
	};

	struct FActiveInteractionState
	{
		FPetAIExecutionKey Key;
		uint64 PossessGeneration = 0;
		uint64 OrderSequence = 0;
		uint64 LifeGeneration = 0;
		uint64 ActionGeneration = 0;
		TWeakObjectPtr<AActor> TargetActor;
		uint64 LifetimeToken = 0;
		uint64 ReservationId = 0;
		uint64 ExecutionId = 0;
		FVector ApproachLocation = FVector::ZeroVector;
		float InteractionRangeCm = 120.f;
		bool bReserved = false;
		bool bStarting = false;
		bool bStarted = false;
		bool bCancellable = true;
		bool bCommittedProtected = false;
		bool bFinalized = false;
		bool bLastSucceeded = false;
		TOptional<FPetInteractionResult> PendingResult;

		bool MatchesOrder(uint64 InOrderSequence, uint64 InLifeGeneration, uint64 InActionGeneration) const
		{
			return OrderSequence != 0
				&& OrderSequence == InOrderSequence
				&& LifeGeneration == InLifeGeneration
				&& ActionGeneration == InActionGeneration;
		}

		void Reset()
		{
			*this = FActiveInteractionState();
		}
	};

	bool GetReturnAnchor(const APetCompanionCharacter& Pet, FVector& OutAnchor, FVector& OutGoal) const;
	bool GetTacticCombatBoundary(const APetCompanionCharacter& Pet, FVector& OutAnchor, float& OutEffectiveRadius, float& OutReturnRadius) const;
	bool IssueMoveToLocation(const FPetAIExecutionKey& Key, uint64 Generation, const FVector& Destination, float AcceptanceRadius);
	void CancelActiveMove();
	void RevokeAllCombatAuthority();
	void ResetAutonomousRuntimeState();
	void BindCombatDelegates(APetCompanionCharacter* Pet);
	void UnbindCombatDelegates();
	void HandleActiveSkillCastEnded(const FPetActiveSkillCastResult& Result);
	void HandleEffectiveActiveSkillChanged(const UPetActiveSkillDataAsset* NewSkill, uint32 LoadGeneration);
	void FinalizeTrackedSkillCast(const FPetActiveSkillCastResult& Result);
	bool TryBuildAutoSkillKey(APetCompanionCharacter& Pet, const FPetCommandState& State,
		const FCombatTargetRef& CandidateEnemy, bool bCandidateEnemyValid, FPetAIExecutionKey& InOutKey);

	void BindDirectAttackDeathDelegate(ABaseEnemyCharacter* Enemy);
	void UnbindDirectAttackDeathDelegate();
	void ClearDirectAttackOrderState();
	void HandleDirectAttackEnemyDeathConfirmed(ABaseEnemyCharacter* Enemy, uint32 DeathGeneration);
	bool EvaluateDirectAttackOrder(APetCompanionCharacter& Pet, const FPetCommandState& State, double Now, FPetAIExecutionKey& InOutKey);
	bool EvaluateDirectInteractionOrder(APetCompanionCharacter& Pet, const FPetCommandState& State, FPetAIExecutionKey& InOutKey);
	void CancelActiveInteractionIfSuperseded(const FPetCommandState& State);
	void HandleInteractionFinished(uint64 ExpectedPossessGen, uint64 ExpectedOrderSeq, uint64 ExpectedLifeGen,
		uint64 ExpectedActionGen, uint64 ExpectedExecId, uint64 ExpectedToken, const FPetInteractionResult& Result);
	void FinalizeActiveInteraction(const FPetInteractionResult& Result);

	FPetMoveRequestTracker ActiveMove;
	FActiveSkillCastTracking ActiveSkillCastTracking;
	FDirectAttackOrderState DirectAttackState;
	FActiveInteractionState ActiveInteraction;
	int32 LastDirectAttackBatchCount = 0;
	int32 TotalDirectAttackBatchesExecuted = 0;
	EPetAttackPointFailureReason LastDirectAttackFailureReason = EPetAttackPointFailureReason::None;
	TWeakObjectPtr<UPetCombatComponent> BoundCombatComp;
	FDelegateHandle ActiveSkillCastEndedHandle;
	FDelegateHandle EffectiveActiveSkillChangedHandle;
	FCombatTargetRef SuspendedAutonomousCombatTarget;
	FVector ReturnGoal = FVector::ZeroVector;
	FVector ReturnAnchor = FVector::ZeroVector;
	FVector ApproachGoal = FVector::ZeroVector;
	FVector RoamGoal = FVector::ZeroVector;
	FCombatTargetRef RetainedCombatTarget;
	FPetFailedTargetBackoffTable FailedTargetBackoff;
	double NextReturnEvaluation = 0.0;
	double RetryReturnAfter = 0.0;
	double NextDetectionEvaluation = 0.0;
	double NextRoamRetryAfter = 0.0;
	uint64 DestinationRevision = 0;
	uint64 ReturnTacticRevision = 0;
	uint64 NextNormalAttackAuthorityToken = 0;
	uint64 ActiveAttackAuthorityToken = 0;
	int32 RecallFailures = 0;
	int32 LastRoamAttemptsUsed = 0;
	uint64 LastRecallSequence = 0;
	uint64 LastResolvedGuardSequence = 0;
	bool bReturnEnabled = false;
	bool bOutsideReturnBoundary = false;
	bool bHasStaggeredDetection = false;

	bool ValidateStateTreeForPet(const UStateTree* Tree, const APetCompanionCharacter* Pet) const;
	bool EnsureStateTreeComponent();
	void StopActiveBrain(const FString& Reason);
	void ResetStartedState();
	FPetAIExecutionKey BuildDesiredExecutionKeyFromCharacter(const APetCompanionCharacter& Pet) const;

	TWeakObjectPtr<APawn> StartedPawn;

	uint64 PossessGeneration = 0;
	uint64 StartedPossessGeneration = 0;

	FPetAIExecutionKey DesiredExecutionKey;
	FPetAIExecutionKey ActiveExecutionKey;

	UPROPERTY(Transient)
	TObjectPtr<UBehaviorTree> StartedTree;

	UPROPERTY(Transient)
	TObjectPtr<UStateTree> StartedStateTree;

	UPROPERTY(Transient)
	TObjectPtr<UStateTreeAIComponent> StateTreeAIComp;

	/**
	 * @brief AI 행동 트리 Behavior Tree Asset
	 * @note 현재는 DataAsset에서 설정하고, PetCompanionCharacter에서 직접 설정하게 됨
	 */
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;
};
