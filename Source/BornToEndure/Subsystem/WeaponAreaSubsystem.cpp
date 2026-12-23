/**
 * @file WeaponAreaSubsystem.cpp
 * @brief 장판 슬롯 제한을 적용하고 획득·초기화 실패와 월드 종료에서 슬롯을 회수합니다.
 */
#include "Subsystem/WeaponAreaSubsystem.h"

#include "Combat/WeaponAreaActor.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/World.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystems/SubsystemCollection.h"

void UWeaponAreaSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UObjectPoolSubsystem>();
	// 빈 풀을 등록하고 첫 장판 요청부터 Actor 생성
	GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->InitializePoolForClass(AWeaponAreaActor::StaticClass(), 0);
}

void UWeaponAreaSubsystem::Deinitialize()
{
	// 반환 콜백에서 슬롯 맵이 변경되므로 활성 Actor 목록을 복사
	if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		TArray<TWeakObjectPtr<AWeaponAreaActor>> Areas;
		GetActiveAreas(Areas);
		for (const TWeakObjectPtr<AWeaponAreaActor>& Area : Areas)
		{
			Pool->ReturnPoolActor(Area.Get());
		}
		Pool->RemovePoolActor(AWeaponAreaActor::StaticClass());
	}
	ActiveAreas.Reset();
	Super::Deinitialize();
}

bool UWeaponAreaSubsystem::CanReserveArea(FGuid SourceInstanceId, const UAreaWeaponEffectDataAsset& Area) const
{
	if (!SourceInstanceId.IsValid() || GetWorld()->bIsTearingDown || ActiveAreas.Num() >= MaxActiveAreaActorsWorld)
	{
		return false;
	}

	const FSoftObjectPath EffectId(&Area);
	int32 SourceCount = 0;
	for (const TPair<FGuid, FWeaponAreaSlot>& Entry : ActiveAreas)
	{
		if (Entry.Value.SourceInstanceId == SourceInstanceId && Entry.Value.EffectId == EffectId)
		{
			++SourceCount;
		}
	}
	return SourceCount < Area.MaxActivePerSourceAndEffect;
}

bool UWeaponAreaSubsystem::TryActivateArea(const FVector& Center, const UAreaWeaponEffectDataAsset& Area,
	const FCombatAttackSpec& Snapshot, TSharedPtr<const FWeaponEffectAssetLease> AssetLease)
{
	const FGuid SourceInstanceId = Snapshot.DamageContext.GetSourceInstanceId();
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (!Pool || !CanReserveArea(SourceInstanceId, Area))
	{
		return false;
	}

	// 풀 획득 전에 슬롯을 예약해 재진입에도 상한 적용
	const FGuid AreaId = FGuid::NewGuid();
	ActiveAreas.Add(AreaId, FWeaponAreaSlot{SourceInstanceId, FSoftObjectPath(&Area), {}, 0});
	AWeaponAreaActor* Actor = Cast<AWeaponAreaActor>(Pool->RequestPoolActor(AWeaponAreaActor::StaticClass()));
	FWeaponAreaSlot* Slot = ActiveAreas.Find(AreaId);
	if (!IsValid(Actor) || !Slot)
	{
		ActiveAreas.Remove(AreaId);
		Pool->ReturnPoolActor(Actor);
		return false;
	}

	// 초기화 중 종료 콜백에도 같은 슬롯을 정확히 반환
	const uint32 Generation = Actor->ActivationGeneration;
	Slot->Actor = Actor;
	Slot->Generation = Generation;
	if (!Actor->InitializeArea(AreaId, Center, Area, Snapshot, MoveTemp(AssetLease)))
	{
		ReleaseArea(AreaId, Generation);
		if (IsValid(Actor) && Actor->ActivationGeneration == Generation)
		{
			Pool->ReturnPoolActor(Actor);
		}
		UE_LOG(LogTemp, Verbose, TEXT("[UWeaponAreaSubsystem] [P07][M03][B1] 장판 초기화 실패 및 슬롯 회수 ID=%s"), *AreaId.ToString());
		return false;
	}
	return true;
}

void UWeaponAreaSubsystem::ReleaseArea(FGuid AreaId, uint32 Generation)
{
	if (const FWeaponAreaSlot* Slot = ActiveAreas.Find(AreaId); Slot && Slot->Generation == Generation)
	{
		ActiveAreas.Remove(AreaId);
	}
}

void UWeaponAreaSubsystem::GetActiveAreas(TArray<TWeakObjectPtr<AWeaponAreaActor>>& OutAreas) const
{
	OutAreas.Reset(ActiveAreas.Num());
	for (const TPair<FGuid, FWeaponAreaSlot>& Entry : ActiveAreas)
	{
		if (const AWeaponAreaActor* Actor = Entry.Value.Actor.Get(); Actor && Actor->AreaInstanceId == Entry.Key)
		{
			OutAreas.Add(Entry.Value.Actor);
		}
	}
}
