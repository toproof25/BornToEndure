/**
 * @file PetCompanionAIController.h
 * @brief Pet의 준비 상태와 Blackboard를 검증하여 행동 트리 수명을 관리합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "PetCompanionAIController.generated.h"

class APawn;
class UBehaviorTree;

UCLASS()
class BORNTOENDURE_API APetCompanionAIController : public AAIController
{
	GENERATED_BODY()
	

public:
	APetCompanionAIController();

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
public:
	/** Downed 상태에서 이동 요청·Focus·행동 트리를 중단합니다. */
	void StopForDowned();

	/**
	 * @brief 따라다닐 Player Pawn을 설정하는 함수
	 * @param NewOwnerPawn 새로 설정할 Player Pawn
	 */
	void SetPlayerTarget(APawn* NewOwnerPawn);

	/**
	 * @brief Behavior Tree Asset을 설정 함수
	 * @param NewBehaviorTree 설정할 Behavior Tree Asset
	 */
	void SetAndRunBehaviorTree(UBehaviorTree* NewBehaviorTree);


	/**
	 * 준비된 Pet의 BT 실행을 보장합니다. 초기 HP 0인 Pet은 등록을 유지하도록 true를 반환하고 AI를 정지합니다.
	 */
	bool TryStartPetAI();

private:
	TWeakObjectPtr<APawn> StartedPawn;

	UPROPERTY(Transient)
	TObjectPtr<UBehaviorTree> StartedTree;
	
	/**
	 * @brief AI 행동 트리 Behavior Tree Asset
	 * @note 현재는 DataAsset에서 설정하고, PetCompanionCharacter에서 직접 설정하게 됨
	 */
	UPROPERTY(VisibleAnywhere, Category = "AI")
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;
};
