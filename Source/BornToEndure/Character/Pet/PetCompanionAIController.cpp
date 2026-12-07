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

	if (State.bStop || State.Active.IsSet())
	{
		RevokeAllCombatAuthority();
		RetainedCombatTarget = FCombatTargetRef();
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
	bHasStaggeredDetection = false;
}

void APetCompanionAIController::ResetStartedState()
{
	bReturnEnabled = false;
	bOutsideReturnBoundary = false;
	NextReturnEvaluation = 0.0;
	RetryReturnAfter = 0.0;
	LastRecallSequence = 0;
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
	const FCombatTargetRef& TargetRef, FVector& OutLocation, bool& bOutAlreadyInAttackPosition) const
{
	OutLocation = FVector::ZeroVector;
	bOutAlreadyInAttackPosition = false;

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

	// Guard/Follow 전술의 자율 공격 경계 확인 및 조기 ProvenOutside 배제
	FVector BoundaryAnchor = FVector::ZeroVector;
	float EffectiveBoundaryRadius = 0.f;
	float ReturnBoundaryRadius = 0.f;
	const bool bHasBoundary = GetTacticCombatBoundary(*Pet, BoundaryAnchor, EffectiveBoundaryRadius, ReturnBoundaryRadius);
	const bool bPetInsideBoundary = !bHasBoundary
		|| FVector::Dist2D(PetLocation, BoundaryAnchor) <= ReturnBoundaryRadius;
	if (bHasBoundary)
	{
		if (FVector::Dist2D(EnemyLocation, BoundaryAnchor) > EffectiveBoundaryRadius + AttackRange)
		{
			return EPetAttackPointFailureReason::ProvenOutside;
		}
		if (!EvaluatePetGuardBoundary(EPetAIApproachPurpose::NormalAttack, bPetInsideBoundary, true))
		{
			return EPetAttackPointFailureReason::ProvenOutside;
		}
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

	// 적 주변 안전 사거리 반경에서 최대 MaxCandidates개 방사형 후보 검사
	const float SampleRadius = FMath::Clamp(AttackRange * 0.85f, 60.f, FMath::Max(60.f, AttackRange - 20.f));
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

	// 보호 구간 시전 중에는 일반 명령·자율 재평가로 중단하지 않음
	const bool bCastingProtected = (ActiveSkillCastTracking.bCastActive && !ActiveSkillCastTracking.bFinalized)
		|| (State.Active.IsSet() && State.Active->Stage == EPetCommandStage::Casting);
	if (bCastingProtected)
	{
		return;
	}

	FPetAIExecutionKey Key = BuildDesiredExecutionKeyFromCharacter(*Pet);

	const bool bRecall = State.Active.IsSet() && State.Active->Command.Kind == EPetCommandKind::Recall;
	const bool bOtherDirectOrder = State.Active.IsSet() && !bRecall;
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
	FVector Anchor = FVector::ZeroVector;
	FVector Goal = FVector::ZeroVector;
	const bool bHasReturnAnchor = GetReturnAnchor(*Pet, Anchor, Goal);
	if (bHasReturnAnchor)
	{
		const FPetReturnSettings& Settings = Data->ReturnSettings;
		const double DistanceSq = FVector::DistSquared(Pet->GetNavAgentLocation(), Anchor);
		bOutsideReturnBoundary = bOutsideReturnBoundary
			? DistanceSq > FMath::Square(Settings.ArrivalRadius)
			: DistanceSq > FMath::Square(Settings.ReturnStartRadius);
		const uint64 TacticRevision = FMath::Max(State.LastTacticSequence, State.LastResetSequence);
		const bool bSameTactic = TacticRevision == ReturnTacticRevision;
		const bool bContinueReturn = bSameTactic && ActiveMove.IsInFlight() && ActiveMove.Key.Action == EPetAIAction::Returning;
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
			RevokeAllCombatAuthority();
			CancelActiveMove();
			SetDesiredExecutionKey(Key, PossessGeneration);
		}
		return;
	}

	// 3.5. Stop 상태에서는 자율 전투 및 배회 진입 차단
	if (State.bStop)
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

		if (bRetainedInvalidatedThisTick || Now >= NextDetectionEvaluation)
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
			const bool bApproachGoalChanged = !bSameApproachTarget || !SelectedAttackLocation.Equals(ApproachGoal, 75.);
			if (bApproachGoalChanged)
			{
				ApproachGoal = SelectedAttackLocation;
				++DestinationRevision;
			}
			Key.DestinationRevision = DestinationRevision;
		}

		if (Key != DesiredExecutionKey)
		{
			if (DesiredExecutionKey.Action == EPetAIAction::Attacking && Key.Action != EPetAIAction::Attacking)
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

	// 실제 요청 완료 뒤 현재 Anchor와 거리 재검증
	if (!ActiveMove.HasResult())
	{
		EvaluateAutonomousBehavior();
		return EStateTreeRunStatus::Running;
	}
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	FVector Anchor;
	FVector Goal;
	const bool bArrived = ActiveMove.GetResultValue() && Data && GetReturnAnchor(*Pet, Anchor, Goal)
		&& FVector::DistSquared(Pet->GetNavAgentLocation(), Anchor) <= FMath::Square(Data->ReturnSettings.ArrivalRadius);
	ActiveMove = FPetMoveRequestTracker();
	bOutsideReturnBoundary = !bArrived;
	RetryReturnAfter = GetWorld()->GetTimeSeconds() + (Data && Data->ReturnSettings.IsValid() ? Data->ReturnSettings.RetrySeconds : 1.);

	// 명시 Recall은 한정된 재시도 후 원래 주문으로 종결
	if (Key.OrderSequence != 0 && Pet && (bArrived || ++RecallFailures >= 3))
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

	return IssueMoveToLocation(Key, Generation, Projected, 35.f);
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
	if (!Pet || !Combat || !RetainedCombatTarget.IsCurrent()
		|| RetainedCombatTarget.Actor != Key.TargetActor
		|| RetainedCombatTarget.ActivationGeneration != Key.TargetGeneration)
	{
		return false;
	}

	// 사거리·LOS·경계를 최종 확인한 뒤 단일 발사 권한 토큰 부여
	FVector DummyLocation;
	bool bAlreadyInPosition = false;
	if (FindNormalAttackPosition(RetainedCombatTarget, DummyLocation, bAlreadyInPosition) != EPetAttackPointFailureReason::None
		|| !bAlreadyInPosition)
	{
		return false;
	}

	const uint64 Token = ++NextNormalAttackAuthorityToken;
	if (!Combat->GrantNormalAttackAuthority(RetainedCombatTarget, Token))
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
	if (!Pet || !Combat || !Combat->HasNormalAttackAuthority()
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
