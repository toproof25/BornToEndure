/**
 * @file PetCompanionAIController.cpp
 * @brief Pet의 선택된 실행기(BT/StateTree)를 단일 Brain으로 구동하고 수명·실행 키를 관리합니다.
 */
#include "Character/Pet/PetCompanionAIController.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "CollisionQueryParams.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Components/CapsuleComponent.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Components/StateTreeAIComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "StateTree.h"
#include <atomic>

namespace
{
	std::atomic<uint64> GNextPetInteractionExecutionId{ 0 };
}

APetCompanionAIController::APetCompanionAIController()
{
	PrimaryActorTick.bCanEverTick = false;
	bStartAILogicOnPossess = false;
}

void APetCompanionAIController::OnPossess(APawn* InPawn)
{
	// 이전 소유 세대의 잔여 실행 상태 정리
	StopActiveBrain(TEXT("P03PrePossess"));
	ResetStartedState();
	++PossessGeneration;

	Super::OnPossess(InPawn);

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][OnPossess] 소유 Pet=%s 세대=%llu 초기BT=%s"),
		*GetNameSafe(InPawn), PossessGeneration, *GetNameSafe(BehaviorTreeAsset.Get()));

	if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(InPawn))
	{
		if (Pet->IsPetReady() && Pet->IsPetAlive())
		{
			APawn* ResolvedFollow = const_cast<APawn*>(Pet->GetFollowPawn());
			if (!IsValid(ResolvedFollow))
			{
				ResolvedFollow = Cast<APawn>(Pet->GetOwner());
			}
			Pet->SetFollowOwner(ResolvedFollow);
			return;
		}
	}

	TryStartPetAI();
}

void APetCompanionAIController::SetPlayerTarget(APawn* NewOwnerPawn)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const bool bOwnerValid = IsValid(NewOwnerPawn)
		&& !NewOwnerPawn->IsActorBeingDestroyed()
		&& NewOwnerPawn->GetWorld() == GetWorld();

	// Pet 미준비·Downed·Owner 상실 시 활성 Brain 정지 및 세대 초기화
	if (!Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !bOwnerValid)
	{
		StopActiveBrain(TEXT("P03OwnerNotReady"));
		ResetStartedState();
		++PossessGeneration;

		if (Pet && Pet->GetCombatComponent())
		{
			Pet->GetCombatComponent()->ClearAttackTarget();
		}
		if (Blackboard && Blackboard->GetBlackboardAsset())
		{
			Blackboard->ClearValue(TEXT("OwnerActor"));
		}

		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][SetPlayerTarget] 시작 대기 Pet=%s Owner=%s"),
			*GetNameSafe(Pet), *GetNameSafe(NewOwnerPawn));
		return;
	}

	// StateTree 실행기는 Blackboard OwnerActor 없이 Character 원본을 사용
	if (Pet->UsesStateTreeExecutor())
	{
		TryStartPetAI();
		return;
	}

	// 첫 시작은 요청 Pet DA의 BT를 사용하며 BP CDO의 임시 BT를 사용하지 않음
	UBehaviorTree* Tree = StartedTree ? BehaviorTreeAsset.Get() : Pet->GetBehaviorTree();
	UBlackboardComponent* PreparedBlackboard = Blackboard.Get();
	if (!Tree || !Tree->BlackboardAsset || !UseBlackboard(Tree->BlackboardAsset, PreparedBlackboard)
		|| !PreparedBlackboard || PreparedBlackboard->GetKeyID(TEXT("OwnerActor")) == FBlackboard::InvalidKey)
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionAIController] [P01][SetPlayerTarget] Blackboard 준비 실패 Pet=%s BT=%s"),
			*GetNameSafe(Pet), *GetNameSafe(Tree));
		return;
	}

	BehaviorTreeAsset = Tree;
	PreparedBlackboard->SetValueAsObject(TEXT("OwnerActor"), NewOwnerPawn);
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][SetPlayerTarget] Owner 반영 Pet=%s GUID=%s 실제Owner=%s"),
		*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), *GetNameSafe(PreparedBlackboard->GetValueAsObject(TEXT("OwnerActor"))));
	TryStartPetAI();
}

bool APetCompanionAIController::TryStartPetAI()
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());

	// 준비된 Downed Pet은 소유 등록을 허용하고 AI는 정지 상태로 유지
	if (Pet && Pet->IsPetReady() && !Pet->IsPetAlive())
	{
		return true;
	}

	if (!Pet || !Pet->IsPetReady())
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] 시작 대기 Pet=%s 사유=Pet 미준비"),
			*GetNameSafe(Pet));
		return false;
	}

	// StateTree 실행기 경로
	if (Pet->UsesStateTreeExecutor())
	{
		const APawn* FollowPawn = Pet->GetFollowPawn();
		if (!IsValid(FollowPawn) || FollowPawn->IsActorBeingDestroyed() || FollowPawn->GetWorld() != GetWorld())
		{
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] 시작 대기 Pet=%s 사유=FollowPawn 무효"),
				*GetNameSafe(Pet));
			return false;
		}

		UStateTree* Tree = Pet->GetStateTree();
		if (!ValidateStateTreeForPet(Tree, Pet))
		{
			UE_LOG(LogTemp, Warning, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] StateTree 검증 실패 Pet=%s ST=%s"),
				*GetNameSafe(Pet), *GetNameSafe(Tree));
			return false;
		}

		// 동일 Pawn·소유 세대·에셋 실행 중이면 중복 재시작 방지
		if (StartedPawn == Pet
			&& StartedPossessGeneration == PossessGeneration
			&& StartedStateTree == Tree
			&& StateTreeAIComp
			&& BrainComponent == StateTreeAIComp
			&& StateTreeAIComp->IsRunning())
		{
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] 기존 StateTree 재사용 Pet=%s GUID=%s ST=%s 재시작=0"),
				*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), *GetNameSafe(Tree));
			return true;
		}

		// 기존 Brain 정리 후 단일 StateTreeAIComponent 연결
		StopActiveBrain(TEXT("P03SwitchToStateTree"));
		if (!EnsureStateTreeComponent())
		{
			UE_LOG(LogTemp, Warning, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] StateTreeAIComponent 준비 실패 Pet=%s"),
				*GetNameSafe(Pet));
			return false;
		}

		ActiveExecutionKey.Reset();
		DesiredExecutionKey = BuildDesiredExecutionKeyFromCharacter(*Pet);
		BindCombatDelegates(Pet);

		StateTreeAIComp->SetStateTree(Tree);
		StateTreeAIComp->StartLogic();

		const bool bStarted = StateTreeAIComp->IsRunning();
		if (bStarted)
		{
			StartedPawn = Pet;
			StartedPossessGeneration = PossessGeneration;
			StartedStateTree = Tree;
			StartedTree = nullptr;
		}

		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][TryStartPetAI] StateTree 시작 결과 Pet=%s GUID=%s ST=%s 세대=%llu 성공=%d"),
			*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), *GetNameSafe(Tree), PossessGeneration, bStarted);
		return bStarted;
	}

	// 기존 BehaviorTree 실행기 경로
	if (!BehaviorTreeAsset || !BehaviorTreeAsset->BlackboardAsset || !Blackboard || !Blackboard->GetBlackboardAsset()
		|| !IsValid(Cast<APawn>(Blackboard->GetValueAsObject(TEXT("OwnerActor")))))
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 시작 대기 Pet=%s 사유=데이터 또는 Owner 미준비"),
			*GetNameSafe(Pet));
		return false;
	}

	if (StartedPawn == Pet && StartedPossessGeneration == PossessGeneration && StartedTree == BehaviorTreeAsset
		&& BrainComponent && BrainComponent != StateTreeAIComp && BrainComponent->IsRunning())
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 기존 실행 재사용 Pet=%s GUID=%s BT=%s 재시작=0"),
			*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), *GetNameSafe(BehaviorTreeAsset.Get()));
		return true;
	}

	// StateTree 컴포넌트가 살아 있으면 정지 후 BT 단일 실행 보장
	if (StateTreeAIComp && StateTreeAIComp->IsRunning())
	{
		StateTreeAIComp->StopLogic(TEXT("P03SwitchToBehaviorTree"));
		StartedStateTree = nullptr;
	}

	const bool bStarted = RunBehaviorTree(BehaviorTreeAsset);
	if (bStarted)
	{
		StartedPawn = Pet;
		StartedPossessGeneration = PossessGeneration;
		StartedTree = BehaviorTreeAsset;
		StartedStateTree = nullptr;
	}

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 시작 결과 Pet=%s GUID=%s 준비=%d BT=%s 성공=%d"),
		*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), Pet->IsPetReady(), *GetNameSafe(BehaviorTreeAsset.Get()), bStarted);
	return bStarted;
}

void APetCompanionAIController::SetAndRunBehaviorTree(UBehaviorTree* NewBehaviorTree)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (Pet && Pet->UsesStateTreeExecutor())
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionAIController] [P03][SetAndRunBehaviorTree] StateTree Pet에서 BT 실행 거부 Pet=%s BT=%s"),
			*GetNameSafe(Pet), *GetNameSafe(NewBehaviorTree));
		return;
	}

	if (Pet && !Pet->IsPetAlive())
	{
		return;
	}

	if (BehaviorTreeAsset == NewBehaviorTree && StartedTree == NewBehaviorTree)
	{
		TryStartPetAI();
		return;
	}

	StopActiveBrain(TEXT("P01TreeChanged"));
	StartedTree = nullptr;
	StartedStateTree = nullptr;
	StartedPawn.Reset();
	StartedPossessGeneration = 0;
	BehaviorTreeAsset = NewBehaviorTree;

	if (!Pet || !Pet->IsPetReady())
	{
		// 명시적으로 예약한 BT는 준비 이후에도 유지
		StartedTree = NewBehaviorTree;
		TryStartPetAI();
		return;
	}

	UBlackboardComponent* PreparedBlackboard = Blackboard.Get();
	AActor* OwnerActor = Blackboard && Blackboard->GetBlackboardAsset() ? Cast<AActor>(Blackboard->GetValueAsObject(TEXT("OwnerActor"))) : nullptr;
	if (NewBehaviorTree && NewBehaviorTree->BlackboardAsset
		&& UseBlackboard(NewBehaviorTree->BlackboardAsset, PreparedBlackboard) && PreparedBlackboard
		&& PreparedBlackboard->GetKeyID(TEXT("OwnerActor")) != FBlackboard::InvalidKey)
	{
		PreparedBlackboard->SetValueAsObject(TEXT("OwnerActor"), OwnerActor);
	}

	TryStartPetAI();
}

void APetCompanionAIController::OnUnPossess()
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const FString PetName = GetNameSafe(Pet);

	// Pawn Context 해제 전에 전투·이동·Brain을 순서대로 정리
	RevokePetInteractionAuthority();
	ClearDirectAttackOrderState();
	UnbindCombatDelegates();
	ActiveSkillCastTracking.Reset();
	RevokeAllCombatAuthority();
	CancelActiveMove();
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	StopActiveBrain(TEXT("P03UnPossess"));

	if (Blackboard && Blackboard->GetBlackboardAsset())
	{
		Blackboard->ClearValue(TEXT("OwnerActor"));
		Blackboard->ClearValue(TEXT("TargetEnemy"));
	}

	ResetStartedState();
	++PossessGeneration;

	Super::OnUnPossess();
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P03][OnUnPossess] AI 종료 Pet=%s 다음세대=%llu"),
		*PetName, PossessGeneration);
}

void APetCompanionAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// 월드 종료 시 비동기 세대 무효화 및 Brain 정지
	RevokePetInteractionAuthority();
	ClearDirectAttackOrderState();
	UnbindCombatDelegates();
	ActiveSkillCastTracking.Reset();
	RevokeAllCombatAuthority();
	CancelActiveMove();
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	StopActiveBrain(TEXT("P03EndPlay"));
	ResetStartedState();
	++PossessGeneration;

	Super::EndPlay(EndPlayReason);
}

void APetCompanionAIController::StopForDowned()
{
	// 경로 추종 및 활성 Brain 중단
	RevokePetInteractionAuthority();
	ClearDirectAttackOrderState();
	UnbindCombatDelegates();
	ActiveSkillCastTracking.Reset();
	RevokeAllCombatAuthority();
	CancelActiveMove();
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	StopActiveBrain(TEXT("P04Downed"));

	if (Blackboard && Blackboard->GetBlackboardAsset())
	{
		Blackboard->ClearValue(TEXT("TargetEnemy"));
	}

	ResetStartedState();
	++PossessGeneration;
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P04][StopForDowned] AI 정지 Pet=%s 다음세대=%llu"),
		*GetNameSafe(GetPawn()), PossessGeneration);
}

void APetCompanionAIController::NotifyCommandStateChanged()
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->UsesStateTreeExecutor() || !Pet->IsPetReady() || !Pet->IsPetAlive())
	{
		return;
	}

	const FPetCommandState& State = Pet->GetCommandState();
	const bool bInteractionProtected = (ActiveInteraction.bStarted && ActiveInteraction.bCommittedProtected && !ActiveInteraction.bFinalized)
		|| (State.Active.IsSet() && State.Active->Stage == EPetCommandStage::CommittedInteraction);
	if (!bInteractionProtected)
	{
		CancelActiveInteractionIfSuperseded(State);
	}
	if (!State.Active.IsSet()
		|| State.Active->Command.Kind != EPetCommandKind::Attack
		|| !DirectAttackState.MatchesOrder(State.Active->Command.OrderSequence, State.LifeGeneration, State.Active->ActionGeneration))
	{
		ClearDirectAttackOrderState();
	}

	const bool bActiveSkillOrder = State.Active.IsSet()
		&& (State.Active->Command.Kind == EPetCommandKind::EnemySkill
			|| State.Active->Command.Kind == EPetCommandKind::SupportSkill);
	if (bActiveSkillOrder && !State.bStop && RetainedCombatTarget.IsCurrent()
		&& !SuspendedAutonomousCombatTarget.IsCurrent())
	{
		// 수동 스킬로 일시 중단된 자율 일반 공격 대상을 D08 복귀 후보로 보존
		SuspendedAutonomousCombatTarget = RetainedCombatTarget;
	}
	else if (State.bStop || (State.Active.IsSet() && !bActiveSkillOrder))
	{
		SuspendedAutonomousCombatTarget = FCombatTargetRef();
	}

	const bool bSameActiveDirectAttack = State.Active.IsSet()
		&& State.Active->Command.Kind == EPetCommandKind::Attack
		&& ActiveExecutionKey.Action == EPetAIAction::Attacking
		&& ActiveExecutionKey.OrderSequence == State.Active->Command.OrderSequence
		&& ActiveExecutionKey.ActionGeneration == State.Active->ActionGeneration;
	if ((State.bStop || State.Active.IsSet()) && !bSameActiveDirectAttack)
	{
		RevokeAllCombatAuthority();
		RetainedCombatTarget = FCombatTargetRef();
	}

	if (bInteractionProtected)
	{
		return;
	}

	if (bReturnEnabled)
	{
		NextReturnEvaluation = 0.0;
		RetryReturnAfter = 0.0;
		NextDetectionEvaluation = 0.0;
		NextRoamRetryAfter = 0.0;
		EvaluateAutonomousBehavior();
		return;
	}

	const FPetAIExecutionKey NextKey = BuildDesiredExecutionKeyFromCharacter(*Pet);
	if (NextKey != DesiredExecutionKey)
	{
		SetDesiredExecutionKey(NextKey, PossessGeneration);
	}
}

bool APetCompanionAIController::SetDesiredExecutionKey(const FPetAIExecutionKey& NewKey, uint64 ExpectedPossessGeneration)
{
	// 이전 소유 세대의 지연 갱신 차단
	if (ExpectedPossessGeneration != 0 && ExpectedPossessGeneration != PossessGeneration)
	{
		return false;
	}

	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->UsesStateTreeExecutor() || !Pet->IsPetReady() || !Pet->IsPetAlive())
	{
		return false;
	}

	DesiredExecutionKey = NewKey;
	if (DesiredExecutionKey.LifeGeneration == 0)
	{
		DesiredExecutionKey.LifeGeneration = Pet->GetCommandState().LifeGeneration;
	}

	if (StateTreeAIComp && BrainComponent == StateTreeAIComp && StateTreeAIComp->IsRunning())
	{
		return RequestStateTreeReevaluation(GetPetAIReevaluateEventTag(), PossessGeneration);
	}

	return true;
}

bool APetCompanionAIController::RequestStateTreeReevaluation(FGameplayTag EventTag, uint64 ExpectedPossessGeneration)
{
	// 소유 세대 및 실행 상태 검증
	if (ExpectedPossessGeneration != 0 && ExpectedPossessGeneration != PossessGeneration)
	{
		return false;
	}

	if (!EventTag.IsValid() || !StateTreeAIComp || BrainComponent != StateTreeAIComp || !StateTreeAIComp->IsRunning())
	{
		return false;
	}

	StateTreeAIComp->SendStateTreeEvent(EventTag);
	return true;
}

bool APetCompanionAIController::CommitActiveExecutionKey(const FPetAIExecutionKey& Key, uint64 ExpectedPossessGeneration)
{
	if (ExpectedPossessGeneration != PossessGeneration)
	{
		return false;
	}

	ActiveExecutionKey = Key;
	return true;
}

