/**
 * @file PetCompanionAIController.cpp
 * @brief Pet의 선택된 실행기(BT/StateTree)를 단일 Brain으로 구동하고 수명·실행 키를 관리합니다.
 */
#include "Character/Pet/PetCompanionAIController.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Data/PetBaseDataAsset.h"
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
	if (Pet && Pet->GetCombatComponent())
	{
		Pet->GetCombatComponent()->ClearAttackTarget();
	}
	CancelReturnMove();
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
	CancelReturnMove();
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
	CancelReturnMove();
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

	if (bReturnEnabled)
	{
		NextReturnEvaluation = 0.0;
		RetryReturnAfter = 0.0;
		EvaluateReturn();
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
	CancelReturnMove();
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

void APetCompanionAIController::ResetStartedState()
{
	bReturnEnabled = false;
	bOutsideReturnBoundary = false;
	NextReturnEvaluation = 0.0;
	RetryReturnAfter = 0.0;
	LastRecallSequence = 0;
	RecallFailures = 0;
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

void APetCompanionAIController::EvaluateReturn()
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UWorld* World = GetWorld();
	if (!World || !Pet || !Pet->IsPetAlive() || !Pet->IsPetReady())
	{
		return;
	}

	bReturnEnabled = true;
	const double Now = World->GetTimeSeconds();
	if (Now < NextReturnEvaluation)
	{
		return;
	}

	const UPetBaseDataAsset* Data = Pet->GetPetBaseData();
	const bool bValidSettings = Data && Data->ReturnSettings.IsValid();
	NextReturnEvaluation = Now + (bValidSettings ? Data->ReturnSettings.RecheckSeconds : 0.25);
	FPetAIExecutionKey Key = BuildDesiredExecutionKeyFromCharacter(*Pet);
	const FPetCommandState& State = Pet->GetCommandState();
	const bool bRecall = State.Active.IsSet() && State.Active->Command.Kind == EPetCommandKind::Recall;
	const uint64 RecallSequence = bRecall ? Key.OrderSequence : 0;
	if (RecallSequence != LastRecallSequence)
	{
		LastRecallSequence = RecallSequence;
		RecallFailures = 0;
		RetryReturnAfter = 0.0;
	}

	// 복귀 시작·해제 반경 및 재시도 유예
	FVector Anchor;
	FVector Goal;
	if (GetReturnAnchor(*Pet, Anchor, Goal))
	{
		const FPetReturnSettings& Settings = Data->ReturnSettings;
		const double DistanceSq = FVector::DistSquared(Pet->GetNavAgentLocation(), Anchor);
		bOutsideReturnBoundary = bOutsideReturnBoundary
			? DistanceSq > FMath::Square(Settings.ArrivalRadius)
			: DistanceSq > FMath::Square(Settings.ReturnStartRadius);
		const uint64 TacticRevision = FMath::Max(State.LastTacticSequence, State.LastResetSequence);
		const bool bSameTactic = TacticRevision == ReturnTacticRevision;
		const bool bContinueReturn = !bRecall && bSameTactic && ReturnMove.IsInFlight();
		const bool bGoalChanged = !bSameTactic || !Goal.Equals(ReturnGoal, 75.);
		// 완료 반경 진입 뒤에도 살아 있는 대형 이동은 요청 종결까지 유지
		if ((bRecall || bOutsideReturnBoundary || bContinueReturn) && (Now >= RetryReturnAfter || bGoalChanged))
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
	else
	{
		bOutsideReturnBoundary = false;
		if (bRecall && Now >= RetryReturnAfter)
		{
			// 유효하지 않은 Anchor에서도 명시 명령은 결과를 수신
			Key.Action = EPetAIAction::Returning;
			Key.ApproachPurpose = EPetAIApproachPurpose::Return;
		}
	}

	if (Key != DesiredExecutionKey)
	{
		CancelReturnMove();
		SetDesiredExecutionKey(Key, PossessGeneration);
	}
}

bool APetCompanionAIController::StartReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (Key != DesiredExecutionKey || Key != ActiveExecutionKey || Generation != PossessGeneration)
	{
		return false;
	}

	CancelReturnMove();
	ReturnMove.BeginIssue(Key, Generation);
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	FVector Projected;
	FVector Anchor;
	FVector Goal;
	if (!Data || !GetReturnAnchor(*Pet, Anchor, Goal))
	{
		ReturnMove.SetImmediateResult(false);
		return true;
	}

	// 대형 위치를 먼저 사용하고, 투영 뒤 완료 반경을 벗어나면 Anchor로 대체
	const double RadiusSq = FMath::Square(Data->ReturnSettings.ArrivalRadius);
	if ((!ResolveReachablePoint(ReturnGoal, Projected) || FVector::DistSquared(Projected, Anchor) > RadiusSq)
		&& (!ResolveReachablePoint(ReturnAnchor, Projected) || FVector::DistSquared(Projected, Anchor) > RadiusSq))
	{
		ReturnMove.SetImmediateResult(false);
		return true;
	}

	// 반환 전 완료는 임시 보관하고 반환 ID와 일치하는 결과만 채택
	FAIMoveRequest Request(Projected);
	Request.SetAllowPartialPath(false).SetRequireNavigableEndLocation(true).SetProjectGoalLocation(false);
	Request.SetAcceptanceRadius(30.f).SetReachTestIncludesAgentRadius(false).SetReachTestIncludesGoalRadius(false);
	const FPathFollowingRequestResult Result = MoveTo(Request);
	return ReturnMove.CommitIssuedRequest(
		Key,
		Generation,
		Result.MoveId,
		Result.Code == EPathFollowingRequestResult::RequestSuccessful,
		Result.Code == EPathFollowingRequestResult::AlreadyAtGoal);
}

void APetCompanionAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	// 콜백에서는 결과만 보관하고 명령 상태·StateTree는 Leaf에서 확정
	if (ReturnMove.Matches(ActiveExecutionKey, PossessGeneration) && ReturnMove.Key == DesiredExecutionKey)
	{
		ReturnMove.RecordCompletion(RequestID, Result.IsSuccess());
	}

	Super::OnMoveCompleted(RequestID, Result);
}

