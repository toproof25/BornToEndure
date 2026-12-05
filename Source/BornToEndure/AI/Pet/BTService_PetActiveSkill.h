/**
 * @file BTService_PetActiveSkill.h
 * @brief 레이더 대상을 읽고 펫의 자동 스킬 시전을 요청합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BTService_PetActiveSkill.generated.h"

UCLASS()
class UBTService_PetActiveSkill : public UBTService
{
	GENERATED_BODY()

public:
	UBTService_PetActiveSkill();

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector TargetEnemyKey;

	UPROPERTY(EditAnywhere, Category = "Blackboard")
	FBlackboardKeySelector bIsTooFarKey;

protected:
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
