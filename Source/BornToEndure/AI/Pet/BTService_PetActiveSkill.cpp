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
#include "VisualLogger/VisualLogger.h"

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
	const bool bPetAlive = Pet && Pet->IsPetAlive();
	const bool bHasKeys = !TargetEnemyKey.SelectedKeyName.IsNone() && !bIsTooFarKey.SelectedKeyName.IsNone();
	const bool bCanReadBlackboard = Blackboard && bPetAlive && bHasKeys;
	const bool bTooFar = bCanReadBlackboard && Blackboard->GetValueAsBool(bIsTooFarKey.SelectedKeyName);

	// AI 평가 차단 사유 기록
	if (!bCanReadBlackboard || bTooFar)
	{
		UE_VLOG(Pet ? static_cast<const UObject*>(Pet) : OwnerComp.GetOwner(), LogTemp, Log,
			TEXT("[UBTService_PetActiveSkill] 평가 생략 블랙보드=%d 생존=%d 적키=%s 복귀키=%s 복귀중=%s"),
			Blackboard != nullptr, bPetAlive, *TargetEnemyKey.SelectedKeyName.ToString(),
			*bIsTooFarKey.SelectedKeyName.ToString(), bCanReadBlackboard ? (bTooFar ? TEXT("예") : TEXT("아니오")) : TEXT("미조회"));
		return;
	}

	// 대상 후보 전달 후 실제 시전 조건은 전투 컴포넌트에서 검증
	if (UPetCombatComponent* Combat = Pet->GetCombatComponent())
	{
		AActor* Enemy = Cast<AActor>(Blackboard->GetValueAsObject(TargetEnemyKey.SelectedKeyName));
		UE_VLOG(Pet, LogTemp, Log, TEXT("[UBTService_PetActiveSkill] 시전 평가 요청 적=%s 복귀중=아니오"), *GetNameSafe(Enemy));
		Combat->TryUseActiveSkill(FCombatTargetRef::Capture(Enemy));
	}
	else
	{
		UE_VLOG(Pet, LogTemp, Log, TEXT("[UBTService_PetActiveSkill] 평가 생략 전투 컴포넌트 없음"));
	}
}