EStateTreeRunStatus APetCompanionAIController::UpdateReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (!ReturnMove.Matches(Key, Generation) || Generation != PossessGeneration)
	{
		return EStateTreeRunStatus::Running;
	}

	// 실제 요청 완료 뒤 현재 Anchor와 거리 재검증
	if (!ReturnMove.HasResult())
	{
		EvaluateReturn();
		return EStateTreeRunStatus::Running;
	}
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	const UPetBaseDataAsset* Data = Pet ? Pet->GetPetBaseData() : nullptr;
	FVector Anchor;
	FVector Goal;
	const bool bArrived = ReturnMove.GetResultValue() && Data && GetReturnAnchor(*Pet, Anchor, Goal)
		&& FVector::DistSquared(Pet->GetNavAgentLocation(), Anchor) <= FMath::Square(Data->ReturnSettings.ArrivalRadius);
	ReturnMove = FPetMoveRequestTracker();
	bOutsideReturnBoundary = !bArrived;
	RetryReturnAfter = GetWorld()->GetTimeSeconds() + (Data && Data->ReturnSettings.IsValid() ? Data->ReturnSettings.RetrySeconds : 1.);

	// 명시 Recall은 한정된 재시도 후 원래 주문으로 종결
	if (Key.OrderSequence != 0 && Pet && (bArrived || ++RecallFailures >= 3))
	{
		Pet->FinishRecall(Key.OrderSequence, Key.LifeGeneration, Key.ActionGeneration, bArrived);
	}
	NextReturnEvaluation = 0.;
	EvaluateReturn();
	return bArrived ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Failed;
}

void APetCompanionAIController::StopReturn(const FPetAIExecutionKey& Key, uint64 Generation)
{
	if (ReturnMove.Matches(Key, Generation))
	{
		CancelReturnMove();
	}
}

void APetCompanionAIController::CancelReturnMove()
{
	const FAIRequestID RequestId = ReturnMove.ResetAndExtractInFlightRequest();
	if (RequestId.IsValid())
	{
		if (UPathFollowingComponent* PathFollowing = GetPathFollowingComponent())
		{
			PathFollowing->AbortMove(*this, FPathFollowingResultFlags::OwnerFinished, RequestId);
		}
	}
}