void APetCompanionAIController::ClearActiveExecutionKey(const FPetAIExecutionKey& Key, uint64 ExpectedPossessGeneration)
{
	if (ExpectedPossessGeneration == PossessGeneration && ActiveExecutionKey == Key)
	{
		ActiveExecutionKey.Reset();
	}
}

bool APetCompanionAIController::ValidateStateTreeForPet(const UStateTree* Tree, const APetCompanionCharacter* Pet) const
{
	if (!IsValid(Tree) || !IsValid(Pet) || !Tree->IsReadyToRun())
	{
		return false;
	}

	const UStateTreeAIComponentSchema* AISchema = Cast<UStateTreeAIComponentSchema>(Tree->GetSchema());
	if (!AISchema)
	{
		return false;
	}

	const UClass* ContextActorClass = AISchema->GetContextActorClass();
	if (ContextActorClass && !Pet->IsA(ContextActorClass))
	{
		return false;
	}

	return true;
}

bool APetCompanionAIController::EnsureStateTreeComponent()
{
	// 기존 BT 컴포넌트가 BrainComponent로 연결돼 있으면 먼저 정지
	if (UBehaviorTreeComponent* ExistingBT = Cast<UBehaviorTreeComponent>(BrainComponent))
	{
		ExistingBT->StopTree(EBTStopMode::Forced);
	}

	if (!IsValid(StateTreeAIComp))
	{
		StateTreeAIComp = NewObject<UStateTreeAIComponent>(this, TEXT("PetStateTreeAIComponent"));
		if (!IsValid(StateTreeAIComp))
		{
			return false;
		}

		// BeginPlay·Initialize 자동 시작 차단 후 등록
		StateTreeAIComp->SetStartLogicAutomatically(false);
		AddInstanceComponent(StateTreeAIComp);
		StateTreeAIComp->RegisterComponent();
	}

	BrainComponent = StateTreeAIComp;
	return StateTreeAIComp->GetAIOwner() == this;
}

void APetCompanionAIController::StopActiveBrain(const FString& Reason)
{
	RevokePetInteractionAuthority();
	ClearDirectAttackOrderState();
	UnbindCombatDelegates();
	ActiveSkillCastTracking.Reset();
	RevokeAllCombatAuthority();
	CancelActiveMove();
	if (UBehaviorTreeComponent* Tree = Cast<UBehaviorTreeComponent>(BrainComponent))
	{
		Tree->StopTree(EBTStopMode::Forced);
	}
	else if (BrainComponent)
	{
		BrainComponent->StopLogic(Reason);
	}

	if (StateTreeAIComp && StateTreeAIComp != BrainComponent && StateTreeAIComp->IsRunning())
	{
		StateTreeAIComp->StopLogic(Reason);
	}
}

void APetCompanionAIController::ResetAutonomousRuntimeState()
{
	ClearDirectAttackOrderState();
	ActiveInteraction.Reset();
	RetainedCombatTarget = FCombatTargetRef();
	SuspendedAutonomousCombatTarget = FCombatTargetRef();
	ActiveSkillCastTracking.Reset();
	FailedTargetBackoff.Clear();
	ApproachGoal = FVector::ZeroVector;
	RoamGoal = FVector::ZeroVector;
	NextDetectionEvaluation = 0.0;
	NextRoamRetryAfter = 0.0;
	ActiveAttackAuthorityToken = 0;
	LastRoamAttemptsUsed = 0;
	LastDirectAttackBatchCount = 0;
	TotalDirectAttackBatchesExecuted = 0;
	LastDirectAttackFailureReason = EPetAttackPointFailureReason::None;
	bHasStaggeredDetection = false;
}

void APetCompanionAIController::ResetStartedState()
{
	bReturnEnabled = false;
	bOutsideReturnBoundary = false;
	NextReturnEvaluation = 0.0;
	RetryReturnAfter = 0.0;
	LastRecallSequence = 0;
	LastResolvedGuardSequence = 0;
	RecallFailures = 0;
	ResetAutonomousRuntimeState();
	StartedPawn.Reset();
	StartedPossessGeneration = 0;
	StartedTree = nullptr;
	StartedStateTree = nullptr;
	DesiredExecutionKey.Reset();
	ActiveExecutionKey.Reset();
}

FPetAIExecutionKey APetCompanionAIController::BuildDesiredExecutionKeyFromCharacter(const APetCompanionCharacter& Pet) const
{
	const FPetCommandState& State = Pet.GetCommandState();
	FPetAIExecutionKey Key;
	Key.Action = EPetAIAction::Idle;
	Key.LifeGeneration = State.LifeGeneration;
	if (State.Active.IsSet())
	{
		Key.OrderSequence = State.Active->Command.OrderSequence;
		Key.ActionGeneration = State.Active->ActionGeneration;
	}

	return Key;
}

bool APetCompanionAIController::ResolveReachablePoint(const FVector& Candidate, FVector& OutLocation) const
{
	const APawn* ControlledPawn = GetPawn();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!ControlledPawn || !Navigation || Candidate.ContainsNaN())
	{
		return false;
	}

	// 현재 Pet의 Nav agent와 쿼리 필터 적용
	const FVector Start = ControlledPawn->GetNavAgentLocation();
	const ANavigationData* NavData = Navigation->GetNavDataForProps(ControlledPawn->GetNavAgentPropertiesRef(), Start);
	FNavLocation Projected;
	if (!NavData || !Navigation->ProjectPointToNavigation(Candidate, Projected, FVector(100., 100., 150.), NavData))
	{
		return false;
	}

	FPathFindingQuery Query(this, *NavData, Start, Projected.Location, NavData->GetDefaultQueryFilter());
	Query.SetAllowPartialPaths(false);
	const FPathFindingResult Path = Navigation->FindPathSync(Query);
	if (!Path.IsSuccessful() || Path.IsPartial())
	{
		return false;
	}

	OutLocation = Projected.Location;
	return true;
}

bool APetCompanionAIController::FindBoundedRoamPoint(FVector& OutLocation, int32& OutAttemptsUsed) const
{
	OutAttemptsUsed = 0;

	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Pet || !Data || !Data->RoamSettings.IsValid() || !Navigation)
	{
		return false;
	}

	const FPetRoamSettings& Settings = Data->RoamSettings;
	const FVector Origin = Pet->GetNavAgentLocation();
	ANavigationData* NavData = Navigation->GetNavDataForProps(Pet->GetNavAgentPropertiesRef(), Origin);
	if (!NavData)
	{
		return false;
	}

	// 설정된 최대 시도 상한 내에서 최소 이동 거리와 완전 경로를 만족하는 첫 후보 반환
	for (int32 Attempt = 0; Attempt < Settings.MaxRoamAttempts; ++Attempt)
	{
		++OutAttemptsUsed;
		FNavLocation RandomPoint;
		if (!Navigation->GetRandomReachablePointInRadius(Origin, Settings.RoamSearchRadius, RandomPoint, NavData))
		{
			continue;
		}

		if (FVector::Dist2D(Origin, RandomPoint.Location) < Settings.MinRoamDistance)
		{
			continue;
		}

		FVector VerifiedLocation;
		if (ResolveReachablePoint(RandomPoint.Location, VerifiedLocation)
			&& FVector::Dist2D(Origin, VerifiedLocation) >= Settings.MinRoamDistance)
		{
			OutLocation = VerifiedLocation;
			return true;
		}
	}

	return false;
}

bool APetCompanionAIController::GetReturnAnchor(const APetCompanionCharacter& Pet, FVector& OutAnchor, FVector& OutGoal) const
{
	const APawn* OwnerPawn = Pet.GetFollowPawn();
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	if (!IsValid(OwnerPawn) || OwnerPawn->IsActorBeingDestroyed() || OwnerPawn->GetWorld() != GetWorld()
		|| !Data || !Data->ReturnSettings.IsValid())
	{
		return false;
	}

	const FPetCommandState& State = Pet.GetCommandState();
	if (State.Active.IsSet())
	{
		if (State.Active->Command.Kind != EPetCommandKind::Recall)
		{
			return false;
		}

		OutGoal = OutAnchor = OwnerPawn->GetNavAgentLocation();
		return true;
	}

	if (State.Tactic == EPetTactic::Guard && State.GuardLocation.IsSet())
	{
		OutGoal = OutAnchor = State.GuardLocation.GetValue();
		return true;
	}
	if (State.Tactic != EPetTactic::Follow)
	{
		return false;
	}

	// 고정 슬롯 번호를 Player 방향 기준 대형에 적용
	OutGoal = OutAnchor = OwnerPawn->GetNavAgentLocation();
	const UPetManagerComponent* Manager = OwnerPawn->FindComponentByClass<UPetManagerComponent>();
	const int32 Slot = Manager ? Manager->FindPetSlot(Pet.GetPetInstanceId()) : 0;
	if (Slot > 0)
	{
		const FRotator Facing(0., OwnerPawn->GetActorRotation().Yaw, 0.);
		OutGoal += Facing.RotateVector(Data->ReturnSettings.FollowOffsets[Slot - 1]);
	}
	return true;
}

bool APetCompanionAIController::GetTacticCombatBoundary(
	const APetCompanionCharacter& Pet, FVector& OutAnchor, float& OutEffectiveRadius, float& OutReturnRadius) const
{
	const FPetCommandState& State = Pet.GetCommandState();
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	if (!Data || !Data->ReturnSettings.IsValid())
	{
		return false;
	}

	const float Tolerance = Data->CombatSettings.IsValid() ? Data->CombatSettings.GuardBoundaryTolerance : 40.f;
	OutReturnRadius = Data->ReturnSettings.ReturnStartRadius;
	OutEffectiveRadius = FMath::Max(0.f, OutReturnRadius - Tolerance);

	if (State.Tactic == EPetTactic::Guard && State.GuardLocation.IsSet())
	{
		OutAnchor = State.GuardLocation.GetValue();
		return true;
	}

	if (State.Tactic == EPetTactic::Follow)
	{
		const APawn* OwnerPawn = Pet.GetFollowPawn();
		if (IsValid(OwnerPawn) && !OwnerPawn->IsActorBeingDestroyed() && OwnerPawn->GetWorld() == GetWorld())
		{
			OutAnchor = OwnerPawn->GetNavAgentLocation();
			return true;
		}
	}

	return false;
}

bool APetCompanionAIController::HasLineOfSightToEnemy(const FVector& FromWorldLocation, const AActor& Enemy) const
{
	const UWorld* World = GetWorld();
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!World || !Pet)
	{
		return false;
	}

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(PetNormalAttackLOS), false, Pet);
	TraceParams.AddIgnoredActor(&Enemy);

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);

	FHitResult Hit;
	const FVector EndLocation = Enemy.GetActorLocation();
	const bool bBlocked = World->LineTraceSingleByObjectType(Hit, FromWorldLocation, EndLocation, ObjectParams, TraceParams);
	return !bBlocked;
}

void APetCompanionAIController::DetectCombatCandidates(TArray<FCombatTargetRef>& OutCandidates) const
{
	OutCandidates.Reset();

	const UWorld* World = GetWorld();
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!World || World->bIsTearingDown || !Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return;
	}

	const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
	const float BaseDetectionRadius = (Data && Data->CombatSettings.IsValid())
		? Data->CombatSettings.DetectionRadius
		: 1000.f;
	const float AttackRange = FMath::Max(0.f, Pet->GetAttackRange());
	const float QueryRadius = FMath::Max(BaseDetectionRadius, AttackRange);
	if (!FMath::IsFinite(QueryRadius) || QueryRadius <= 0.f)
	{
		return;
	}

	// 펫 중심 Enemy 객체 채널(ECC_GameTraceChannel3) 오버랩 질의
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_GameTraceChannel3);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(PetAutonomousEnemyDetection), false, Pet);
	const FVector PetLocation = Pet->GetActorLocation();
	World->OverlapMultiByObjectType(
		Overlaps,
		PetLocation,
		FQuat::Identity,
		ObjectParams,
		FCollisionShape::MakeSphere(QueryRadius),
		QueryParams);

	TSet<AActor*> SeenActors;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* CandidateActor = Overlap.GetActor();
		if (!CandidateActor || SeenActors.Contains(CandidateActor))
		{
			continue;
		}
		SeenActors.Add(CandidateActor);

		const FCombatTargetRef TargetRef = FCombatTargetRef::Capture(CandidateActor);
		if (UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, World) == EPetTargetEligibility::Eligible)
		{
			OutCandidates.Add(TargetRef);
		}
	}

	// 거리 제곱(XY) → PathName 순의 결정적 정렬
	OutCandidates.Sort([PetLocation](const FCombatTargetRef& A, const FCombatTargetRef& B)
	{
		const AActor* ActorA = A.Actor.Get();
		const AActor* ActorB = B.Actor.Get();
		const double DistSqA = ActorA ? FVector::DistSquaredXY(PetLocation, ActorA->GetActorLocation()) : MAX_dbl;
		const double DistSqB = ActorB ? FVector::DistSquaredXY(PetLocation, ActorB->GetActorLocation()) : MAX_dbl;
		if (!FMath::IsNearlyEqual(DistSqA, DistSqB, 1.0))
		{
			return DistSqA < DistSqB;
		}
		return (ActorA ? ActorA->GetPathName() : FString()) < (ActorB ? ActorB->GetPathName() : FString());
	});
}

EPetAttackPointFailureReason APetCompanionAIController::FindNormalAttackPosition(
	const FCombatTargetRef& TargetRef, FVector& OutLocation, bool& bOutAlreadyInAttackPosition,
	bool bBypassBoundary, int32* OutCandidatesChecked) const
{
	OutLocation = FVector::ZeroVector;
	bOutAlreadyInAttackPosition = false;
	if (OutCandidatesChecked)
	{
		*OutCandidatesChecked = 0;
	}

	const UWorld* World = GetWorld();
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!World || !Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	if (UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, World) != EPetTargetEligibility::Eligible)
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	const AActor* Enemy = TargetRef.Actor.Get();
	const float AttackRange = Pet->GetAttackRange();
	if (!Enemy || !FMath::IsFinite(AttackRange) || AttackRange <= 0.f)
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
	const int32 MaxCandidates = (Data && Data->CombatSettings.IsValid())
		? Data->CombatSettings.MaxAttackPointCandidates
		: 8;

	const FVector PetLocation = Pet->GetActorLocation();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	const float CapsuleHalfHeight = Pet->GetCapsuleComponent()
		? Pet->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 60.f;

	// Guard/Follow 전술 경계 확인 및 기하학적 불가(ProvenOutside) 배제
	FVector BoundaryAnchor = FVector::ZeroVector;
	float EffectiveBoundaryRadius = 0.f;
	float ReturnBoundaryRadius = 0.f;
	const bool bHasBoundary = !bBypassBoundary
		&& GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffectiveBoundaryRadius, ReturnBoundaryRadius);
	if (bHasBoundary && FVector::Dist2D(EnemyLocation, BoundaryAnchor) > ReturnBoundaryRadius + AttackRange)
	{
		return EPetAttackPointFailureReason::ProvenOutside;
	}

	// 현재 위치에서 즉시 Attacking 진입 가능 여부 먼저 검사
	const float CurrentDistXY = FVector::Dist2D(PetLocation, EnemyLocation);
	const bool bCurrentWithinEffective = !bHasBoundary
		|| FVector::Dist2D(PetLocation, BoundaryAnchor) <= ReturnBoundaryRadius;
	FPetArrivalCheckInput CurrentArrival;
	CurrentArrival.DistanceXYCm = CurrentDistXY;
	CurrentArrival.AttackRangeCm = AttackRange;
	CurrentArrival.bWithinGuardBoundary = bCurrentWithinEffective;
	CurrentArrival.bHasLineOfSight = (CurrentDistXY <= AttackRange && bCurrentWithinEffective)
		? HasLineOfSightToEnemy(PetLocation, *Enemy)
		: false;
	if (EvaluatePetApproachArrival(EPetAIApproachPurpose::NormalAttack, CurrentArrival))
	{
		OutLocation = PetLocation;
		bOutAlreadyInAttackPosition = true;
		return EPetAttackPointFailureReason::None;
	}

	// NavMesh 가용성 확인
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const ANavigationData* NavData = Navigation
		? Navigation->GetNavDataForProps(Pet->GetNavAgentPropertiesRef(), Pet->GetNavAgentLocation())
		: nullptr;
	if (!Navigation || !NavData)
	{
		return EPetAttackPointFailureReason::NavUnavailable;
	}

	// 경계 제한 시 Guard 교집합 호(Enemy→Anchor)를 중심으로 최대 MaxCandidates개 방사형 후보 검사
	const float SampleRadius = FMath::Clamp(AttackRange * 0.85f, 60.f, FMath::Max(60.f, AttackRange - 20.f));
	FVector BaseDir = bHasBoundary ? (BoundaryAnchor - EnemyLocation) : (PetLocation - EnemyLocation);
	BaseDir.Z = 0.f;
	if (!BaseDir.Normalize())
	{
		BaseDir = (PetLocation - EnemyLocation);
		BaseDir.Z = 0.f;
		if (!BaseDir.Normalize())
		{
			BaseDir = FVector::ForwardVector;
		}
	}

	const float AngleStepDeg = 360.f / static_cast<float>(FMath::Max(1, MaxCandidates));
	bool bSawReachableButNoLOS = false;
	bool bSawBoundaryFiltered = false;
	int32 ReachableChecked = 0;

	for (int32 Index = 0; Index < MaxCandidates; ++Index)
	{
		if (OutCandidatesChecked)
		{
			++(*OutCandidatesChecked);
		}
		const int32 Step = (Index + 1) / 2;
		const float Sign = (Index % 2 == 0) ? 1.f : -1.f;
		const float AngleDeg = (Index == 0) ? 0.f : (Sign * AngleStepDeg * static_cast<float>(Step));
		const FVector Dir = BaseDir.RotateAngleAxis(AngleDeg, FVector::UpVector);
		const FVector Candidate = EnemyLocation + Dir * SampleRadius;

		if (bHasBoundary && FVector::Dist2D(Candidate, BoundaryAnchor) > EffectiveBoundaryRadius)
		{
			bSawBoundaryFiltered = true;
			continue;
		}

		FVector Projected;
		if (!ResolveReachablePoint(Candidate, Projected))
		{
			continue;
		}

		if (FVector::Dist2D(Projected, EnemyLocation) > AttackRange)
		{
			continue;
		}

		if (bHasBoundary && FVector::Dist2D(Projected, BoundaryAnchor) > EffectiveBoundaryRadius)
		{
			bSawBoundaryFiltered = true;
			continue;
		}

		++ReachableChecked;
		const FVector EyePoint = Projected + FVector(0.f, 0.f, CapsuleHalfHeight);
		if (HasLineOfSightToEnemy(EyePoint, *Enemy))
		{
			OutLocation = Projected;
			bOutAlreadyInAttackPosition = false;
			return EPetAttackPointFailureReason::None;
		}

		bSawReachableButNoLOS = true;
	}

	if (bSawReachableButNoLOS)
	{
		return EPetAttackPointFailureReason::NoLineOfSight;
	}
	if (bSawBoundaryFiltered && ReachableChecked == 0)
	{
		return EPetAttackPointFailureReason::SearchExhausted;
	}
	return EPetAttackPointFailureReason::Unreachable;
}

