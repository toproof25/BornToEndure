/**
 * @file ObjectPoolSubsystem.cpp
 * @brief Actor 클래스별 공유 풀의 생성과 참조 수 기반 해제를 처리합니다.
 */
#include "Subsystem/ObjectPoolSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Interface/Poolable.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Item/Projectile/BaseProjectile.h"

DEFINE_LOG_CATEGORY(LogObjectPoolSubsystem);

UWorld* UObjectPoolSubsystem::GetWorldChecked()
{
    UWorld* World = GetWorld();
    check(World);
    return World;
}

void UObjectPoolSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
}

void UObjectPoolSubsystem::InitializePoolForClass(TSubclassOf<AActor> ActorClass, int32 PoolSize)
{
    if (!ActorClass) return;

    UWorld* World = GetWorldChecked();


    // AActor를 부모 클래스로 두기에 각 자식 클래스별로 관리할 수 있도록 사용
    UClass* ClassKey = ActorClass.Get();
	const int32 Before = GetPoolUseCount(ActorClass);
	UsePoolCount.FindOrAdd(ClassKey)++;
	RetiringPoolClasses.Remove(ClassKey);

    // 이미 존재하면 무시
	if (ActorPools.Contains(ClassKey))
	{
		UE_LOG(LogObjectPoolSubsystem, Display, TEXT("[UObjectPoolSubsystem] [P01][InitializePoolForClass] 공유 등록 클래스=%s 참조=%d→%d Actor=%d"),
			*ClassKey->GetName(), Before, GetPoolUseCount(ActorClass), ActorPools.FindChecked(ClassKey).Num());
		return;
	}

    PoolSizes.Add(ClassKey, PoolSize);
    TArray<AActor*>& Pool = ActorPools.FindOrAdd(ClassKey);

    for (int32 i = 0; i < PoolSize; ++i)
    {
        // 발사체 스폰 후 비활성화
        AActor* PoolActor = World->SpawnActor<AActor>(ClassKey, FVector::ZeroVector, FRotator::ZeroRotator);
        if (PoolActor)
        {
            if (IPoolable* Poolable = Cast<IPoolable>(PoolActor))
            {
                Poolable->Execute_DeactivateActor(PoolActor);
                Pool.Add(PoolActor);
            }
        }
    }

    UE_LOG(LogObjectPoolSubsystem, Display, TEXT("[UObjectPoolSubsystem] [P01][InitializePoolForClass] 신규 등록 클래스=%s 참조=%d→%d Actor=%d"),
		*ClassKey->GetName(), Before, GetPoolUseCount(ActorClass), Pool.Num());
}

bool UObjectPoolSubsystem::IsAvailableForReuse(const AActor* Actor)
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || !Actor->IsHidden())
	{
		return false;
	}
	const ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Actor);
	return !Enemy || (!Enemy->IsPoolTransitionBlocked() && !Enemy->bEnemyActive);
}

