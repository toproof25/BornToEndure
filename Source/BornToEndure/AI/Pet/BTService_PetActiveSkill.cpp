/**
 * @file BTService_PetActiveSkill.cpp
 * @brief 레이더가 선택한 적과 복귀 상태를 액티브 스킬 평가에 전달합니다.
 */
#include "AI/Pet/BTService_PetActiveSkill.h"

#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"

UBTService_PetActiveSkill::UBTService_PetActiveSkill()
{
	NodeName = TEXT("Pet Active Skill");
	Interval = 0.2f;
	RandomDeviation = 0.f;
	bNotifyTick = true;
	TargetEnemyKey.AddObjectFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_PetActiveSkill, TargetEnemyKey), AActor::StaticClass());
	bIsTooFarKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UBTService_PetActiveSkill, bIsTooFarKey));
}

void UBTService_PetActiveSkill::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);
	if (const UBlackboardData* Blackboard = GetBlackboardAsset())
	{
		TargetEnemyKey.ResolveSelectedKey(*Blackboard);
		bIsTooFarKey.ResolveSelectedKey(*Blackboard);
	}
}

void UBTService_PetActiveSkill::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
	Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
	const UBlackboardComponent* Blackboard = OwnerComp.GetBlackboardComponent();
	AAIController* Controller = OwnerComp.GetAIOwner();
	const APetCompanionCharacter* Pet = Controller ? Cast<APetCompanionCharacter>(Controller->GetPawn()) : nullptr;
	if (!Blackboard || !Pet || !Pet->IsPetAlive() || TargetEnemyKey.SelectedKeyName.IsNone()
		|| bIsTooFarKey.SelectedKeyName.IsNone() || Blackboard->GetValueAsBool(bIsTooFarKey.SelectedKeyName))
	{
		return;
	}

	// 대상 후보 전달 후 실제 시전 조건은 전투 컴포넌트에서 검증
	if (UPetCombatComponent* Combat = Pet->GetCombatComponent())
	{
		AActor* Enemy = Cast<AActor>(Blackboard->GetValueAsObject(TargetEnemyKey.SelectedKeyName));
		Combat->TryUseActiveSkill(FCombatTargetRef::Capture(Enemy));
	}
}