EPetAttackPointFailureReason APetCompanionAIController::FindActiveSkillPosition(
	const UPetActiveSkillDataAsset& Skill, const FCombatTargetRef& TargetRef, bool bBypassBoundary,
	FVector& OutLocation, bool& bOutAlreadyInCastPosition) const
{
	OutLocation = FVector::ZeroVector;
	bOutAlreadyInCastPosition = false;

	const UWorld* World = GetWorld();
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!World || !Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	if (UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, World) != EPetTargetEligibility::Eligible)
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	const AActor* Enemy = TargetRef.Actor.Get();
	const float CastRange = Skill.CastRangeCm;
	if (!Enemy || !FMath::IsFinite(CastRange) || CastRange <= 0.f)
	{
		return EPetAttackPointFailureReason::TargetLost;
	}

	const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
	const int32 MaxCandidates = (Data && Data->CombatSettings.IsValid())
		? Data->CombatSettings.MaxAttackPointCandidates
		: 8;

	const FVector PetLocation = Pet->GetActorLocation();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	const float CapsuleHalfHeight = Pet->GetCapsuleComponent()
		? Pet->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 60.f;

	// D02 예외가 아닐 때만 Guard/Follow 전술 경계를 적용
	FVector BoundaryAnchor = FVector::ZeroVector;
	float EffectiveBoundaryRadius = 0.f;
	float ReturnBoundaryRadius = 0.f;
	const bool bCheckBoundary = !bBypassBoundary
		&& GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffectiveBoundaryRadius, ReturnBoundaryRadius);
	if (bCheckBoundary && FVector::Dist2D(EnemyLocation, BoundaryAnchor) > EffectiveBoundaryRadius + CastRange)
	{
		return EPetAttackPointFailureReason::ProvenOutside;
	}

	// 현재 위치에서 3D 사거리·LOS·경계 만족 시 즉시 시전 가능
	const float CurrentDist3D = FVector::Dist(PetLocation, EnemyLocation);
	const bool bCurrentWithinBoundary = !bCheckBoundary
		|| FVector::Dist2D(PetLocation, BoundaryAnchor) <= ReturnBoundaryRadius;
	FPetArrivalCheckInput CurrentArrival;
	CurrentArrival.Distance3DCm = CurrentDist3D;
	CurrentArrival.SkillCastRangeCm = CastRange;
	CurrentArrival.bWithinGuardBoundary = bCurrentWithinBoundary;
	CurrentArrival.bSkillReady = true;
	CurrentArrival.bSkillSightValid = (CurrentDist3D <= CastRange && bCurrentWithinBoundary)
		? HasLineOfSightToEnemy(PetLocation, *Enemy)
		: false;
	if (EvaluatePetApproachArrival(EPetAIApproachPurpose::ActiveSkill, CurrentArrival))
	{
		OutLocation = PetLocation;
		bOutAlreadyInCastPosition = true;
		return EPetAttackPointFailureReason::None;
	}

	// NavMesh 가용성 확인
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const ANavigationData* NavData = Navigation
		? Navigation->GetNavDataForProps(Pet->GetNavAgentPropertiesRef(), Pet->GetNavAgentLocation())
		: nullptr;
	if (!Navigation || !NavData)
	{
		return EPetAttackPointFailureReason::NavUnavailable;
	}

	// 적 주변 3D 시전 사거리 내 방사형 후보 탐색
	const float SampleRadius = FMath::Clamp(CastRange * 0.85f, 60.f, FMath::Max(60.f, CastRange - 20.f));
	FVector BaseDir = (PetLocation - EnemyLocation);
	BaseDir.Z = 0.f;
	if (!BaseDir.Normalize())
	{
		BaseDir = FVector::ForwardVector;
	}

	const float AngleStepDeg = 360.f / static_cast<float>(FMath::Max(1, MaxCandidates));
	bool bSawReachableButNoLOS = false;
	bool bSawBoundaryFiltered = false;
	int32 ReachableChecked = 0;

	for (int32 Index = 0; Index < MaxCandidates; ++Index)
	{
		const int32 Step = (Index + 1) / 2;
		const float Sign = (Index % 2 == 0) ? 1.f : -1.f;
		const float AngleDeg = (Index == 0) ? 0.f : (Sign * AngleStepDeg * static_cast<float>(Step));
		const FVector Dir = BaseDir.RotateAngleAxis(AngleDeg, FVector::UpVector);
		const FVector Candidate = EnemyLocation + Dir * SampleRadius;

		if (bCheckBoundary && FVector::Dist2D(Candidate, BoundaryAnchor) > EffectiveBoundaryRadius)
		{
			bSawBoundaryFiltered = true;
			continue;
		}

		FVector Projected;
		if (!ResolveReachablePoint(Candidate, Projected))
		{
			continue;
		}

		const FVector StandingLocation = Projected + FVector(0.f, 0.f, CapsuleHalfHeight);
		if (FVector::Dist(StandingLocation, EnemyLocation) > CastRange)
		{
			continue;
		}

		if (bCheckBoundary && FVector::Dist2D(Projected, BoundaryAnchor) > EffectiveBoundaryRadius)
		{
			bSawBoundaryFiltered = true;
			continue;
		}

		++ReachableChecked;
		if (HasLineOfSightToEnemy(StandingLocation, *Enemy))
		{
			OutLocation = Projected;
			bOutAlreadyInCastPosition = false;
			return EPetAttackPointFailureReason::None;
		}

		bSawReachableButNoLOS = true;
	}

	if (bSawReachableButNoLOS)
	{
		return EPetAttackPointFailureReason::NoLineOfSight;
	}
	if (bSawBoundaryFiltered && ReachableChecked == 0)
	{
		return EPetAttackPointFailureReason::SearchExhausted;
	}
	return EPetAttackPointFailureReason::Unreachable;
}

void APetCompanionAIController::EvaluateReturn()
{
	EvaluateAutonomousBehavior();
}