AActor* UObjectPoolSubsystem::RequestPoolActor(TSubclassOf<AActor> ActorClass)
{
    if (ActorClass == nullptr || RetiringPoolClasses.Contains(ActorClass))
	{
		return nullptr;
	}


    UClass* ClassKey = ActorClass.Get();

    // 요청한 발사체가 풀에 존재하는지 확인 (PoolPtr은 배열의 시작 포인터가됨)
    TArray<AActor*>* PoolPtr = ActorPools.Find(ClassKey);
    if (!PoolPtr)
    {
        UE_LOG(LogObjectPoolSubsystem, Warning, TEXT("Requested UObjectPoolSubsystem Class not found in Pool: %s"), *ClassKey->GetName());
        return nullptr;
    }

    // 요청한 발사체 중 비활성화된 발사체를 활성화 하고 반환
    for (AActor* PoolActor : *PoolPtr)
    {
        if (IsAvailableForReuse(PoolActor))
        {
            if (IPoolable* Poolable = Cast<IPoolable>(PoolActor))
            {
				Poolable->Execute_ActivateActor(PoolActor);
				if (!IsValid(PoolActor) || PoolActor->IsActorBeingDestroyed())
				{
					return nullptr;
				}
                UE_LOG(LogObjectPoolSubsystem, Display, TEXT("Requested UObjectPoolSubsystem from Pool: %s"), *ClassKey->GetName());
                return PoolActor;
            }
        }
    }

    // 발사체가 없으면 추가 생성 ( 스폰 -> 활성화 -> 바로 반환 )
    UWorld* World = GetWorldChecked();

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AActor* PoolActor = World->SpawnActor<AActor>(ClassKey, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    if (PoolActor)
    {
		// 스폰 콜백이 클래스 풀을 제거하거나 변경한 경우 원래 배열 포인터는 무효입니다.
		TArray<AActor*>* CurrentPool = ActorPools.Find(ClassKey);
		if (!CurrentPool || RetiringPoolClasses.Contains(ClassKey))
		{
			PoolActor->Destroy();
			return nullptr;
		}
		CurrentPool->Add(PoolActor);

        // 풀 크기 갱신
        int32* SizePtr = PoolSizes.Find(ClassKey);
        if (SizePtr)
        {
            (*SizePtr)++;
        }

        if (IPoolable* Poolable = Cast<IPoolable>(PoolActor))
        {
            Poolable->Execute_ActivateActor(PoolActor);
            UE_LOG(LogObjectPoolSubsystem, Display, TEXT("No available UObjectPoolSubsystem, spawned new one for Class: %s"), *ClassKey->GetName());
            return PoolActor;
        }
    }
    else
    {
		UE_LOG(LogObjectPoolSubsystem, Error, TEXT("Failed to spawn new UObjectPoolSubsystem for Class: %s"), *ClassKey->GetName());
    }

    return nullptr;

}

void UObjectPoolSubsystem::ReturnPoolActor(AActor* PoolActor)
{
	if (!IsValid(PoolActor) || PoolActor->IsActorBeingDestroyed())
	{
		return;
	}
	if (ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(PoolActor))
	{
		if (Enemy->DeferPoolReturn() || Enemy->bPoolTransitionInProgress || !Enemy->bEnemyActive)
		{
			return;
		}
	}
	else if (PoolActor->IsHidden())
	{
		return;
	}
	const TSubclassOf<AActor> Class = PoolActor->GetClass();
	if (PoolActor->GetClass()->ImplementsInterface(UPoolable::StaticClass()))
	{
		IPoolable::Execute_DeactivateActor(PoolActor);
	}
	if (RetiringPoolClasses.Contains(Class))
	{
		CleanupReleasedPool(Class);
	}
}

void UObjectPoolSubsystem::RemovePoolActor(TSubclassOf<AActor> ActorClass)
{
	if (!ActorClass) { return; }
	int32* Count = UsePoolCount.Find(ActorClass);
	if (!Count || *Count <= 0) { return; }
	--*Count;
	UE_LOG(LogObjectPoolSubsystem, Display, TEXT("[UObjectPoolSubsystem] [P03][RemovePoolActor] 임대 해제 클래스=%s 남은참조=%d"), *ActorClass->GetName(), *Count);
	if (*Count > 0) { return; }
	if (ActorClass->IsChildOf(ABaseProjectile::StaticClass()))
	{
		RetiringPoolClasses.Add(ActorClass);
		CleanupReleasedPool(ActorClass);
		return;
	}
	const TArray<AActor*> Snapshot = ActorPools.FindRef(ActorClass);
	ActorPools.Remove(ActorClass);
	PoolSizes.Remove(ActorClass);
	UsePoolCount.Remove(ActorClass);
	for (AActor* Actor : Snapshot)
	{
		if (IsValid(Actor)) { Actor->Destroy(); }
	}
}

void UObjectPoolSubsystem::CleanupReleasedPool(TSubclassOf<AActor> ActorClass)
{
	if (!RetiringPoolClasses.Contains(ActorClass)) { return; }
	const TArray<AActor*> Snapshot = ActorPools.FindRef(ActorClass);
	for (AActor* Actor : Snapshot)
	{
		if (!RetiringPoolClasses.Contains(ActorClass)) { return; }
		if (!IsValid(Actor) || Actor->IsHidden())
		{
			if (TArray<AActor*>* Members = ActorPools.Find(ActorClass)) { Members->Remove(Actor); }
			if (IsValid(Actor)) { Actor->Destroy(); }
		}
	}
	if (!RetiringPoolClasses.Contains(ActorClass)) { return; }
	const TArray<AActor*>* Remaining = ActorPools.Find(ActorClass);
	const int32 Active = Remaining ? Remaining->Num() : 0;
	if (Active == 0)
	{
		ActorPools.Remove(ActorClass);
		PoolSizes.Remove(ActorClass);
		UsePoolCount.Remove(ActorClass);
		RetiringPoolClasses.Remove(ActorClass);
	}
	UE_LOG(LogObjectPoolSubsystem, Display, TEXT("[UObjectPoolSubsystem] [P03][CleanupReleasedPool] 반환 대기 정리 클래스=%s 활성잔류=%d 풀유지=%d"), *ActorClass->GetName(), Active, ActorPools.Contains(ActorClass));
}

int32 UObjectPoolSubsystem::GetPoolUseCount(TSubclassOf<AActor> ActorClass) const
{
	return UsePoolCount.FindRef(ActorClass);
}

void UObjectPoolSubsystem::GetPoolStats(TSubclassOf<AActor> ActorClass, int32& OutTotal, int32& OutActive, int32& OutInactive) const
{
    OutTotal = 0;
    OutActive = 0;
    OutInactive = 0;

    if (!ActorClass) return;

    UClass* ClassKey = ActorClass.Get();

    if (const TArray<AActor*>* PoolPtr = ActorPools.Find(ClassKey))
    {
        OutTotal = PoolPtr->Num();

        for (AActor* Projectile : *PoolPtr)
        {
            // IsHidden()이 true면 풀에서 대기 중, false면 월드에서 날아가고 있는 상태
            if (IsAvailableForReuse(Projectile))
            {
                OutInactive++;
            }
            else
            {
                OutActive++;
            }
        }
    }
}
