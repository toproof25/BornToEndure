/**
 * @file WeaponAreaSubsystem.h
 * @brief 피해 장판의 월드별 슬롯 예약과 풀 사용 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WeaponAreaSubsystem.generated.h"

class AWeaponAreaActor;
class UAreaWeaponEffectDataAsset;
class FWeaponEffectAssetLease;
struct FCombatAttackSpec;

UCLASS()
class BORNTOENDURE_API UWeaponAreaSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 예약과 활성 장판을 함께 계산하며 유효한 출처 인스턴스와 남은 슬롯이 필요합니다. */
	bool CanReserveArea(FGuid SourceInstanceId, const UAreaWeaponEffectDataAsset& Area) const;

	/** 슬롯을 예약하고 풀 Actor를 활성화합니다. 실패하면 이번 예약을 모두 회수합니다. */
	bool TryActivateArea(const FVector& Center, const UAreaWeaponEffectDataAsset& Area,
		const FCombatAttackSpec& Snapshot, TSharedPtr<const FWeaponEffectAssetLease> AssetLease);
	void ReleaseArea(FGuid AreaId, uint32 Generation);
	void GetActiveAreas(TArray<TWeakObjectPtr<AWeaponAreaActor>>& OutAreas) const;

private:
	struct FWeaponAreaSlot
	{
		FGuid SourceInstanceId;
		FSoftObjectPath EffectId;
		TWeakObjectPtr<AWeaponAreaActor> Actor;
		uint32 Generation = 0;
	};

	static constexpr int32 MaxActiveAreaActorsWorld = 48;
	TMap<FGuid, FWeaponAreaSlot> ActiveAreas;
};
