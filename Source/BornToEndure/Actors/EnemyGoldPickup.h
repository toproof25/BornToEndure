/**
 * @file EnemyGoldPickup.h
 * @brief 적의 분리된 보너스 골드 청구를 보관하는 풀 액터입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/Poolable.h"
#include "EnemyGoldPickup.generated.h"

class UPlayerExperienceComponent;
class USphereComponent;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS()
class BORNTOENDURE_API AEnemyGoldPickup : public AActor, public IPoolable
{
	GENERATED_BODY()

public:
	AEnemyGoldPickup();
	void ActivateActor_Implementation() override;
	void DeactivateActor_Implementation() override;

	/** 설치 완료 뒤 플레이어 수집과 만료를 허용합니다. */
	void Open(UPlayerExperienceComponent& Recipient, const FGuid& Run, uint64 Sequence,
		const FVector& Location, UStaticMesh* Mesh, float Lifetime);

protected:
	void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> PickupRange;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> CoinMesh;

	TWeakObjectPtr<UPlayerExperienceComponent> Experience;
	FGuid RunId;
	uint64 SpawnSequence = 0;
	uint32 Generation = 0;
	FTimerHandle Expiry;

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComponent,
		int32 OtherIndex, bool bFromSweep, const FHitResult& Sweep);
	void Claim();
};
