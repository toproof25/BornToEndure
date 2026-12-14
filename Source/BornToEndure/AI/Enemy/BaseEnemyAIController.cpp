/**
 * @file BaseEnemyAIController.cpp
 * @brief 준비된 적의 행동 트리와 플레이어 추적 대상을 연결합니다.
 */
#include "AI/Enemy/BaseEnemyAIController.h"

#include "AIController.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "BehaviorTree/BlackboardComponent.h"

void ABaseEnemyAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);

    ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(InPawn);
    if (Enemy && Enemy->IsCombatReady() && !Enemy->UsesPreparedPursuit() && Enemy->GetEnemyBehaviorTree())
    {
        RunBehaviorTree(Enemy->GetEnemyBehaviorTree());
    }
}

void ABaseEnemyAIController::SetTargetPlayer(APawn* Player)
{
    if (GetBlackboardComponent())
    {
		GetBlackboardComponent()->SetValueAsObject(FName("TargetActor"), Player);
    }
}
