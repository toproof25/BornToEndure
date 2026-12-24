/**
* @file Merchant.h
* @brief 플레이어와 상호작용해 상점을 여는 상인 액터를 선언합니다.
* - IInteractable 인터페이스를 바탕으로 플레이어와 상호작용
* - 플레이어 컨트롤러를 통해 상점 오픈 함수를 직접 호출
*/

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/Interactable.h"

#include "Merchant.generated.h"

UCLASS()
class BORNTOENDURE_API AMerchant : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	AMerchant();

	/** 현재 플레이어와 상호작용할 수 있는 상태인지 반환합니다. */
	UFUNCTION(BlueprintPure, Category = "Merchant")
	bool CanInteract() const;

	/** 상인의 노출·충돌·상호작용 가능 상태를 전환합니다. */
	void SetMerchantAvailable(bool bInAvailable);

	/** GameMode가 동적으로 스폰한 상인 세대를 표시합니다. */
	void MarkDynamicallySpawned(uint32 InSpawnGeneration);

	/** 퇴장 직전 상호작용과 충돌을 즉시 차단합니다. */
	void BeginDespawn();

	bool IsDynamicallySpawned() const { return bDynamicallySpawned; }
	uint32 GetSpawnGeneration() const { return SpawnGeneration; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Interact_Implementation(class APlayerCharacter* InstigatorCharacter, class ADefaultPlayerController* PlayerController) override;

private:
	bool bAvailableForInteraction = true;
	bool bDynamicallySpawned = false;
	uint32 SpawnGeneration = 0;
};
