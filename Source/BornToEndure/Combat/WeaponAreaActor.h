/**
 * @file WeaponAreaActor.h
 * @brief 풀에서 재사용되는 장판의 공격 시간표와 연출·리소스 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Data/CombatTypes.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "Interface/Poolable.h"
#include "WeaponAreaActor.generated.h"

class UNiagaraComponent;
class UAudioComponent;
struct FCombatDeliveryLifetime;

struct FWeaponAreaDebugState
{
	FGuid AreaInstanceId;
	int32 AttackTickIndex = 0;
	double RemainingSeconds = 0.0;
	FAreaTickResult LastTickResult;
};

UCLASS(NotBlueprintable)
class BORNTOENDURE_API AWeaponAreaActor : public AActor, public IPoolable
{
	GENERATED_BODY()

public:
	AWeaponAreaActor();
	virtual void ActivateActor_Implementation() override;
	virtual void DeactivateActor_Implementation() override;

	/** 풀에서 획득한 Actor에 스냅샷과 Lease를 연결하고 첫 틱을 예약합니다. */
	bool InitializeArea(FGuid AreaId, const FVector& Center, const UAreaWeaponEffectDataAsset& Area,
		const FCombatAttackSpec& Snapshot, TSharedPtr<const FWeaponEffectAssetLease> InAssetLease);
	void GetDebugState(FWeaponAreaDebugState& OutState) const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class UWeaponAreaSubsystem;
	friend struct FWeaponEffectExecutor;

	void ProcessAttackTick(uint32 ExpectedGeneration);
	void ResetArea();

	UPROPERTY(Transient)
	TObjectPtr<const UAreaWeaponEffectDataAsset> AreaDefinition = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Weapon Effect")
	TObjectPtr<UNiagaraComponent> AreaFx = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Weapon Effect")
	TObjectPtr<UAudioComponent> AreaAudio = nullptr;

	FCombatAttackSpec AttackSnapshot;
	TSharedPtr<const FWeaponEffectAssetLease> AssetLease;
	TSharedPtr<const FCombatDeliveryLifetime> DeliveryLifetime;
	FAreaTickResult LastTickResult;

	FGuid AreaInstanceId;
	uint32 ActivationGeneration = 0;
	int32 AttackTickIndex = 0;
	int32 MaxTicks = 0;
	double SpawnWorldTime = 0.0;
	double ExpireAt = 0.0;
	FTimerHandle AttackTimerHandle;
};