void APetCompanionAIController::EvaluateAutonomousBehavior()
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UWorld* World = GetWorld();
	if (!World || !Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return;
	}

	bReturnEnabled = true;
	BindCombatDelegates(Pet);
	const double Now = World->GetTimeSeconds();
	const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
	const FPetCommandState& State = Pet->GetCommandState();
	UPetCombatComponent* Combat = Pet->GetCombatComponent();

	// 보호 구간(시전·취소 불가 상호작용) 중에는 일반 명령·자율 재평가로 중단하지 않음
	const bool bCastingProtected = (ActiveSkillCastTracking.bCastActive && !ActiveSkillCastTracking.bFinalized)
		|| (State.Active.IsSet() && State.Active->Stage == EPetCommandStage::Casting);
	const bool bInteractionProtected = (ActiveInteraction.bStarted && ActiveInteraction.bCommittedProtected && !ActiveInteraction.bFinalized)
		|| (State.Active.IsSet() && State.Active->Stage == EPetCommandStage::CommittedInteraction);
	if (bCastingProtected || bInteractionProtected)
	{
		return;
	}

	CancelActiveInteractionIfSuperseded(State);
	if (!State.Active.IsSet() || State.Active->Command.Kind != EPetCommandKind::Attack)
	{
		ClearDirectAttackOrderState();
	}

	FPetAIExecutionKey Key = BuildDesiredExecutionKeyFromCharacter(*Pet);

	const bool bRecall = State.Active.IsSet() && State.Active->Command.Kind == EPetCommandKind::Recall;
	const bool bOtherDirectOrder = State.Active.IsSet() && !bRecall;
	if (State.Active.IsSet() && Key.OrderSequence > State.LastTacticSequence)
	{
		// 더 새로운 직접 명령이 Guard 이동을 대체하더라도 기준점은 유지합니다.
		LastResolvedGuardSequence = FMath::Max(LastResolvedGuardSequence, State.LastTacticSequence);
	}
	const uint64 RecallSequence = bRecall ? Key.OrderSequence : 0;
	if (RecallSequence != LastRecallSequence)
	{
		LastRecallSequence = RecallSequence;
		RecallFailures = 0;
		RetryReturnAfter = 0.0;
	}

	// 1. 명시 Recall은 Stop보다 우선하여 복귀 실행
	if (bRecall)
	{
		RetainedCombatTarget = FCombatTargetRef();
		FVector Anchor;
		FVector Goal;
		if (GetReturnAnchor(*Pet, Anchor, Goal))
		{
			const uint64 TacticRevision = FMath::Max(State.LastTacticSequence, State.LastResetSequence);
			const bool bGoalChanged = TacticRevision != ReturnTacticRevision || !Goal.Equals(ReturnGoal, 75.);
			if (Now >= RetryReturnAfter || bGoalChanged)
			{
				Key.Action = EPetAIAction::Returning;
				Key.ApproachPurpose = EPetAIApproachPurpose::Return;
				if (DesiredExecutionKey.Action != EPetAIAction::Returning || bGoalChanged
					|| DesiredExecutionKey.OrderSequence != Key.OrderSequence)
				{
					ReturnGoal = Goal;
					ReturnAnchor = Anchor;
					ReturnTacticRevision = TacticRevision;
					++DestinationRevision;
				}
				Key.DestinationRevision = DestinationRevision;
			}
		}
		else if (Now >= RetryReturnAfter)
		{
			// 유효하지 않은 Anchor에서도 명시 명령은 결과를 수신
			Key.Action = EPetAIAction::Returning;
			Key.ApproachPurpose = EPetAIApproachPurpose::Return;
		}

		if (Key != DesiredExecutionKey)
		{
			RevokeAllCombatAuthority();
			CancelActiveMove();
			SetDesiredExecutionKey(Key, PossessGeneration);
		}
		return;
	}

	// 2. 수동 스킬 및 기타 직접 명령 처리
	if (bOtherDirectOrder)
	{
		bOutsideReturnBoundary = false;
		RetainedCombatTarget = FCombatTargetRef();

		const FPetCommandExecution& ActiveOrder = State.Active.GetValue();
		const EPetCommandKind Kind = ActiveOrder.Command.Kind;
		if (Kind == EPetCommandKind::EnemySkill || Kind == EPetCommandKind::SupportSkill)
		{
			const UPetActiveSkillDataAsset* Skill = Combat ? Combat->GetEffectiveActiveSkill() : nullptr;
			const bool bSkillValid = Skill
				&& !Combat->IsActiveSkillLoading()
				&& !Combat->IsActiveSkillLoadFailed()
				&& Skill->SkillId == ActiveOrder.Command.SkillId
				&& Combat->GetActiveSkillCooldownRemaining() <= 0.f
				&& !Combat->HasActiveTimedEffectForSkill(Skill->SkillId)
				&& Skill->Target != EPetActiveSkillTarget::OwnerPlayer;
			if (!bSkillValid)
			{
				RevokeAllCombatAuthority();
				CancelActiveMove();
				Pet->FinishActiveSkillCommand(
					ActiveOrder.Command.OrderSequence, State.LifeGeneration, ActiveOrder.ActionGeneration,
					EPetCommandSignal::Failure, EPetCommandReason::SkillUnavailable);
				return;
			}

			if (Kind == EPetCommandKind::SupportSkill || Skill->Target == EPetActiveSkillTarget::Self)
			{
				FCombatTargetRef TargetRef = ActiveOrder.Command.Enemy;
				if (!TargetRef.Actor.IsValid() && SuspendedAutonomousCombatTarget.IsCurrent())
				{
					TargetRef = SuspendedAutonomousCombatTarget;
				}
				if (!Combat->IsActiveSkillTargetEligibleIgnoringRange(*Skill, TargetRef))
				{
					RevokeAllCombatAuthority();
					CancelActiveMove();
					Pet->FinishActiveSkillCommand(
						ActiveOrder.Command.OrderSequence, State.LifeGeneration, ActiveOrder.ActionGeneration,
						EPetCommandSignal::Failure, EPetCommandReason::SkillUnavailable);
					return;
				}

				Key.Action = EPetAIAction::Casting;
				Key.ApproachPurpose = EPetAIApproachPurpose::None;
				Key.TargetActor = TargetRef.Actor;
				Key.TargetGeneration = TargetRef.ActivationGeneration;
			}
			else
			{
				const FCombatTargetRef& TargetRef = ActiveOrder.Command.Enemy;
				const bool bBypassBoundary = ActiveOrder.bIssuedUnderStop && State.Tactic == EPetTactic::Guard;
				FVector SkillLocation = FVector::ZeroVector;
				bool bAlreadyInCastPos = false;
				const EPetAttackPointFailureReason PosReason = FindActiveSkillPosition(
					*Skill, TargetRef, bBypassBoundary, SkillLocation, bAlreadyInCastPos);
				if (PosReason != EPetAttackPointFailureReason::None)
				{
					const EPetCommandReason FailReason = (PosReason == EPetAttackPointFailureReason::TargetLost)
						? EPetCommandReason::TargetLost
						: EPetCommandReason::PathFailed;
					RevokeAllCombatAuthority();
					CancelActiveMove();
					Pet->FinishActiveSkillCommand(
						ActiveOrder.Command.OrderSequence, State.LifeGeneration, ActiveOrder.ActionGeneration,
						EPetCommandSignal::Failure, FailReason);
					return;
				}

				Key.TargetActor = TargetRef.Actor;
				Key.TargetGeneration = TargetRef.ActivationGeneration;
				if (bAlreadyInCastPos)
				{
					Key.Action = EPetAIAction::Casting;
					Key.ApproachPurpose = EPetAIApproachPurpose::None;
				}
				else
				{
					Key.Action = EPetAIAction::Approaching;
					Key.ApproachPurpose = EPetAIApproachPurpose::ActiveSkill;
					const bool bSameApproachTarget = DesiredExecutionKey.Action == EPetAIAction::Approaching
						&& DesiredExecutionKey.ApproachPurpose == EPetAIApproachPurpose::ActiveSkill
						&& DesiredExecutionKey.OrderSequence == Key.OrderSequence
						&& DesiredExecutionKey.TargetActor == Key.TargetActor
						&& DesiredExecutionKey.TargetGeneration == Key.TargetGeneration;
					const bool bGoalChanged = !bSameApproachTarget || !SkillLocation.Equals(ApproachGoal, 75.);
					if (bGoalChanged)
					{
						ApproachGoal = SkillLocation;
						++DestinationRevision;
					}
					Key.DestinationRevision = DestinationRevision;
				}
			}
		}

		if (Kind == EPetCommandKind::Attack)
		{
			if (!EvaluateDirectAttackOrder(*Pet, State, Now, Key))
			{
				return;
			}
			if (Key != DesiredExecutionKey)
			{
				if (Key.Action != EPetAIAction::Attacking)
				{
					RevokeAllCombatAuthority();
				}
				CancelActiveMove();
				SetDesiredExecutionKey(Key, PossessGeneration);
			}
			return;
		}

		if (Kind == EPetCommandKind::Interact)
		{
			if (!EvaluateDirectInteractionOrder(*Pet, State, Key))
			{
				return;
			}
			if (ActiveAttackAuthorityToken != 0)
			{
				RevokeAllCombatAuthority();
			}
			if (Key != DesiredExecutionKey)
			{
				CancelActiveMove();
				SetDesiredExecutionKey(Key, PossessGeneration);
			}
			return;
		}

		if (Key != DesiredExecutionKey || ActiveAttackAuthorityToken != 0)
		{
			RevokeAllCombatAuthority();
			CancelActiveMove();
			SetDesiredExecutionKey(Key, PossessGeneration);
		}
		return;
	}

	// 3. 자율 복귀(Follow/Guard) 우선 평가 (Stop 중에도 Anchor 유지 복귀 허용)
	const bool bValidReturnSettings = Data && Data->ReturnSettings.IsValid();
	bool bNeedsReturn = false;
	bool bEnteredAssignedGuard = false;
	FVector Anchor = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	const bool bHasReturnAnchor = GetReturnAnchor(*Pet, Anchor, Goal);
	if (bHasReturnAnchor)
	{
		const FPetReturnSettings& Settings = Data->ReturnSettings;
		const FVector PetLocation = Pet->GetNavAgentLocation();
		const bool bGuard = State.Tactic == EPetTactic::Guard;
		const bool bGuardAssignment = bGuard && State.LastTacticSequence > LastResolvedGuardSequence;
		const double EntryDistanceSq = bGuard
			? FVector::DistSquaredXY(PetLocation, Anchor) : FVector::DistSquared(PetLocation, Anchor);
		const bool bOutsideEntryRadius = EntryDistanceSq > FMath::Square(Settings.ReturnStartRadius);
		bEnteredAssignedGuard = bGuardAssignment && !bOutsideEntryRadius;
		if (bEnteredAssignedGuard)
		{
			// 새 Guard 경계에 들어오는 틱에서 이전 이동을 끝내고 새 전투 후보를 평가합니다.
			LastResolvedGuardSequence = State.LastTacticSequence;
			const uint64 GuardPossession = PossessGeneration;
			const uint64 GuardLife = State.LifeGeneration;
			const uint64 LastCommand = State.LastSeenSequence;
			bOutsideReturnBoundary = false;
			NextDetectionEvaluation = 0.0;
			RetainedCombatTarget = FCombatTargetRef();
			FailedTargetBackoff.Clear();
			if (ActiveMove.Key.Action == EPetAIAction::Returning)
			{
				CancelActiveMove();
			}
			if (PossessGeneration != GuardPossession || GetPawn() != Pet
				|| State.LifeGeneration != GuardLife || State.LastSeenSequence != LastCommand)
			{
				return;
			}
		}
		bOutsideReturnBoundary = bGuardAssignment ? bOutsideEntryRadius
			: (bOutsideReturnBoundary
				? FVector::DistSquared(PetLocation, Anchor) > FMath::Square(Settings.ArrivalRadius)
				: bOutsideEntryRadius);
		const uint64 TacticRevision = FMath::Max(State.LastTacticSequence, State.LastResetSequence);
		const bool bSameTactic = TacticRevision == ReturnTacticRevision;
		const bool bContinueReturn = !bEnteredAssignedGuard && bSameTactic
			&& ActiveMove.IsInFlight() && ActiveMove.Key.Action == EPetAIAction::Returning;
		const bool bGoalChanged = !bSameTactic || !Goal.Equals(ReturnGoal, 75.);

		if (Now >= NextReturnEvaluation || bContinueReturn || bGoalChanged)
		{
			NextReturnEvaluation = Now + (bValidReturnSettings ? Settings.RecheckSeconds : 0.25);
		}

		if ((bOutsideReturnBoundary || bContinueReturn) && (Now >= RetryReturnAfter || bGoalChanged))
		{
			bNeedsReturn = true;
			Key.Action = EPetAIAction::Returning;
			Key.ApproachPurpose = EPetAIApproachPurpose::Return;
			Key.OrderSequence = bGuardAssignment ? State.LastTacticSequence : 0;
			if (DesiredExecutionKey.Action != EPetAIAction::Returning || bGoalChanged
				|| DesiredExecutionKey.OrderSequence != Key.OrderSequence)
			{
				ReturnGoal = Goal;
				ReturnAnchor = Anchor;
				ReturnTacticRevision = TacticRevision;
				++DestinationRevision;
			}
			Key.DestinationRevision = DestinationRevision;
		}
	}
	else
	{
		bOutsideReturnBoundary = false;
	}

	if (bNeedsReturn)
	{
		RetainedCombatTarget = FCombatTargetRef();
		if (Key != DesiredExecutionKey)
		{
			const uint64 ReturnPossession = PossessGeneration;
			const uint64 ReturnLife = State.LifeGeneration;
			const uint64 LastCommand = State.LastSeenSequence;
			RevokeAllCombatAuthority();
			CancelActiveMove();
			if (PossessGeneration == ReturnPossession && GetPawn() == Pet
				&& State.LifeGeneration == ReturnLife && State.LastSeenSequence == LastCommand)
			{
				SetDesiredExecutionKey(Key, ReturnPossession);
			}
		}
		return;
	}

	// Stop 또는 Guard 경계 밖의 경로 재시도 대기에서는 자율 전투를 시작하지 않습니다.
	const bool bWaitingForGuardEntry = bOutsideReturnBoundary && State.Tactic == EPetTactic::Guard
		&& State.LastTacticSequence > LastResolvedGuardSequence;
	if (State.bStop || bWaitingForGuardEntry)
	{
		RetainedCombatTarget = FCombatTargetRef();
		if (Key != DesiredExecutionKey || ActiveAttackAuthorityToken != 0)
		{
			RevokeAllCombatAuthority();
			CancelActiveMove();
			SetDesiredExecutionKey(Key, PossessGeneration);
		}
		return;
	}

	// 4. 자율 일반 전투(Retain 우선 → 실패/무효화 시 1회 후보 재탐색)
	FailedTargetBackoff.PruneStaleEntries();
	const float AttackRange = Pet->GetAttackRange();
	const float DetectionInterval = (Data && Data->CombatSettings.IsValid()) ? Data->CombatSettings.DetectionInterval : 0.25f;
	const float FailedRetrySeconds = (Data && Data->CombatSettings.IsValid()) ? Data->CombatSettings.FailedTargetRetrySeconds : 1.5f;
	const float DetectionRadius = FMath::Max(
		(Data && Data->CombatSettings.IsValid()) ? Data->CombatSettings.DetectionRadius : 1000.f,
		FMath::Max(0.f, AttackRange));

	FVector BoundaryAnchor = Pet->GetActorLocation();
	float EffectiveBoundaryRadius = 0.f;
	float ReturnBoundaryRadius = 0.f;
	GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffectiveBoundaryRadius, ReturnBoundaryRadius);

	bool bRetainedValid = false;
	bool bRetainedInvalidatedThisTick = false;
	FVector SelectedAttackLocation = FVector::ZeroVector;
	bool bAlreadyInAttackPosition = false;

	if (RetainedCombatTarget.Actor.IsValid())
	{
		const EPetTargetEligibility Elig = UPetCombatComponent::EvaluateCombatTargetEligibility(RetainedCombatTarget, World);
		const AActor* RetainedActor = RetainedCombatTarget.Actor.Get();
		const bool bWithinDetection = RetainedActor
			&& FVector::Dist2D(Pet->GetActorLocation(), RetainedActor->GetActorLocation()) <= DetectionRadius;
		if (Elig == EPetTargetEligibility::Eligible && bWithinDetection)
		{
			const EPetAttackPointFailureReason PosReason = FindNormalAttackPosition(
				RetainedCombatTarget, SelectedAttackLocation, bAlreadyInAttackPosition);
			if (PosReason == EPetAttackPointFailureReason::None)
			{
				bRetainedValid = true;
			}
			else
			{
				FailedTargetBackoff.RecordFailure(
					RetainedCombatTarget, PosReason, Now, FailedRetrySeconds,
					BoundaryAnchor, AttackRange, RetainedActor->GetActorLocation());
				RevokeAllCombatAuthority();
				RetainedCombatTarget = FCombatTargetRef();
				bRetainedInvalidatedThisTick = true;
			}
		}
		else
		{
			RevokeAllCombatAuthority();
			RetainedCombatTarget = FCombatTargetRef();
			bRetainedInvalidatedThisTick = true;
		}
	}

	// 슬롯별 위상 분산 주기에 맞춰 새 전투 후보 탐색
	if (!bRetainedValid)
	{
		if (!bHasStaggeredDetection)
		{
			bHasStaggeredDetection = true;
			int32 Slot = 1;
			if (const APawn* OwnerPawn = Pet->GetFollowPawn())
			{
				if (const UPetManagerComponent* Manager = OwnerPawn->FindComponentByClass<UPetManagerComponent>())
				{
					const int32 FoundSlot = Manager->FindPetSlot(Pet->GetPetInstanceId());
					if (FoundSlot >= 1)
					{
						Slot = FoundSlot;
					}
				}
			}
			const double StaggerOffset = static_cast<double>(FMath::Clamp(Slot - 1, 0, 3)) * (static_cast<double>(DetectionInterval) * 0.25);
			NextDetectionEvaluation = Now + StaggerOffset;
		}

		if (bEnteredAssignedGuard || bRetainedInvalidatedThisTick || Now >= NextDetectionEvaluation)
		{
			NextDetectionEvaluation = Now + DetectionInterval;
			TArray<FCombatTargetRef> Candidates;
			DetectCombatCandidates(Candidates);

			const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
			const bool bNavAvailable = Navigation
				&& Navigation->GetNavDataForProps(Pet->GetNavAgentPropertiesRef(), Pet->GetNavAgentLocation()) != nullptr;

			for (const FCombatTargetRef& Candidate : Candidates)
			{
				const AActor* CandidateActor = Candidate.Actor.Get();
				if (!CandidateActor)
				{
					continue;
				}
				if (FailedTargetBackoff.IsSuppressed(
					Candidate, Now, BoundaryAnchor, AttackRange, CandidateActor->GetActorLocation(), bNavAvailable))
				{
					continue;
				}

				FVector CandidatePos = FVector::ZeroVector;
				bool bCandidateInAttackPos = false;
				const EPetAttackPointFailureReason Reason = FindNormalAttackPosition(Candidate, CandidatePos, bCandidateInAttackPos);
				if (Reason == EPetAttackPointFailureReason::None)
				{
					RetainedCombatTarget = Candidate;
					SelectedAttackLocation = CandidatePos;
					bAlreadyInAttackPosition = bCandidateInAttackPos;
					bRetainedValid = true;
					break;
				}

				FailedTargetBackoff.RecordFailure(
					Candidate, Reason, Now, FailedRetrySeconds,
					BoundaryAnchor, AttackRange, CandidateActor->GetActorLocation());
			}
		}
	}

	// 4.5. 자율 자동 스킬(AutoSkill) 평가 (전투 허용·경계 내부·Stop 비활성 상태)
	if (TryBuildAutoSkillKey(*Pet, State, RetainedCombatTarget, bRetainedValid, Key))
	{
		if (bRetainedValid && RetainedCombatTarget.IsCurrent())
		{
			SuspendedAutonomousCombatTarget = RetainedCombatTarget;
		}
		RevokeAllCombatAuthority();
		CancelActiveMove();
		SetDesiredExecutionKey(Key, PossessGeneration);
		return;
	}

	if (bRetainedValid)
	{
		Key.TargetActor = RetainedCombatTarget.Actor;
		Key.TargetGeneration = RetainedCombatTarget.ActivationGeneration;
		if (bAlreadyInAttackPosition)
		{
			Key.Action = EPetAIAction::Attacking;
			Key.ApproachPurpose = EPetAIApproachPurpose::None;
		}
		else
		{
			Key.Action = EPetAIAction::Approaching;
			Key.ApproachPurpose = EPetAIApproachPurpose::NormalAttack;
			const bool bSameApproachTarget = DesiredExecutionKey.Action == EPetAIAction::Approaching
				&& DesiredExecutionKey.TargetActor == Key.TargetActor
				&& DesiredExecutionKey.TargetGeneration == Key.TargetGeneration;
			const bool bApproachGoalChanged = bEnteredAssignedGuard || !bSameApproachTarget
				|| !SelectedAttackLocation.Equals(ApproachGoal, 75.);
			if (bApproachGoalChanged)
			{
				ApproachGoal = SelectedAttackLocation;
				++DestinationRevision;
			}
			Key.DestinationRevision = DestinationRevision;
		}

		if (Key != DesiredExecutionKey)
		{
			if (DesiredExecutionKey.Action == EPetAIAction::Attacking
				&& (bEnteredAssignedGuard || Key.Action != EPetAIAction::Attacking))
			{
				RevokeAllCombatAuthority();
			}
			CancelActiveMove();
			SetDesiredExecutionKey(Key, PossessGeneration);
		}
		return;
	}

	// 5. Free 전술 자율 배회(전투·직접 명령·Stop 부재 시)
	const bool bAllowRoam = (State.Tactic == EPetTactic::Free) && Data && Data->RoamSettings.IsValid();
	if (bAllowRoam)
	{
		if (DesiredExecutionKey.Action == EPetAIAction::Roaming && ActiveMove.IsInFlight() && ActiveMove.Key.Action == EPetAIAction::Roaming)
		{
			// 진행 중인 유효 배회 요청 유지
			return;
		}

		if (Now >= NextRoamRetryAfter)
		{
			FVector CandidateRoam = FVector::ZeroVector;
			int32 AttemptsUsed = 0;
			if (FindBoundedRoamPoint(CandidateRoam, AttemptsUsed))
			{
				LastRoamAttemptsUsed = AttemptsUsed;
				RoamGoal = CandidateRoam;
				++DestinationRevision;
				Key.Action = EPetAIAction::Roaming;
				Key.ApproachPurpose = EPetAIApproachPurpose::Roam;
				Key.DestinationRevision = DestinationRevision;
			}
			else
			{
				LastRoamAttemptsUsed = AttemptsUsed;
				NextRoamRetryAfter = Now + Data->RoamSettings.RoamRetryInterval;
			}
		}
	}

	if (Key != DesiredExecutionKey)
	{
		if (DesiredExecutionKey.Action == EPetAIAction::Attacking)
		{
			RevokeAllCombatAuthority();
		}
		CancelActiveMove();
		SetDesiredExecutionKey(Key, PossessGeneration);
	}
}

bool APetCompanionAIController::IssueMoveToLocation(
	const FPetAIExecutionKey& Key, uint64 Generation, const FVector& Destination, float AcceptanceRadius)
{
	CancelActiveMove();
	ActiveMove.BeginIssue(Key, Generation);

	FAIMoveRequest Request(Destination);
	Request.SetAllowPartialPath(false).SetRequireNavigableEndLocation(true).SetProjectGoalLocation(false);
	Request.SetAcceptanceRadius(AcceptanceRadius).SetReachTestIncludesAgentRadius(false).SetReachTestIncludesGoalRadius(false);
	const FPathFollowingRequestResult Result = MoveTo(Request);
	return ActiveMove.CommitIssuedRequest(
		Key,
		Generation,
		Result.MoveId,
		Result.Code == EPathFollowingRequestResult::RequestSuccessful,
		Result.Code == EPathFollowingRequestResult::AlreadyAtGoal);
}

bool APetCompanionAIController::StartReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	CancelActiveMove();
	ActiveMove.BeginIssue(Key, Generation);
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	FVector Projected;
	FVector Anchor;
	FVector Goal;
	if (!Data || !GetReturnAnchor(*Pet, Anchor, Goal))
	{
		ActiveMove.SetImmediateResult(false);
		return true;
	}

	// 대형 위치를 먼저 사용하고, 투영 뒤 완료 반경을 벗어나면 Anchor로 대체
	const double RadiusSq = FMath::Square(Data->ReturnSettings.ArrivalRadius);
	if ((!ResolveReachablePoint(ReturnGoal, Projected) || FVector::DistSquared(Projected, Anchor) > RadiusSq)
		&& (!ResolveReachablePoint(ReturnAnchor, Projected) || FVector::DistSquared(Projected, Anchor) > RadiusSq))
	{
		ActiveMove.SetImmediateResult(false);
		return true;
	}

	// 반환 전 완료는 임시 보관하고 반환 ID와 일치하는 결과만 채택
	FAIMoveRequest Request(Projected);
	Request.SetAllowPartialPath(false).SetRequireNavigableEndLocation(true).SetProjectGoalLocation(false);
	Request.SetAcceptanceRadius(30.f).SetReachTestIncludesAgentRadius(false).SetReachTestIncludesGoalRadius(false);
	const FPathFollowingRequestResult Result = MoveTo(Request);
	return ActiveMove.CommitIssuedRequest(
		Key,
		Generation,
		Result.MoveId,
		Result.Code == EPathFollowingRequestResult::RequestSuccessful,
		Result.Code == EPathFollowingRequestResult::AlreadyAtGoal);
}

void APetCompanionAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	// 콜백에서는 결과만 보관하고 명령 상태·StateTree는 Leaf에서 확정
	if (ActiveMove.Matches(ActiveExecutionKey, PossessGeneration) && ActiveMove.Key == DesiredExecutionKey)
	{
		ActiveMove.RecordCompletion(RequestID, Result.IsSuccess());
	}

	Super::OnMoveCompleted(RequestID, Result);
}

