/**
 * @file InteractionComponent.h
 * @brief 플레이어 시선 기반 상호작용 트레이스와 현재 포커스 대상을 관리합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractionComponent.generated.h"

class ADefaultPlayerController;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class BORNTOENDURE_API UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractionComponent();

protected:
	virtual void BeginPlay() override;

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable)
	bool PerformInteractionTrace(FHitResult& OutHitResult);

	UFUNCTION()
	void TestInteraction();

	/** 현재 시선이 포착한 유효 상호작용 대상 액터를 반환합니다. */
	AActor* GetFocusedInteractableActor() const { return FocusedInteractableActor.Get(); }

	/** 대상 액터가 퇴장·파괴될 때 상호작용 포커스를 해제합니다. */
	void ClearFocusedInteractable(const AActor* ExpectedActor = nullptr);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FMerchantSpawnTestAccess;
#endif
	static bool IsInteractableActorAvailable(const AActor* Actor);

	UPROPERTY()
	APawn* Owner;

	UPROPERTY()
	ADefaultPlayerController* PlayerController;

	TWeakObjectPtr<AActor> FocusedInteractableActor;

	FCollisionShape SphereShape;
	FCollisionQueryParams QueryParams;
};
