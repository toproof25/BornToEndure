/**
 * @file PetCompanionAIController.cpp
 * @brief Pet의 행동 트리를 준비하고 추적 대상을 블랙보드에 연결합니다.
 */
#include "Character/Pet/PetCompanionAIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "BrainComponent.h"

APetCompanionAIController::APetCompanionAIController()
{
	PrimaryActorTick.bCanEverTick = false;
}


void APetCompanionAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][OnPossess] 소유 Pet=%s 초기BT=%s"),
		*GetNameSafe(InPawn), *GetNameSafe(BehaviorTreeAsset.Get()));
	if (APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(InPawn))
	{
		if (Pet->IsPetReady() && Pet->IsPetAlive())
		{
			Pet->SetFollowOwner(Cast<APawn>(Pet->GetOwner()));
			return;
		}
	}
	TryStartPetAI();
}

void APetCompanionAIController::SetPlayerTarget(APawn* NewOwnerPawn)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(NewOwnerPawn) || NewOwnerPawn->IsActorBeingDestroyed() || NewOwnerPawn->GetWorld() != GetWorld())
	{
		if (BrainComponent)
		{
			BrainComponent->StopLogic(TEXT("P01OwnerNotReady"));
		}
		StartedPawn.Reset();
		StartedTree = nullptr;
		if (Pet && Pet->GetCombatComponent())
		{
			Pet->GetCombatComponent()->ClearAttackTarget();
		}
		if (Blackboard && Blackboard->GetBlackboardAsset())
		{
			Blackboard->ClearValue(TEXT("OwnerActor"));
		}
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][SetPlayerTarget] 시작 대기 Pet=%s Owner=%s"),
			*GetNameSafe(Pet), *GetNameSafe(NewOwnerPawn));
		return;
	}

	// 첫 시작은 요청 Pet DA의 BT를 사용하며 BP CDO의 임시 BT를 사용하지 않습니다.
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
	if (!Pet || !Pet->IsPetReady() || !BehaviorTreeAsset || !BehaviorTreeAsset->BlackboardAsset || !Blackboard || !Blackboard->GetBlackboardAsset()
		|| !IsValid(Cast<APawn>(Blackboard->GetValueAsObject(TEXT("OwnerActor")))))
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 시작 대기 Pet=%s 사유=데이터 또는 Owner 미준비"),
			*GetNameSafe(Pet));
		return false;
	}

	if (StartedPawn == Pet && StartedTree == BehaviorTreeAsset && BrainComponent && BrainComponent->IsRunning())
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 기존 실행 재사용 Pet=%s GUID=%s BT=%s 재시작=0"),
			*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), *GetNameSafe(BehaviorTreeAsset.Get()));
		return true;
	}

	const bool bStarted = RunBehaviorTree(BehaviorTreeAsset);
	if (bStarted)
	{
		StartedPawn = Pet;
		StartedTree = BehaviorTreeAsset;
	}
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][TryStartPetAI] 시작 결과 Pet=%s GUID=%s 준비=%d BT=%s 성공=%d"),
		*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), Pet->IsPetReady(), *GetNameSafe(BehaviorTreeAsset.Get()), bStarted);
	return bStarted;
}

void APetCompanionAIController::SetAndRunBehaviorTree(UBehaviorTree* NewBehaviorTree)
{
	if (const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn()); Pet && !Pet->IsPetAlive())
	{
		return;
	}
	if (BehaviorTreeAsset == NewBehaviorTree && StartedTree == NewBehaviorTree)
	{
		TryStartPetAI();
		return;
	}

	if (BrainComponent)
	{
		BrainComponent->StopLogic(TEXT("P01TreeChanged"));
	}
	StartedTree = nullptr;
	StartedPawn.Reset();
	BehaviorTreeAsset = NewBehaviorTree;
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetPawn());
	if (!Pet || !Pet->IsPetReady())
	{
		// 명시적으로 예약한 BT는 준비 이후에도 유지합니다.
		StartedTree = NewBehaviorTree;
		TryStartPetAI();
		return;
	}
	UBlackboardComponent* PreparedBlackboard = Blackboard.Get();
	AActor* OwnerActor = Blackboard && Blackboard->GetBlackboardAsset() ? Cast<AActor>(Blackboard->GetValueAsObject(TEXT("OwnerActor"))) : nullptr;
	if (Pet && Pet->IsPetReady() && NewBehaviorTree && NewBehaviorTree->BlackboardAsset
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
	if (Pet && Pet->GetCombatComponent())
	{
		Pet->GetCombatComponent()->ClearAttackTarget();
	}
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	if (BrainComponent)
	{
		BrainComponent->StopLogic(TEXT("P01UnPossess"));
	}
	if (Blackboard && Blackboard->GetBlackboardAsset())
	{
		Blackboard->ClearValue(TEXT("OwnerActor"));
		Blackboard->ClearValue(TEXT("TargetEnemy"));
	}
	StartedPawn.Reset();
	StartedTree = nullptr;
	Super::OnUnPossess();
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P01][OnUnPossess] AI 종료 Pet=%s"), *PetName);
}

void APetCompanionAIController::StopForDowned()
{
	// 경로 추종 및 BT 중단
	StopMovement();
	ClearFocus(EAIFocusPriority::Gameplay);
	if (UBehaviorTreeComponent* Tree = Cast<UBehaviorTreeComponent>(BrainComponent))
	{
		Tree->StopTree(EBTStopMode::Forced);
	}
	else if (BrainComponent)
	{
		BrainComponent->StopLogic(TEXT("P04Downed"));
	}
	if (Blackboard && Blackboard->GetBlackboardAsset())
	{
		Blackboard->ClearValue(TEXT("TargetEnemy"));
	}
	StartedPawn.Reset();
	StartedTree = nullptr;
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionAIController] [P04][StopForDowned] AI 정지 Pet=%s"), *GetNameSafe(GetPawn()));
}