EStateTreeRunStatus APetCompanionAIController::UpdateReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (!ActiveMove.Matches(Key, Generation) || Generation != PossessGeneration)
	{
		return EStateTreeRunStatus::Running;
	}

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	const FPetCommandState* State = Pet ? &Pet->GetCommandState() : nullptr;
	const bool bAssignedGuard = State && !State->Active.IsSet() && State->Tactic == EPetTactic::Guard
		&& Key.OrderSequence != 0 && Key.OrderSequence == State->LastTacticSequence;
	if (bAssignedGuard && Data && State->GuardLocation.IsSet()
		&& FVector::DistSquaredXY(Pet->GetNavAgentLocation(), State->GuardLocation.GetValue())
			<= FMath::Square(Data->ReturnSettings.ReturnStartRadius))
	{
		// 도착 콜백을 기다리지 않고 반경 진입으로 종결합니다.
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Running;
	}

	// 실제 요청 완료 뒤 현재 Anchor와 거리 재검증
	if (!ActiveMove.HasResult())
	{
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Running;
	}
	FVector Anchor;
	FVector Goal;
	const bool bArrived = ActiveMove.GetResultValue() && Data && GetReturnAnchor(*Pet, Anchor, Goal)
		&& FVector::DistSquared(Pet->GetNavAgentLocation(), Anchor) <= FMath::Square(Data->ReturnSettings.ArrivalRadius);
	ActiveMove = FPetMoveRequestTracker();
	bOutsideReturnBoundary = !bArrived;
	RetryReturnAfter = GetWorld()->GetTimeSeconds() + (Data && Data->ReturnSettings.IsValid() ? Data->ReturnSettings.RetrySeconds : 1.);

	// 명시 Recall은 한정된 재시도 후 원래 주문으로 종결
	if (!bAssignedGuard && Key.OrderSequence != 0 && Pet && (bArrived || ++RecallFailures >= 3))
	{
		Pet->FinishRecall(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration, bArrived);
	}
	NextReturnEvaluation = 0.;
	EvaluateAutonomousBehavior();
	return bArrived ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void APetCompanionAIController::StopReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ActiveMove.Matches(Key, Generation))
	{
		CancelActiveMove();
	}
}

bool APetCompanionAIController::StartApproach(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	FVector Projected;
	if (!ResolveReachablePoint(ApproachGoal, Projected))
	{
		CancelActiveMove();
		ActiveMove.BeginIssue(Key, Generation);
		ActiveMove.SetImmediateResult(false);
		return true;
	}

	float AcceptanceRadius = 35.f;
	if (Key.ApproachPurpose == EPetAIApproachPurpose::Interaction)
	{
		AcceptanceRadius = FMath::Clamp(ActiveInteraction.InteractionRangeCm * 0.45f, 25.f, 55.f);
	}

	return IssueMoveToLocation(Key, Generation, Projected, AcceptanceRadius);
}

EStateTreeRunStatus APetCompanionAIController::UpdateApproach(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (!ActiveMove.Matches(Key, Generation) || Generation != PossessGeneration)
	{
		return EStateTreeRunStatus::Running;
	}

	if (!ActiveMove.HasResult())
	{
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Running;
	}

	const bool bMoveSucceeded = ActiveMove.GetResultValue();
	ActiveMove = FPetMoveRequestTracker();

	if (Key.ApproachPurpose == EPetAIApproachPurpose::ActiveSkill && Key.OrderSequence != 0)
	{
		// 수동 스킬 접근 이동 완료 후 즉시 시전 가능 여부 재평가 또는 경로 실패 종결
		if (!bMoveSucceeded)
		{
			APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
			UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
			const UPetActiveSkillDataAsset* Skill = Combat ? Combat->GetEffectiveActiveSkill() : nullptr;
			bool bAlreadyInCastPos = false;
			FVector DummyLoc;
			if (Pet && Skill && Pet->GetCommandState().Active.IsSet()
				&& Pet->GetCommandState().Active->Command.OrderSequence == Key.OrderSequence)
			{
				const FPetCommandExecution& Order = Pet->GetCommandState().Active.GetValue();
				const bool bBypass = Order.bIssuedUnderStop && Pet->GetCommandState().Tactic == EPetTactic::Guard;
				const EPetAttackPointFailureReason Reason = FindActiveSkillPosition(
					*Skill, Order.Command.Enemy, bBypass, DummyLoc, bAlreadyInCastPos);
				if (Reason != EPetAttackPointFailureReason::None || !bAlreadyInCastPos)
				{
					const EPetCommandReason FailReason = (Reason == EPetAttackPointFailureReason::TargetLost)
						? EPetCommandReason::TargetLost
						: EPetCommandReason::PathFailed;
					Pet->FinishActiveSkillCommand(
						Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
						EPetCommandSignal::Failure, FailReason);
					return EStateTreeRunStatus::Failed;
				}
			}
		}

		EvaluateAutonomousBehavior();
		return bMoveSucceeded ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
	}

	if (Key.ApproachPurpose == EPetAIApproachPurpose::NormalAttack && Key.OrderSequence != 0)
	{
		// 직접 공격 접근 이동 완료/실패 후 현재 위치의 최소 사격 가능성 검증
		if (!bMoveSucceeded)
		{
			APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
			if (Pet && Pet->GetCommandState().Active.IsSet()
				&& Pet->GetCommandState().Active->Command.Kind == EPetCommandKind::Attack
				&& Pet->GetCommandState().Active->Command.OrderSequence == Key.OrderSequence
				&& Pet->GetCommandState().Active->ActionGeneration == Key.ActionGeneration)
			{
				const FPetCommandState& State = Pet->GetCommandState();
				const FCombatTargetRef& TargetRef = State.Active->Command.Enemy;
				const AActor* Enemy = TargetRef.Actor.Get();
				const float AttackRange = Pet->GetAttackRange();
				const bool bBypassBoundary = (State.Tactic != EPetTactic::Guard);
				FVector BoundaryAnchor = Pet->GetActorLocation();
				float EffRad = 0.f;
				float RetRad = 0.f;
				const bool bHasBoundary = !bBypassBoundary && GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffRad, RetRad);
				const bool bInsideBoundary = !bHasBoundary || FVector::Dist2D(Pet->GetActorLocation(), BoundaryAnchor) <= RetRad;
				const bool bCanFireNow = Enemy
					&& UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, GetWorld()) == EPetTargetEligibility::Eligible
					&& bInsideBoundary
					&& FVector::Dist2D(Pet->GetActorLocation(), Enemy->GetActorLocation()) <= AttackRange
					&& HasLineOfSightToEnemy(Pet->GetActorLocation(), *Enemy);
				if (!bCanFireNow)
				{
					const UWorld* World = GetWorld();
					const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
					const float RetrySec = (Data && Data->CombatSettings.IsValid()) ? Data->CombatSettings.FailedTargetRetrySeconds : 1.5f;
					if (Enemy)
					{
						FailedTargetBackoff.RecordFailure(
							TargetRef, EPetAttackPointFailureReason::Unreachable,
							World ? World->GetTimeSeconds() : 0.0, RetrySec,
							BoundaryAnchor, AttackRange, Enemy->GetActorLocation());
					}
					LastDirectAttackFailureReason = EPetAttackPointFailureReason::Unreachable;
					ClearDirectAttackOrderState();
					Pet->FinishDirectCommand(
						Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
						EPetCommandKind::Attack, EPetCommandSignal::Failure, EPetCommandReason::PathFailed);
					return EStateTreeRunStatus::Failed;
				}
			}
		}

		EvaluateAutonomousBehavior();
		return bMoveSucceeded ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
	}

	if (Key.ApproachPurpose == EPetAIApproachPurpose::Interaction && Key.OrderSequence != 0)
	{
		// 직접 상호작용 접근 이동 실패 시 도착 범위·예약 재확인 후 미달이면 예약 해제 및 PathFailed 종결
		if (!bMoveSucceeded)
		{
			APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
			if (Pet && ActiveInteraction.MatchesOrder(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration))
			{
				AActor* TargetActor = ActiveInteraction.TargetActor.Get();
				IPetInteractable* Interactable = Cast<IPetInteractable>(TargetActor);
				FPetInteractionQuery Query;
				const bool bValidTarget = IsValid(TargetActor) && !TargetActor->IsActorBeingDestroyed()
					&& Interactable && Interactable->QueryPetInteraction(Pet, Query)
					&& Query.bEligible && Query.LifetimeToken == ActiveInteraction.LifetimeToken
					&& Interactable->HasValidPetReservation(Pet, ActiveInteraction.ReservationId, ActiveInteraction.LifetimeToken);
				FPetArrivalCheckInput ArrivalInput;
				ArrivalInput.Distance3DCm = bValidTarget ? FVector::Dist(Pet->GetActorLocation(), Query.ApproachLocation) : MAX_flt;
				ArrivalInput.InteractionRangeCm = bValidTarget ? FMath::Max(0.f, Query.InteractionRangeCm) : 0.f;
				ArrivalInput.bInteractionEligible = bValidTarget;
				if (!bValidTarget || !EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, ArrivalInput))
				{
					const uint64 ResId = ActiveInteraction.ReservationId;
					const bool bWasReserved = ActiveInteraction.bReserved;
					ActiveInteraction.Reset();
					if (bWasReserved && Interactable)
					{
						Interactable->ReleasePetReservation(Pet, ResId);
					}
					Pet->FinishDirectCommand(
						Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
						EPetCommandKind::Interact, EPetCommandSignal::Failure,
						bValidTarget ? EPetCommandReason::PathFailed : EPetCommandReason::TargetLost);
					return EStateTreeRunStatus::Failed;
				}
			}
		}

		EvaluateAutonomousBehavior();
		return bMoveSucceeded ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
	}

	// 이동 완료 또는 실패 후 현재 위치 기준 공격 진입/재탐색 평가
	if (!bMoveSucceeded && RetainedCombatTarget.Actor.IsValid())
	{
		const UWorld* World = GetWorld();
		const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
		const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
		const float RetrySec = (Data && Data->CombatSettings.IsValid()) ? Data->CombatSettings.FailedTargetRetrySeconds : 1.5f;
		FVector BoundaryAnchor = Pet ? Pet->GetActorLocation() : FVector::ZeroVector;
		float EffRad = 0.f;
		float RetRad = 0.f;
		if (Pet)
		{
			GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffRad, RetRad);
		}
		FailedTargetBackoff.RecordFailure(
			RetainedCombatTarget,
			EPetAttackPointFailureReason::Unreachable,
			World ? World->GetTimeSeconds() : 0.0,
			RetrySec,
			BoundaryAnchor,
			Pet ? Pet->GetAttackRange() : 0.f,
			RetainedCombatTarget.Actor->GetActorLocation());
		RetainedCombatTarget = FCombatTargetRef();
	}

	EvaluateAutonomousBehavior();
	return bMoveSucceeded ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void APetCompanionAIController::StopApproach(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ActiveMove.Matches(Key, Generation))
	{
		CancelActiveMove();
	}
}

bool APetCompanionAIController::StartNormalAttack(
	const FPetAIExecutionKey& Key, uint64 Generation, uint64& OutAuthorityToken)
{
	OutAuthorityToken = 0;
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (!Pet || !Combat)
	{
		return false;
	}

	FCombatTargetRef ActiveTargetRef;
	if (Key.OrderSequence != 0)
	{
		// 직접 Attack 명령: 추가 탐색 배치 없이 현재 위치의 사거리·LOS·Guard 경계만 검증
		const FPetCommandState& State = Pet->GetCommandState();
		if (!State.Active.IsSet()
			|| State.Active->Command.Kind != EPetCommandKind::Attack
			|| State.Active->Command.OrderSequence != Key.OrderSequence
			|| State.Active->ActionGeneration != Key.ActionGeneration)
		{
			return false;
		}
		ActiveTargetRef = State.Active->Command.Enemy;
		if (!ActiveTargetRef.IsCurrent()
			|| ActiveTargetRef.Actor != Key.TargetActor
			|| ActiveTargetRef.ActivationGeneration != Key.TargetGeneration
			|| UPetCombatComponent::EvaluateCombatTargetEligibility(ActiveTargetRef, GetWorld()) != EPetTargetEligibility::Eligible)
		{
			return false;
		}

		const AActor* Enemy = ActiveTargetRef.Actor.Get();
		const float AttackRange = Pet->GetAttackRange();
		const bool bBypassBoundary = (State.Tactic != EPetTactic::Guard);
		FVector BoundaryAnchor = FVector::ZeroVector;
		float EffRad = 0.f;
		float RetRad = 0.f;
		const bool bHasBoundary = !bBypassBoundary && GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffRad, RetRad);
		const bool bInsideBoundary = !bHasBoundary || FVector::Dist2D(Pet->GetActorLocation(), BoundaryAnchor) <= RetRad;
		FPetArrivalCheckInput CurrentArrival;
		CurrentArrival.DistanceXYCm = FVector::Dist2D(Pet->GetActorLocation(), Enemy->GetActorLocation());
		CurrentArrival.AttackRangeCm = AttackRange;
		CurrentArrival.bWithinGuardBoundary = bInsideBoundary;
		CurrentArrival.bHasLineOfSight = (CurrentArrival.DistanceXYCm <= AttackRange && bInsideBoundary)
			? HasLineOfSightToEnemy(Pet->GetActorLocation(), *Enemy)
			: false;
		if (!EvaluatePetApproachArrival(EPetAIApproachPurpose::NormalAttack, CurrentArrival))
		{
			EvaluateAutonomousBehavior();
			return false;
		}
	}
	else
	{
		if (!RetainedCombatTarget.IsCurrent()
			|| RetainedCombatTarget.Actor != Key.TargetActor
			|| RetainedCombatTarget.ActivationGeneration != Key.TargetGeneration)
		{
			return false;
		}
		ActiveTargetRef = RetainedCombatTarget;

		// 사거리·LOS·경계를 최종 확인한 뒤 단일 발사 권한 토큰 부여
		FVector DummyLocation;
		bool bAlreadyInPosition = false;
		if (FindNormalAttackPosition(ActiveTargetRef, DummyLocation, bAlreadyInPosition) != EPetAttackPointFailureReason::None
			|| !bAlreadyInPosition)
		{
			EvaluateAutonomousBehavior();
			return false;
		}
	}

	const uint64 Token = ++NextNormalAttackAuthorityToken;
	if (!Combat->GrantNormalAttackAuthority(ActiveTargetRef, Token))
	{
		return false;
	}

	ActiveAttackAuthorityToken = Token;
	OutAuthorityToken = Token;
	return true;
}

EStateTreeRunStatus APetCompanionAIController::UpdateNormalAttack(
	const FPetAIExecutionKey& Key, uint64 Generation, uint64 AuthorityToken)
{
	if (Generation != PossessGeneration || AuthorityToken == 0 || AuthorityToken != ActiveAttackAuthorityToken)
	{
		return EStateTreeRunStatus::Failed;
	}

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (!Pet || !Combat)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (Key.OrderSequence != 0)
	{
		const FPetCommandState& State = Pet->GetCommandState();
		const bool bOrderStillActive = State.Active.IsSet()
			&& State.Active->Command.Kind == EPetCommandKind::Attack
			&& State.Active->Command.OrderSequence == Key.OrderSequence
			&& State.Active->ActionGeneration == Key.ActionGeneration;
		if (!bOrderStillActive)
		{
			StopNormalAttack(Key, Generation, AuthorityToken);
			return EStateTreeRunStatus::Succeeded;
		}

		const FCombatTargetRef& TargetRef = State.Active->Command.Enemy;
		const bool bConfirmedDead = DirectAttackState.bTargetDeathConfirmed || TargetRef.WasKilled();
		if (bConfirmedDead || !Combat->HasNormalAttackAuthority()
			|| !TargetRef.IsCurrent() || !Combat->IsValidAttackTargetRef(TargetRef))
		{
			StopNormalAttack(Key, Generation, AuthorityToken);
			EvaluateAutonomousBehavior();
			return bConfirmedDead ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
		}

		EvaluateAutonomousBehavior();
		if (DesiredExecutionKey != Key)
		{
			return EStateTreeRunStatus::Succeeded;
		}
		return EStateTreeRunStatus::Running;
	}

	if (!Combat->HasNormalAttackAuthority()
		|| !RetainedCombatTarget.IsCurrent()
		|| !Combat->IsValidAttackTargetRef(RetainedCombatTarget))
	{
		StopNormalAttack(Key, Generation, AuthorityToken);
		RetainedCombatTarget = FCombatTargetRef();
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Failed;
	}

	EvaluateAutonomousBehavior();
	if (DesiredExecutionKey != Key)
	{
		return EStateTreeRunStatus::Succeeded;
	}

	return EStateTreeRunStatus::Running;
}

void APetCompanionAIController::StopNormalAttack(
	const FPetAIExecutionKey& Key, uint64 Generation, uint64 AuthorityToken)
{
	if (AuthorityToken == 0)
	{
		return;
	}

	if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn()))
	{
		if (UPetCombatComponent* Combat = Pet->GetCombatComponent())
		{
			Combat->RevokeNormalAttackAuthority(AuthorityToken);
		}
	}

	if (ActiveAttackAuthorityToken == AuthorityToken)
	{
		ActiveAttackAuthorityToken = 0;
	}
}

bool APetCompanionAIController::StartRoam(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	const float Acceptance = (Data && Data->RoamSettings.IsValid()) ? Data->RoamSettings.RoamAcceptanceRadius : 60.f;

	FVector Projected;
	if (!ResolveReachablePoint(RoamGoal, Projected))
	{
		CancelActiveMove();
		ActiveMove.BeginIssue(Key, Generation);
		ActiveMove.SetImmediateResult(false);
		return true;
	}

	return IssueMoveToLocation(Key, Generation, Projected, Acceptance);
}

EStateTreeRunStatus APetCompanionAIController::UpdateRoam(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (!ActiveMove.Matches(Key, Generation) || Generation != PossessGeneration)
	{
		return EStateTreeRunStatus::Running;
	}

	if (!ActiveMove.HasResult())
	{
		// 배회 중 적 탐지·명령 변경에 따른 즉시 선점 평가
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Running;
	}

	const bool bArrived = ActiveMove.GetResultValue();
	ActiveMove = FPetMoveRequestTracker();
	const UWorld* World = GetWorld();
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	const float RetryInterval = (Data && Data->RoamSettings.IsValid()) ? Data->RoamSettings.RoamRetryInterval : 2.0f;
	if (World)
	{
		NextRoamRetryAfter = World->GetTimeSeconds() + (bArrived ? 0.25 : static_cast<double>(RetryInterval));
	}

	EvaluateAutonomousBehavior();
	return bArrived ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void APetCompanionAIController::StopRoam(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ActiveMove.Matches(Key, Generation))
	{
		CancelActiveMove();
	}
}

void APetCompanionAIController::BindCombatDelegates(APetCompanionCharacter* Pet)
{
	UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (!Combat)
	{
		UnbindCombatDelegates();
		return;
	}

	if (BoundCombatComp.Get() == Combat && ActiveSkillCastEndedHandle.IsValid() && EffectiveActiveSkillChangedHandle.IsValid())
	{
		return;
	}

	UnbindCombatDelegates();
	BoundCombatComp = Combat;
	ActiveSkillCastEndedHandle = Combat->OnActiveSkillCastEnded.AddUObject(
		this, &APetCompanionAIController::HandleActiveSkillCastEnded);
	EffectiveActiveSkillChangedHandle = Combat->OnEffectiveActiveSkillChanged.AddUObject(
		this, &APetCompanionAIController::HandleEffectiveActiveSkillChanged);
}

void APetCompanionAIController::UnbindCombatDelegates()
{
	if (UPetCombatComponent* Combat = BoundCombatComp.Get())
	{
		if (ActiveSkillCastEndedHandle.IsValid())
		{
			Combat->OnActiveSkillCastEnded.Remove(ActiveSkillCastEndedHandle);
		}
		if (EffectiveActiveSkillChangedHandle.IsValid())
		{
			Combat->OnEffectiveActiveSkillChanged.Remove(EffectiveActiveSkillChangedHandle);
		}
	}
	ActiveSkillCastEndedHandle.Reset();
	EffectiveActiveSkillChangedHandle.Reset();
	BoundCombatComp.Reset();
}

bool APetCompanionAIController::TryBuildAutoSkillKey(APetCompanionCharacter& Pet, const FPetCommandState& State,
	const FCombatTargetRef& CandidateEnemy, bool bCandidateEnemyValid, FPetAIExecutionKey& InOutKey)
{
	if (State.bStop || State.Active.IsSet() || !State.bAutoSkill || bOutsideReturnBoundary)
	{
		return false;
	}

	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!Combat || Combat->IsCastingActiveSkill() || Combat->IsActiveSkillLoading() || Combat->IsActiveSkillLoadFailed())
	{
		return false;
	}

	const UPetActiveSkillDataAsset* Skill = Combat->GetEffectiveActiveSkill();
	if (!Skill || Skill->Target == EPetActiveSkillTarget::OwnerPlayer
		|| Combat->GetActiveSkillCooldownRemaining() > 0.f
		|| Combat->HasActiveTimedEffectForSkill(Skill->SkillId))
	{
		return false;
	}

	FCombatTargetRef TargetRef;
	if (Skill->Target == EPetActiveSkillTarget::Self)
	{
		TargetRef = bCandidateEnemyValid ? CandidateEnemy : FCombatTargetRef();
		if (!Combat->CanUseActiveSkill(TargetRef))
		{
			return false;
		}
	}
	else if (Skill->Target == EPetActiveSkillTarget::Enemy)
	{
		if (!bCandidateEnemyValid || !CandidateEnemy.IsCurrent() || !CandidateEnemy.Actor.IsValid())
		{
			return false;
		}
		TargetRef = CandidateEnemy;
		if (!Combat->CanUseActiveSkill(TargetRef)
			|| !HasLineOfSightToEnemy(Pet.GetActorLocation(), *TargetRef.Actor.Get()))
		{
			return false;
		}
	}
	else
	{
		return false;
	}

	++DestinationRevision;
	InOutKey.Action = EPetAIAction::Casting;
	InOutKey.ApproachPurpose = EPetAIApproachPurpose::None;
	InOutKey.OrderSequence = 0;
	InOutKey.ActionGeneration = 0;
	InOutKey.TargetActor = TargetRef.Actor;
	InOutKey.TargetGeneration = TargetRef.ActivationGeneration;
	InOutKey.DestinationRevision = DestinationRevision;
	return true;
}

bool APetCompanionAIController::StartActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	// 시전 진입 시 이동과 일반 공격 권한 즉시 회수
	CancelActiveMove();
	StopMovement();
	RevokeAllCombatAuthority();

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (!Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !Combat)
	{
		return false;
	}

	BindCombatDelegates(Pet);

	const UPetActiveSkillDataAsset* Skill = Combat->GetEffectiveActiveSkill();
	const bool bSkillReady = Skill
		&& !Combat->IsActiveSkillLoading()
		&& !Combat->IsActiveSkillLoadFailed()
		&& !Combat->IsCastingActiveSkill()
		&& Combat->GetActiveSkillCooldownRemaining() <= 0.f
		&& !Combat->HasActiveTimedEffectForSkill(Skill->SkillId)
		&& Skill->Target != EPetActiveSkillTarget::OwnerPlayer;

	const FPetCommandState& State = Pet->GetCommandState();
	FCombatTargetRef TargetRef;
	const bool bManualOrder = Key.OrderSequence != 0;

	if (bManualOrder)
	{
		if (!State.Active.IsSet()
			|| State.Active->Command.OrderSequence != Key.OrderSequence
			|| State.Active->ActionGeneration != Key.ActionGeneration)
		{
			return false;
		}

		const FPetCommandExecution& Order = State.Active.GetValue();
		if (!bSkillReady || Skill->SkillId != Order.Command.SkillId)
		{
			Pet->FinishActiveSkillCommand(
				Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
				EPetCommandSignal::Failure, EPetCommandReason::SkillUnavailable);
			return false;
		}

		if (Order.Command.Kind == EPetCommandKind::SupportSkill || Skill->Target == EPetActiveSkillTarget::Self)
		{
			TargetRef = Order.Command.Enemy;
			if (!TargetRef.Actor.IsValid() && SuspendedAutonomousCombatTarget.IsCurrent())
			{
				TargetRef = SuspendedAutonomousCombatTarget;
			}
			if (!Combat->CanUseActiveSkill(TargetRef))
			{
				Pet->FinishActiveSkillCommand(
					Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
					EPetCommandSignal::Failure, EPetCommandReason::SkillUnavailable);
				return false;
			}
		}
		else
		{
			TargetRef = Order.Command.Enemy;
			if (UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, GetWorld()) != EPetTargetEligibility::Eligible)
			{
				Pet->FinishActiveSkillCommand(
					Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
					EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
				return false;
			}

			const AActor* Enemy = TargetRef.Actor.Get();
			const float Dist3D = FVector::Dist(Pet->GetActorLocation(), Enemy->GetActorLocation());
			if (Dist3D > Skill->CastRangeCm || !HasLineOfSightToEnemy(Pet->GetActorLocation(), *Enemy))
			{
				Pet->FinishActiveSkillCommand(
					Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
					EPetCommandSignal::Failure, EPetCommandReason::PathFailed);
				return false;
			}
		}

		// 실제 시전 호출 직전에 보호 구간(Casting) 진입을 확정
		if (!Pet->EnterActiveSkillCasting(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration))
		{
			return false;
		}
	}
	else
	{
		if (!bSkillReady || State.bStop || State.Active.IsSet() || !State.bAutoSkill || bOutsideReturnBoundary)
		{
			return false;
		}

		if (Key.TargetActor.IsValid())
		{
			TargetRef.Actor = Key.TargetActor;
			TargetRef.ActivationGeneration = static_cast<uint32>(Key.TargetGeneration);
		}
		if (!Combat->CanUseActiveSkill(TargetRef))
		{
			return false;
		}
		if (Skill->Target == EPetActiveSkillTarget::Enemy
			&& (!TargetRef.Actor.IsValid() || !HasLineOfSightToEnemy(Pet->GetActorLocation(), *TargetRef.Actor.Get())))
		{
			return false;
		}
	}

	ActiveSkillCastTracking.Reset();
	ActiveSkillCastTracking.Key = Key;
	ActiveSkillCastTracking.PossessGeneration = Generation;
	ActiveSkillCastTracking.OrderSequence = Key.OrderSequence;
	ActiveSkillCastTracking.LifeGeneration = Key.LifeGeneration;
	ActiveSkillCastTracking.ActionGeneration = Key.ActionGeneration;
	ActiveSkillCastTracking.ExpectedSkillId = Skill->SkillId;
	ActiveSkillCastTracking.TargetRef = TargetRef;
	ActiveSkillCastTracking.bStartingCast = true;
	ActiveSkillCastTracking.bCastActive = true;

	uint32 CastGen = 0;
	TOptional<FPetActiveSkillCastResult> ImmediateResult;
	const bool bStarted = Combat->TryUseActiveSkillWithGeneration(TargetRef, CastGen, ImmediateResult);
	ActiveSkillCastTracking.bStartingCast = false;

	if (!bStarted)
	{
		ActiveSkillCastTracking.Reset();
		if (bManualOrder)
		{
			Pet->FinishActiveSkillCommand(
				Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
				EPetCommandSignal::Failure, EPetCommandReason::SkillUnavailable);
		}
		return false;
	}

	ActiveSkillCastTracking.CastGeneration = CastGen;
	if (!ActiveSkillCastTracking.PendingResult.IsSet() && ImmediateResult.IsSet())
	{
		ActiveSkillCastTracking.PendingResult = ImmediateResult;
	}

	// 0초 동기 완료는 반환 후 단일 수렴 경로에서 정확히 1회 확정
	if (ActiveSkillCastTracking.PendingResult.IsSet() && !ActiveSkillCastTracking.bFinalized)
	{
		const FPetActiveSkillCastResult ResultToApply = ActiveSkillCastTracking.PendingResult.GetValue();
		FinalizeTrackedSkillCast(ResultToApply);
	}

	return true;
}

EStateTreeRunStatus APetCompanionAIController::UpdateActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Generation != PossessGeneration || ActiveSkillCastTracking.Key != Key
		|| ActiveSkillCastTracking.PossessGeneration != Generation)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (ActiveSkillCastTracking.bFinalized)
	{
		return ActiveSkillCastTracking.bLastCastSucceeded
			? EStateTreeRunStatus::Succeeded
			: EStateTreeRunStatus::Failed;
	}

	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetCombatComponent* Combat = Pet ? Pet->GetCombatComponent() : nullptr;
	if (!Pet || !Pet->IsPetAlive() || !Pet->IsPetReady() || !Combat)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (!Combat->IsCastingActiveSkill())
	{
		FPetActiveSkillCastResult Fallback;
		Fallback.CastGeneration = ActiveSkillCastTracking.CastGeneration;
		Fallback.SkillId = ActiveSkillCastTracking.ExpectedSkillId;
		Fallback.EndReason = EPetActiveSkillCastEndReason::InvalidState;
		FinalizeTrackedSkillCast(Fallback);
		return EStateTreeRunStatus::Failed;
	}

	return EStateTreeRunStatus::Running;
}

void APetCompanionAIController::StopActiveSkillCast(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ActiveSkillCastTracking.Key != Key || ActiveSkillCastTracking.PossessGeneration != Generation)
	{
		return;
	}

	if (ActiveSkillCastTracking.bCastActive && !ActiveSkillCastTracking.bFinalized)
	{
		const uint32 TrackedGen = ActiveSkillCastTracking.CastGeneration;
		ActiveSkillCastTracking.bFinalized = true;
		ActiveSkillCastTracking.bCastActive = false;
		if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn()))
		{
			if (UPetCombatComponent* Combat = Pet->GetCombatComponent())
			{
				if (Combat->IsCastingActiveSkill() && Combat->GetActiveSkillCastGeneration() == TrackedGen)
				{
					Combat->CancelActiveSkill();
				}
			}
		}
	}

	ActiveSkillCastTracking.Reset();
}

void APetCompanionAIController::HandleActiveSkillCastEnded(const FPetActiveSkillCastResult& Result)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->UsesStateTreeExecutor() || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		ActiveSkillCastTracking.Reset();
		return;
	}

	if (!ActiveSkillCastTracking.bCastActive || ActiveSkillCastTracking.bFinalized)
	{
		return;
	}

	// 0초 동기 시전 시작 중 도착한 통지는 보관 후 반환 직후 1회만 수렴
	if (ActiveSkillCastTracking.bStartingCast)
	{
		ActiveSkillCastTracking.CastGeneration = Result.CastGeneration;
		ActiveSkillCastTracking.PendingResult = Result;
		return;
	}

	if (ActiveSkillCastTracking.CastGeneration != 0 && Result.CastGeneration != ActiveSkillCastTracking.CastGeneration)
	{
		return;
	}

	ActiveSkillCastTracking.PendingResult = Result;
	FinalizeTrackedSkillCast(Result);
}

void APetCompanionAIController::HandleEffectiveActiveSkillChanged(const UPetActiveSkillDataAsset* NewSkill, uint32 LoadGeneration)
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->UsesStateTreeExecutor() || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return;
	}

	EvaluateAutonomousBehavior();
}

void APetCompanionAIController::FinalizeTrackedSkillCast(const FPetActiveSkillCastResult& Result)
{
	if (ActiveSkillCastTracking.bFinalized)
	{
		return;
	}

	ActiveSkillCastTracking.bFinalized = true;
	ActiveSkillCastTracking.bCastActive = false;
	ActiveSkillCastTracking.bLastCastSucceeded = (Result.EndReason == EPetActiveSkillCastEndReason::Completed);

	const uint64 OrderSequence = ActiveSkillCastTracking.OrderSequence;
	const uint64 LifeGeneration = ActiveSkillCastTracking.LifeGeneration;
	const uint64 ActionGeneration = ActiveSkillCastTracking.ActionGeneration;

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		SuspendedAutonomousCombatTarget = FCombatTargetRef();
		return;
	}

	if (OrderSequence != 0)
	{
		EPetCommandSignal Signal = EPetCommandSignal::Failure;
		EPetCommandReason Reason = EPetCommandReason::EffectFailed;
		switch (Result.EndReason)
		{
		case EPetActiveSkillCastEndReason::Completed:
			Signal = EPetCommandSignal::Success;
			Reason = EPetCommandReason::None;
			break;
		case EPetActiveSkillCastEndReason::TargetLost:
			Signal = EPetCommandSignal::Failure;
			Reason = EPetCommandReason::TargetLost;
			break;
		case EPetActiveSkillCastEndReason::EffectFailed:
			Signal = EPetCommandSignal::Failure;
			Reason = EPetCommandReason::EffectFailed;
			break;
		case EPetActiveSkillCastEndReason::Cancelled:
			Signal = EPetCommandSignal::Cancel;
			Reason = EPetCommandReason::SettingsChanged;
			break;
		case EPetActiveSkillCastEndReason::InvalidState:
		default:
			Signal = EPetCommandSignal::Failure;
			Reason = EPetCommandReason::SkillUnavailable;
			break;
		}

		// FinishActiveSkillCommand 내부 NotifyCommandStateChanged 호출 전에 D08 자율 대상을 보관
		const FCombatTargetRef SavedAutonomousTarget = SuspendedAutonomousCombatTarget;
		SuspendedAutonomousCombatTarget = FCombatTargetRef();
		Pet->FinishActiveSkillCommand(OrderSequence, LifeGeneration, ActionGeneration, Signal, Reason);

		// 대기 명령·Stop이 없고 직전 자율 대상이 여전히 유효하면 자율 전투 재개
		const FPetCommandState& UpdatedState = Pet->GetCommandState();
		if (!UpdatedState.Active.IsSet() && !UpdatedState.bStop && SavedAutonomousTarget.IsCurrent())
		{
			RetainedCombatTarget = SavedAutonomousTarget;
			EvaluateAutonomousBehavior();
		}
		return;
	}

	// 자율 자동 스킬 완료 후 직전 자율 대상 복구 및 재평가
	const FCombatTargetRef SavedAutonomousTarget = SuspendedAutonomousCombatTarget;
	SuspendedAutonomousCombatTarget = FCombatTargetRef();
	if (!Pet->GetCommandState().Active.IsSet() && !Pet->GetCommandState().bStop && SavedAutonomousTarget.IsCurrent())
	{
		RetainedCombatTarget = SavedAutonomousTarget;
	}
	EvaluateAutonomousBehavior();
}

void APetCompanionAIController::RevokeAllCombatAuthority()
{
	ActiveAttackAuthorityToken = 0;
	if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn()))
	{
		if (UPetCombatComponent* Combat = Pet->GetCombatComponent())
		{
			Combat->RevokeNormalAttackAuthority(0);
		}
	}
}

void APetCompanionAIController::CancelActiveMove()
{
	const FAIRequestID RequestId = ActiveMove.ResetAndExtractInFlightRequest();
	if (RequestId.IsValid())
	{
		if (UPathFollowingComponent* PathFollowing = GetPathFollowingComponent())
		{
			PathFollowing->AbortMove(*this, FPathFollowingResultFlags::OwnerFinished, RequestId);
		}
	}
}

void APetCompanionAIController::BindDirectAttackDeathDelegate(ABaseEnemyCharacter* Enemy)
{
	if (DirectAttackState.BoundEnemy.Get() == Enemy && DirectAttackState.DeathConfirmedHandle.IsValid())
	{
		return;
	}

	UnbindDirectAttackDeathDelegate();
	if (IsValid(Enemy))
	{
		DirectAttackState.BoundEnemy = Enemy;
		DirectAttackState.DeathConfirmedHandle = Enemy->OnEnemyDeathConfirmed.AddUObject(
			this, &APetCompanionAIController::HandleDirectAttackEnemyDeathConfirmed);
	}
}

void APetCompanionAIController::UnbindDirectAttackDeathDelegate()
{
	if (ABaseEnemyCharacter* Enemy = DirectAttackState.BoundEnemy.Get())
	{
		if (DirectAttackState.DeathConfirmedHandle.IsValid())
		{
			Enemy->OnEnemyDeathConfirmed.Remove(DirectAttackState.DeathConfirmedHandle);
		}
	}
	DirectAttackState.DeathConfirmedHandle.Reset();
	DirectAttackState.BoundEnemy.Reset();
}

void APetCompanionAIController::ClearDirectAttackOrderState()
{
	UnbindDirectAttackDeathDelegate();
	DirectAttackState = FDirectAttackOrderState();
}

void APetCompanionAIController::HandleDirectAttackEnemyDeathConfirmed(ABaseEnemyCharacter* Enemy, uint32 DeathGeneration)
{
	if (DirectAttackState.OrderSequence == 0
		|| !DirectAttackState.TargetRef.Actor.HasSameIndexAndSerialNumber(TWeakObjectPtr<AActor>(Enemy))
		|| DirectAttackState.TargetRef.ActivationGeneration != DeathGeneration)
	{
		return;
	}

	// 보상 지급 여부와 무관하게 확정 사망을 즉시 Completed로 수렴
	DirectAttackState.bTargetDeathConfirmed = true;
	const uint64 OrderSeq = DirectAttackState.OrderSequence;
	const uint64 LifeGen = DirectAttackState.LifeGeneration;
	const uint64 ActionGen = DirectAttackState.ActionGeneration;

	RevokeAllCombatAuthority();
	CancelActiveMove();
	ClearDirectAttackOrderState();

	if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn()); IsValid(Pet) && Pet->IsPetAlive())
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][DirectAttack] 확정 처치 완료 Pet=%s Order=%llu 대상=%s 세대=%u"),
			*Pet->GetName(), OrderSeq, *GetNameSafe(Enemy), DeathGeneration);
		Pet->FinishDirectCommand(
			OrderSeq, LifeGen, ActionGen,
			EPetCommandKind::Attack, EPetCommandSignal::Success, EPetCommandReason::None);
	}
}

bool APetCompanionAIController::EvaluateDirectAttackOrder(
	APetCompanionCharacter& Pet, const FPetCommandState& State, double Now, FPetAIExecutionKey& InOutKey)
{
	const FPetCommandExecution& ActiveOrder = State.Active.GetValue();
	const uint64 OrderSeq = ActiveOrder.Command.OrderSequence;
	const uint64 LifeGen = State.LifeGeneration;
	const uint64 ActionGen = ActiveOrder.ActionGeneration;
	const FCombatTargetRef& TargetRef = ActiveOrder.Command.Enemy;
	const UWorld* World = GetWorld();

	// 신규 직접 공격 또는 스킬 종료 후 재개(D08) 실행 초기화
	if (!DirectAttackState.MatchesOrder(OrderSeq, LifeGen, ActionGen))
	{
		ClearDirectAttackOrderState();
		DirectAttackState.OrderSequence = OrderSeq;
		DirectAttackState.LifeGeneration = LifeGen;
		DirectAttackState.ActionGeneration = ActionGen;
		DirectAttackState.TargetRef = TargetRef;
		DirectAttackState.bGuardConstrained = (State.Tactic == EPetTactic::Guard);
		if (ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(TargetRef.Actor.Get()))
		{
			BindDirectAttackDeathDelegate(Enemy);
		}
	}

	// 확정 사망 여부를 일반 대상 상실보다 우선 판정
	if (DirectAttackState.bTargetDeathConfirmed || TargetRef.WasKilled())
	{
		RevokeAllCombatAuthority();
		CancelActiveMove();
		ClearDirectAttackOrderState();
		Pet.FinishDirectCommand(
			OrderSeq, LifeGen, ActionGen,
			EPetCommandKind::Attack, EPetCommandSignal::Success, EPetCommandReason::None);
		return false;
	}

	// 대상 적격성 및 세대 검증
	const AActor* Enemy = TargetRef.Actor.Get();
	if (UPetCombatComponent::EvaluateCombatTargetEligibility(TargetRef, World) != EPetTargetEligibility::Eligible || !Enemy)
	{
		RevokeAllCombatAuthority();
		CancelActiveMove();
		ClearDirectAttackOrderState();
		Pet.FinishDirectCommand(
			OrderSeq, LifeGen, ActionGen,
			EPetCommandKind::Attack, EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
		return false;
	}

	const bool bBypassBoundary = (State.Tactic != EPetTactic::Guard);
	const float AttackRange = Pet.GetAttackRange();
	const FVector PetLocation = Pet.GetActorLocation();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	const float CapsuleHalfHeight = Pet.GetCapsuleComponent()
		? Pet.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		: 60.f;

	FVector BoundaryAnchor = PetLocation;
	float EffectiveBoundaryRadius = 0.f;
	float ReturnBoundaryRadius = 0.f;
	const bool bHasBoundary = GetTacticCombatBoundary(Pet, BoundaryAnchor, EffectiveBoundaryRadius, ReturnBoundaryRadius);
	const bool bHasGuardBoundary = !bBypassBoundary && bHasBoundary;

	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	const float FailedRetrySeconds = (Data && Data->CombatSettings.IsValid())
		? Data->CombatSettings.FailedTargetRetrySeconds
		: 1.5f;

	FVector SelectedLocation = FVector::ZeroVector;
	bool bAlreadyInAttackPos = false;

	// Guard 직접 공격은 주문당 1배치만 허용하고 이후에는 최소 유효성 검사만 수행
	if (!bBypassBoundary && DirectAttackState.bSearchBatchExecuted)
	{
		const float CurrentDistXY = FVector::Dist2D(PetLocation, EnemyLocation);
		const bool bCurrentWithinGuard = !bHasGuardBoundary
			|| FVector::Dist2D(PetLocation, BoundaryAnchor) <= ReturnBoundaryRadius;
		FPetArrivalCheckInput CurrentArrival;
		CurrentArrival.DistanceXYCm = CurrentDistXY;
		CurrentArrival.AttackRangeCm = AttackRange;
		CurrentArrival.bWithinGuardBoundary = bCurrentWithinGuard;
		CurrentArrival.bHasLineOfSight = (CurrentDistXY <= AttackRange && bCurrentWithinGuard)
			? HasLineOfSightToEnemy(PetLocation, *Enemy)
			: false;

		if (EvaluatePetApproachArrival(EPetAIApproachPurpose::NormalAttack, CurrentArrival))
		{
			SelectedLocation = PetLocation;
			bAlreadyInAttackPos = true;
		}
		else if (DirectAttackState.bResolvedPointValid)
		{
			const FVector& Resolved = DirectAttackState.ResolvedAttackLocation;
			const bool bPointWithinRange = FVector::Dist2D(Resolved, EnemyLocation) <= AttackRange;
			const bool bPointWithinGuard = !bHasGuardBoundary
				|| FVector::Dist2D(Resolved, BoundaryAnchor) <= ReturnBoundaryRadius;
			const bool bPointHasLOS = bPointWithinRange && bPointWithinGuard
				&& HasLineOfSightToEnemy(Resolved + FVector(0.f, 0.f, CapsuleHalfHeight), *Enemy);
			if (bPointHasLOS)
			{
				SelectedLocation = Resolved;
				bAlreadyInAttackPos = false;
			}
			else
			{
				const EPetAttackPointFailureReason Reason = (!bPointWithinRange || !bPointWithinGuard)
					? EPetAttackPointFailureReason::Unreachable
					: EPetAttackPointFailureReason::NoLineOfSight;
				FailedTargetBackoff.RecordFailure(
					TargetRef, Reason, Now, FailedRetrySeconds,
					BoundaryAnchor, AttackRange, EnemyLocation);
				LastDirectAttackFailureReason = Reason;
				LastDirectAttackBatchCount = DirectAttackState.BatchCountForOrder;
				UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][GuardDirectAttack] 최소 재검증 무효화 Order=%llu 세대=%u 배치=%d 사유=%d"),
					OrderSeq, TargetRef.ActivationGeneration, DirectAttackState.BatchCountForOrder, static_cast<int32>(Reason));
				RevokeAllCombatAuthority();
				CancelActiveMove();
				ClearDirectAttackOrderState();
				Pet.FinishDirectCommand(
					OrderSeq, LifeGen, ActionGen,
					EPetCommandKind::Attack, EPetCommandSignal::Failure, EPetCommandReason::PathFailed);
				return false;
			}
		}
		else
		{
			const EPetAttackPointFailureReason Reason = (CurrentDistXY <= AttackRange && bCurrentWithinGuard)
				? EPetAttackPointFailureReason::NoLineOfSight
				: EPetAttackPointFailureReason::Unreachable;
			FailedTargetBackoff.RecordFailure(
				TargetRef, Reason, Now, FailedRetrySeconds,
				BoundaryAnchor, AttackRange, EnemyLocation);
			LastDirectAttackFailureReason = Reason;
			LastDirectAttackBatchCount = DirectAttackState.BatchCountForOrder;
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][GuardDirectAttack] 사격 위치 이탈 종료 Order=%llu 세대=%u 배치=%d 사유=%d"),
				OrderSeq, TargetRef.ActivationGeneration, DirectAttackState.BatchCountForOrder, static_cast<int32>(Reason));
			RevokeAllCombatAuthority();
			CancelActiveMove();
			ClearDirectAttackOrderState();
			Pet.FinishDirectCommand(
				OrderSeq, LifeGen, ActionGen,
				EPetCommandKind::Attack, EPetCommandSignal::Failure, EPetCommandReason::PathFailed);
			return false;
		}
	}
	else
	{
		// Guard 최초 1배치 또는 Follow/Free 경계 예외 탐색
		int32 CandidatesChecked = 0;
		const EPetAttackPointFailureReason PosReason = FindNormalAttackPosition(
			TargetRef, SelectedLocation, bAlreadyInAttackPos, bBypassBoundary, &CandidatesChecked);
		if (!bBypassBoundary)
		{
			DirectAttackState.bSearchBatchExecuted = true;
			++DirectAttackState.BatchCountForOrder;
			++TotalDirectAttackBatchesExecuted;
			LastDirectAttackBatchCount = DirectAttackState.BatchCountForOrder;
		}
		if (PosReason != EPetAttackPointFailureReason::None)
		{
			LastDirectAttackFailureReason = PosReason;
			if (!bBypassBoundary || PosReason != EPetAttackPointFailureReason::TargetLost)
			{
				FailedTargetBackoff.RecordFailure(
					TargetRef, PosReason, Now, FailedRetrySeconds,
					BoundaryAnchor, AttackRange, EnemyLocation);
			}
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][DirectAttack] 위치 탐색 실패 Order=%llu Guard=%d 세대=%u 배치=%d 누적배치=%d 후보=%d 사유=%d"),
				OrderSeq, bBypassBoundary ? 0 : 1, TargetRef.ActivationGeneration,
				DirectAttackState.BatchCountForOrder, TotalDirectAttackBatchesExecuted,
				CandidatesChecked, static_cast<int32>(PosReason));
			const EPetCommandReason FailReason = (PosReason == EPetAttackPointFailureReason::TargetLost)
				? EPetCommandReason::TargetLost
				: EPetCommandReason::PathFailed;
			RevokeAllCombatAuthority();
			CancelActiveMove();
			ClearDirectAttackOrderState();
			Pet.FinishDirectCommand(
				OrderSeq, LifeGen, ActionGen,
				EPetCommandKind::Attack, EPetCommandSignal::Failure, FailReason);
			return false;
		}

		LastDirectAttackFailureReason = EPetAttackPointFailureReason::None;
		DirectAttackState.bResolvedPointValid = !bAlreadyInAttackPos;
		DirectAttackState.ResolvedAttackLocation = SelectedLocation;
	}

	InOutKey.TargetActor = TargetRef.Actor;
	InOutKey.TargetGeneration = TargetRef.ActivationGeneration;
	if (bAlreadyInAttackPos)
	{
		Pet.EnterDirectCommandStage(OrderSeq, LifeGen, ActionGen, EPetCommandStage::Attack);
		InOutKey.Action = EPetAIAction::Attacking;
		InOutKey.ApproachPurpose = EPetAIApproachPurpose::None;
	}
	else
	{
		InOutKey.Action = EPetAIAction::Approaching;
		InOutKey.ApproachPurpose = EPetAIApproachPurpose::NormalAttack;
		const bool bSameApproachTarget = DesiredExecutionKey.Action == EPetAIAction::Approaching
			&& DesiredExecutionKey.ApproachPurpose == EPetAIApproachPurpose::NormalAttack
			&& DesiredExecutionKey.OrderSequence == InOutKey.OrderSequence
			&& DesiredExecutionKey.ActionGeneration == InOutKey.ActionGeneration
			&& DesiredExecutionKey.TargetActor == InOutKey.TargetActor
			&& DesiredExecutionKey.TargetGeneration == InOutKey.TargetGeneration;
		const bool bGoalChanged = !bSameApproachTarget || !SelectedLocation.Equals(ApproachGoal, 75.);
		if (bGoalChanged)
		{
			ApproachGoal = SelectedLocation;
			++DestinationRevision;
		}
		InOutKey.DestinationRevision = DestinationRevision;
	}
	return true;
}

void APetCompanionAIController::RevokePetInteractionAuthority()
{
	if (ActiveInteraction.OrderSequence == 0 && !ActiveInteraction.bReserved && !ActiveInteraction.bStarted)
	{
		ActiveInteraction.Reset();
		return;
	}

	// Pet 측 이동·실행 권한 및 콜백을 먼저 무효화
	CancelActiveMove();

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	AActor* TargetActor = ActiveInteraction.TargetActor.Get();
	IPetInteractable* Interactable = IsValid(TargetActor) ? Cast<IPetInteractable>(TargetActor) : nullptr;
	const uint64 ResId = ActiveInteraction.ReservationId;
	const uint64 ExecId = ActiveInteraction.ExecutionId;
	const bool bWasReserved = ActiveInteraction.bReserved;
	const bool bWasStarted = ActiveInteraction.bStarted;
	const bool bWasCancellable = ActiveInteraction.bCancellable;
	const bool bWasCommitted = ActiveInteraction.bCommittedProtected;
	const bool bWasFinalized = ActiveInteraction.bFinalized;

	ActiveInteraction.Reset();

	if (bWasFinalized || !Interactable)
	{
		return;
	}

	if (bWasStarted)
	{
		// 취소 불가 보호 구간(CommittedInteraction)은 대상 예약을 조기 해제하지 않고 실제 종료까지 유지
		if (bWasCancellable && !bWasCommitted)
		{
			Interactable->TryCancelPetInteraction(Pet, ResId, ExecId);
		}
	}
	else if (bWasReserved)
	{
		Interactable->ReleasePetReservation(Pet, ResId);
	}
}

void APetCompanionAIController::CancelActiveInteractionIfSuperseded(const FPetCommandState& State)
{
	if (ActiveInteraction.OrderSequence == 0 || ActiveInteraction.bFinalized)
	{
		return;
	}

	const bool bSameActiveInteract = State.Active.IsSet()
		&& State.Active->Command.Kind == EPetCommandKind::Interact
		&& ActiveInteraction.MatchesOrder(
			State.Active->Command.OrderSequence, State.LifeGeneration, State.Active->ActionGeneration);
	if (bSameActiveInteract)
	{
		return;
	}

	// 정책에서 대체·취소된 비상호작용 보호 구간의 권한 회수 및 대상 정리
	RevokePetInteractionAuthority();
}

bool APetCompanionAIController::EvaluateDirectInteractionOrder(
	APetCompanionCharacter& Pet, const FPetCommandState& State, FPetAIExecutionKey& InOutKey)
{
	const FPetCommandExecution& ActiveOrder = State.Active.GetValue();
	const uint64 OrderSeq = ActiveOrder.Command.OrderSequence;
	const uint64 LifeGen = State.LifeGeneration;
	const uint64 ActionGen = ActiveOrder.ActionGeneration;
	const UWorld* World = GetWorld();

	// 이미 상호작용 시작 단계에 진입한 실행은 현재 Leaf 유지
	if (ActiveInteraction.MatchesOrder(OrderSeq, LifeGen, ActionGen) && ActiveInteraction.bStarted)
	{
		if (ActiveInteraction.bFinalized)
		{
			return false;
		}
		InOutKey.Action = EPetAIAction::Interacting;
		InOutKey.ApproachPurpose = EPetAIApproachPurpose::None;
		InOutKey.TargetActor = ActiveInteraction.TargetActor;
		InOutKey.TargetGeneration = ActiveInteraction.LifetimeToken;
		return true;
	}

	// 신규 직접 상호작용 주문 초기화 및 단일 소유 예약 획득
	if (!ActiveInteraction.MatchesOrder(OrderSeq, LifeGen, ActionGen))
	{
		RevokePetInteractionAuthority();

		AActor* TargetActor = ActiveOrder.Command.InteractionTarget.Get();
		IPetInteractable* Interactable = Cast<IPetInteractable>(TargetActor);
		if (!IsValid(TargetActor) || TargetActor->IsActorBeingDestroyed()
			|| !World || TargetActor->GetWorld() != World || !Interactable)
		{
			Pet.FinishDirectCommand(
				OrderSeq, LifeGen, ActionGen,
				EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
			return false;
		}

		FPetInteractionQuery Query;
		if (!Interactable->QueryPetInteraction(&Pet, Query) || !Query.bEligible
			|| Query.LifetimeToken == 0 || Query.LifetimeToken != ActiveOrder.Command.InteractionLifetime)
		{
			Pet.FinishDirectCommand(
				OrderSeq, LifeGen, ActionGen,
				EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
			return false;
		}

		uint64 ReservationId = 0;
		if (!Interactable->TryReservePetInteraction(&Pet, Query.LifetimeToken, ReservationId) || ReservationId == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][Interact] 예약 거부 Pet=%s Order=%llu 대상=%s 토큰=%llu"),
				*Pet.GetName(), OrderSeq, *TargetActor->GetName(), Query.LifetimeToken);
			Pet.FinishDirectCommand(
				OrderSeq, LifeGen, ActionGen,
				EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::EffectFailed);
			return false;
		}

		ActiveInteraction.Reset();
		ActiveInteraction.PossessGeneration = PossessGeneration;
		ActiveInteraction.OrderSequence = OrderSeq;
		ActiveInteraction.LifeGeneration = LifeGen;
		ActiveInteraction.ActionGeneration = ActionGen;
		ActiveInteraction.TargetActor = TargetActor;
		ActiveInteraction.LifetimeToken = Query.LifetimeToken;
		ActiveInteraction.ReservationId = ReservationId;
		ActiveInteraction.ApproachLocation = Query.ApproachLocation;
		ActiveInteraction.InteractionRangeCm = FMath::Max(0.f, Query.InteractionRangeCm);
		ActiveInteraction.bReserved = true;
		ActiveInteraction.bCancellable = Query.bCancellableAfterStart;
	}

	// 접근 전·중 대상 유효성, 수명 토큰, 예약 재검증
	AActor* TargetActor = ActiveInteraction.TargetActor.Get();
	IPetInteractable* Interactable = Cast<IPetInteractable>(TargetActor);
	FPetInteractionQuery Query;
	const bool bTargetValid = IsValid(TargetActor) && !TargetActor->IsActorBeingDestroyed()
		&& World && TargetActor->GetWorld() == World
		&& Interactable
		&& Interactable->QueryPetInteraction(&Pet, Query)
		&& Query.bEligible
		&& Query.LifetimeToken == ActiveInteraction.LifetimeToken
		&& Interactable->HasValidPetReservation(&Pet, ActiveInteraction.ReservationId, ActiveInteraction.LifetimeToken);
	if (!bTargetValid)
	{
		const uint64 ResId = ActiveInteraction.ReservationId;
		const bool bWasReserved = ActiveInteraction.bReserved;
		ActiveInteraction.Reset();
		CancelActiveMove();
		if (bWasReserved && Interactable)
		{
			Interactable->ReleasePetReservation(&Pet, ResId);
		}
		Pet.FinishDirectCommand(
			OrderSeq, LifeGen, ActionGen,
			EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
		return false;
	}

	ActiveInteraction.ApproachLocation = Query.ApproachLocation;
	ActiveInteraction.InteractionRangeCm = FMath::Max(0.f, Query.InteractionRangeCm);

	FPetArrivalCheckInput ArrivalInput;
	ArrivalInput.Distance3DCm = FVector::Dist(Pet.GetActorLocation(), ActiveInteraction.ApproachLocation);
	ArrivalInput.InteractionRangeCm = ActiveInteraction.InteractionRangeCm;
	ArrivalInput.bInteractionEligible = true;

	InOutKey.TargetActor = TargetActor;
	InOutKey.TargetGeneration = ActiveInteraction.LifetimeToken;
	if (EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, ArrivalInput))
	{
		InOutKey.Action = EPetAIAction::Interacting;
		InOutKey.ApproachPurpose = EPetAIApproachPurpose::None;
		return true;
	}

	// D06: Follow/Guard 경계 예외로 접근 지점까지 완전 경로 검증
	FVector ProjectedApproach;
	if (!ResolveReachablePoint(ActiveInteraction.ApproachLocation, ProjectedApproach))
	{
		const uint64 ResId = ActiveInteraction.ReservationId;
		ActiveInteraction.Reset();
		CancelActiveMove();
		Interactable->ReleasePetReservation(&Pet, ResId);
		Pet.FinishDirectCommand(
			OrderSeq, LifeGen, ActionGen,
			EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::PathFailed);
		return false;
	}

	InOutKey.Action = EPetAIAction::Approaching;
	InOutKey.ApproachPurpose = EPetAIApproachPurpose::Interaction;
	const bool bSameApproachTarget = DesiredExecutionKey.Action == EPetAIAction::Approaching
		&& DesiredExecutionKey.ApproachPurpose == EPetAIApproachPurpose::Interaction
		&& DesiredExecutionKey.OrderSequence == InOutKey.OrderSequence
		&& DesiredExecutionKey.ActionGeneration == InOutKey.ActionGeneration
		&& DesiredExecutionKey.TargetActor == InOutKey.TargetActor
		&& DesiredExecutionKey.TargetGeneration == InOutKey.TargetGeneration;
	const bool bGoalChanged = !bSameApproachTarget || !ProjectedApproach.Equals(ApproachGoal, 75.);
	if (bGoalChanged)
	{
		ApproachGoal = ProjectedApproach;
		++DestinationRevision;
	}
	InOutKey.DestinationRevision = DestinationRevision;
	return true;
}

bool APetCompanionAIController::StartInteraction(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	// 상호작용 진입 시 이동과 일반 공격 권한 즉시 회수
	CancelActiveMove();
	StopMovement();
	RevokeAllCombatAuthority();

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UWorld* World = GetWorld();
	if (!Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !World)
	{
		return false;
	}

	const FPetCommandState& State = Pet->GetCommandState();
	if (!State.Active.IsSet()
		|| State.Active->Command.Kind != EPetCommandKind::Interact
		|| State.Active->Command.OrderSequence != Key.OrderSequence
		|| State.Active->ActionGeneration != Key.ActionGeneration
		|| !ActiveInteraction.MatchesOrder(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration)
		|| ActiveInteraction.bStarted)
	{
		return false;
	}

	// 대상 약참조, 자격, 수명 토큰, 예약 및 도착 범위 재검증
	AActor* TargetActor = ActiveInteraction.TargetActor.Get();
	IPetInteractable* Interactable = Cast<IPetInteractable>(TargetActor);
	FPetInteractionQuery Query;
	const bool bValidTarget = IsValid(TargetActor) && !TargetActor->IsActorBeingDestroyed()
		&& TargetActor->GetWorld() == World
		&& Interactable
		&& Interactable->QueryPetInteraction(Pet, Query)
		&& Query.bEligible
		&& Query.LifetimeToken == ActiveInteraction.LifetimeToken
		&& Interactable->HasValidPetReservation(Pet, ActiveInteraction.ReservationId, ActiveInteraction.LifetimeToken);
	if (!bValidTarget)
	{
		const uint64 ResId = ActiveInteraction.ReservationId;
		const bool bWasReserved = ActiveInteraction.bReserved;
		ActiveInteraction.Reset();
		if (bWasReserved && Interactable)
		{
			Interactable->ReleasePetReservation(Pet, ResId);
		}
		Pet->FinishDirectCommand(
			Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
			EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::TargetLost);
		return false;
	}

	FPetArrivalCheckInput ArrivalInput;
	ArrivalInput.Distance3DCm = FVector::Dist(Pet->GetActorLocation(), Query.ApproachLocation);
	ArrivalInput.InteractionRangeCm = FMath::Max(0.f, Query.InteractionRangeCm);
	ArrivalInput.bInteractionEligible = true;
	if (!EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, ArrivalInput))
	{
		EvaluateAutonomousBehavior();
		return false;
	}

	if (!Pet->EnterDirectCommandStage(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration, EPetCommandStage::Interaction))
	{
		const uint64 ResId = ActiveInteraction.ReservationId;
		ActiveInteraction.Reset();
		Interactable->ReleasePetReservation(Pet, ResId);
		return false;
	}

	// ExecutionId당 1회 시작 및 세대·실행 ID 고정 콜백 생성 (다중 Pet 간 충돌 방지를 위해 전역 단조 증가)
	const uint64 ExecutionId = ++GNextPetInteractionExecutionId;
	ActiveInteraction.Key = Key;
	ActiveInteraction.PossessGeneration = Generation;
	ActiveInteraction.ExecutionId = ExecutionId;
	ActiveInteraction.bStarting = true;
	ActiveInteraction.bStarted = true;
	ActiveInteraction.bFinalized = false;
	ActiveInteraction.bLastSucceeded = false;
	ActiveInteraction.PendingResult.Reset();

	const uint64 ExpectedPossessGen = Generation;
	const uint64 ExpectedOrderSeq = ActiveInteraction.OrderSequence;
	const uint64 ExpectedLifeGen = ActiveInteraction.LifeGeneration;
	const uint64 ExpectedActionGen = ActiveInteraction.ActionGeneration;
	const uint64 ExpectedToken = ActiveInteraction.LifetimeToken;

	FOnPetInteractionFinished Callback = FOnPetInteractionFinished::CreateWeakLambda(
		this,
		[this, ExpectedPossessGen, ExpectedOrderSeq, ExpectedLifeGen, ExpectedActionGen, ExecutionId, ExpectedToken](
			const FPetInteractionResult& Result)
		{
			HandleInteractionFinished(
				ExpectedPossessGen, ExpectedOrderSeq, ExpectedLifeGen, ExpectedActionGen,
				ExecutionId, ExpectedToken, Result);
		});

	bool bIsCancellable = Query.bCancellableAfterStart;
	TOptional<FPetInteractionResult> ImmediateResult;
	const bool bStartAccepted = Interactable->TryStartPetInteraction(
		Pet, ActiveInteraction.ReservationId, ActiveInteraction.LifetimeToken,
		ExecutionId, Callback, bIsCancellable, ImmediateResult);
	ActiveInteraction.bStarting = false;

	if (!bStartAccepted)
	{
		const uint64 ResId = ActiveInteraction.ReservationId;
		ActiveInteraction.Reset();
		Interactable->ReleasePetReservation(Pet, ResId);
		Pet->FinishDirectCommand(
			Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration,
			EPetCommandKind::Interact, EPetCommandSignal::Failure, EPetCommandReason::EffectFailed);
		return false;
	}

	ActiveInteraction.bCancellable = bIsCancellable;
	if (!bIsCancellable)
	{
		ActiveInteraction.bCommittedProtected = Pet->EnterDirectCommandStage(
			Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration, EPetCommandStage::CommittedInteraction);
	}

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][Interact] 실행 시작 Pet=%s Order=%llu ExecId=%llu ResId=%llu 취소가능=%d"),
		*Pet->GetName(), Key.OrderSequence, ExecutionId, ActiveInteraction.ReservationId, bIsCancellable ? 1 : 0);

	// 동기 즉시 완료와 재진입 콜백을 단일 경로에서 정확히 1회 수렴
	if (!ActiveInteraction.PendingResult.IsSet() && ImmediateResult.IsSet())
	{
		ActiveInteraction.PendingResult = ImmediateResult;
	}
	if (ActiveInteraction.PendingResult.IsSet() && !ActiveInteraction.bFinalized)
	{
		const FPetInteractionResult ToApply = ActiveInteraction.PendingResult.GetValue();
		FinalizeActiveInteraction(ToApply);
	}

	return true;
}

EStateTreeRunStatus APetCompanionAIController::UpdateInteraction(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Generation != PossessGeneration || ActiveInteraction.Key != Key
		|| ActiveInteraction.PossessGeneration != Generation)
	{
		return EStateTreeRunStatus::Failed;
	}

	if (ActiveInteraction.bFinalized)
	{
		return ActiveInteraction.bLastSucceeded
			? EStateTreeRunStatus::Succeeded
			: EStateTreeRunStatus::Failed;
	}

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return EStateTreeRunStatus::Failed;
	}

	// 콜백 없이 대상이 파괴되거나 예약·수명 토큰이 무효화되면 TargetLost로 수렴
	AActor* TargetActor = ActiveInteraction.TargetActor.Get();
	const IPetInteractable* Interactable = Cast<IPetInteractable>(TargetActor);
	if (!IsValid(TargetActor) || TargetActor->IsActorBeingDestroyed() || !Interactable
		|| !Interactable->HasValidPetReservation(Pet, ActiveInteraction.ReservationId, ActiveInteraction.LifetimeToken))
	{
		FPetInteractionResult LostResult;
		LostResult.ExecutionId = ActiveInteraction.ExecutionId;
		LostResult.LifetimeToken = ActiveInteraction.LifetimeToken;
		LostResult.PetId = Pet->GetPetInstanceId();
		LostResult.Kind = EPetInteractionResultKind::TargetLost;
		LostResult.Reason = EPetCommandReason::TargetLost;
		FinalizeActiveInteraction(LostResult);
		return EStateTreeRunStatus::Failed;
	}

	return EStateTreeRunStatus::Running;
}

void APetCompanionAIController::StopInteraction(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ActiveInteraction.Key != Key || ActiveInteraction.PossessGeneration != Generation)
	{
		return;
	}

	if (!ActiveInteraction.bFinalized)
	{
		RevokePetInteractionAuthority();
		return;
	}

	ActiveInteraction.Reset();
}

void APetCompanionAIController::HandleInteractionFinished(
	uint64 ExpectedPossessGen, uint64 ExpectedOrderSeq, uint64 ExpectedLifeGen,
	uint64 ExpectedActionGen, uint64 ExpectedExecId, uint64 ExpectedToken,
	const FPetInteractionResult& Result)
{
	// 소유 세대·주문·실행 ID·수명 토큰 펜싱으로 지연·중복 통지 차단
	if (PossessGeneration != ExpectedPossessGen
		|| !ActiveInteraction.bStarted
		|| ActiveInteraction.bFinalized
		|| ActiveInteraction.PossessGeneration != ExpectedPossessGen
		|| ActiveInteraction.OrderSequence != ExpectedOrderSeq
		|| ActiveInteraction.LifeGeneration != ExpectedLifeGen
		|| ActiveInteraction.ActionGeneration != ExpectedActionGen
		|| ActiveInteraction.ExecutionId != ExpectedExecId
		|| ActiveInteraction.LifetimeToken != ExpectedToken
		|| Result.ExecutionId != ExpectedExecId
		|| Result.LifetimeToken != ExpectedToken)
	{
		return;
	}

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!IsValid(Pet) || !Pet->IsPetAlive() || !Pet->IsPetReady()
		|| (Result.PetId.IsValid() && Result.PetId != Pet->GetPetInstanceId()))
	{
		return;
	}

	if (ActiveInteraction.bStarting)
	{
		ActiveInteraction.PendingResult = Result;
		return;
	}

	ActiveInteraction.PendingResult = Result;
	FinalizeActiveInteraction(Result);
}

void APetCompanionAIController::FinalizeActiveInteraction(const FPetInteractionResult& Result)
{
	if (ActiveInteraction.bFinalized)
	{
		return;
	}

	ActiveInteraction.bFinalized = true;
	ActiveInteraction.bStarted = false;
	ActiveInteraction.bCommittedProtected = false;
	ActiveInteraction.bReserved = false;
	ActiveInteraction.bLastSucceeded = (Result.Kind == EPetInteractionResultKind::Succeeded);

	const uint64 OrderSeq = ActiveInteraction.OrderSequence;
	const uint64 LifeGen = ActiveInteraction.LifeGeneration;
	const uint64 ActionGen = ActiveInteraction.ActionGeneration;
	const uint64 ExecId = ActiveInteraction.ExecutionId;

	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!IsValid(Pet) || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return;
	}

	EPetCommandSignal Signal = EPetCommandSignal::Failure;
	EPetCommandReason Reason = EPetCommandReason::EffectFailed;
	switch (Result.Kind)
	{
	case EPetInteractionResultKind::Succeeded:
		Signal = EPetCommandSignal::Success;
		Reason = EPetCommandReason::None;
		break;
	case EPetInteractionResultKind::TargetLost:
		Signal = EPetCommandSignal::Failure;
		Reason = (Result.Reason != EPetCommandReason::None) ? Result.Reason : EPetCommandReason::TargetLost;
		break;
	case EPetInteractionResultKind::Cancelled:
		Signal = EPetCommandSignal::Cancel;
		Reason = (Result.Reason != EPetCommandReason::None) ? Result.Reason : EPetCommandReason::SettingsChanged;
		break;
	case EPetInteractionResultKind::Failed:
	default:
		Signal = EPetCommandSignal::Failure;
		Reason = (Result.Reason != EPetCommandReason::None) ? Result.Reason : EPetCommandReason::EffectFailed;
		break;
	}

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P07][Interact] 실행 종결 Pet=%s Order=%llu ExecId=%llu 결과=%d 사유=%d"),
		*Pet->GetName(), OrderSeq, ExecId, static_cast<int32>(Result.Kind), static_cast<int32>(Reason));

	Pet->FinishDirectCommand(
		OrderSeq, LifeGen, ActionGen,
		EPetCommandKind::Interact, Signal, Reason);
}
