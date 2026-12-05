/**
 * @file EnemySpawner.cpp
 * @brief 풀에서 받은 적의 데이터와 위치 및 보상 등록을 마친 뒤 전투를 허용합니다.
 */
#include "Item/EnemySpawner.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "NavigationSystem.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "Component/PlayerExperienceComponent.h"
#include "Character/Player/PlayerCharacter.h"
#include "Engine/DataTable.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "PlayerState/CombatPlayerState.h"
#include "Core/BornToEndureGameModeBase.h"

AEnemySpawner::AEnemySpawner()
{
    PrimaryActorTick.bCanEverTick = false;
}

void AEnemySpawner::StartWeaveSpawning(const FEnemyDataRow* EnemyDataRow, const FWaveDifficultyValues& DifficultyValues)
{
	CachedEnemyDataRow = EnemyDataRow;
	CurrentDifficulty = DifficultyValues;

	UWorld* World = GetWorld();
	if (!World) return;

	// 스폰 시작
	World->GetTimerManager().SetTimer(
		SpawnTimerHandle,
		this,
		&AEnemySpawner::SpawnEnemy,
		SpawnInterval,
		true
	);
}

void AEnemySpawner::StopWeaveSpawning()
{
	UWorld* World = GetWorld();
	if (!World) return;

	// 스폰 중지
	World->GetTimerManager().ClearTimer(SpawnTimerHandle);
}

void AEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SpawnTimerHandle);
    Super::EndPlay(EndPlayReason);
}

void AEnemySpawner::SpawnEnemy()
{
    // 최대 적 수 초과 시 스킵
    if (GetActiveEnemyCount() >= MaxActiveEnemies) return;

    UWorld* World = GetWorld();
    if (!World) return;
    UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
    if (!Pool) return;

    FVector SpawnLocation;
    if (!GetRandomSpawnLocation(SpawnLocation)) return;

	if (!CachedEnemyDataRow)
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ACombatPlayerState* PS = PC ? PC->GetPlayerState<ACombatPlayerState>() : nullptr;
	UPlayerExperienceComponent* XP = PS ? PS->FindComponentByClass<UPlayerExperienceComponent>() : nullptr;
	if (!XP)
	{
		return;
	}
	AActor* Actor = Pool->RequestPoolActor(EnemyClass);
	if (!Actor)
	{
		return;
	}
	ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Actor);
	if (!Enemy || !Enemy->TryInitializeEnemy(*CachedEnemyDataRow, CurrentDifficulty))
	{
		Pool->ReturnPoolActor(Actor);
		UE_LOG(LogTemp, Warning, TEXT("[AEnemySpawner] [P03][SpawnEnemy] 초기화 실패 후보 회수"));
		return;
	}
	const uint32 SpawnGeneration = Enemy->GetActivationGeneration();
	Enemy->SetOwningSpawner(this);
	if (!Enemy->SetActorLocationAndRotation(SpawnLocation, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics))
	{
		Pool->ReturnPoolActor(Enemy);
		return;
	}
	XP->RegisterEnemyPayload(Enemy);
	if (!Enemy->MarkEnemyCombatReady())
	{
		if (Enemy->GetActivationGeneration() == SpawnGeneration)
		{
			Pool->ReturnPoolActor(Enemy);
		}
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("[AEnemySpawner] [P03][SpawnEnemy] 스폰 준비 완료 적=%s 세대=%u"), *Enemy->GetName(), SpawnGeneration);

}

bool AEnemySpawner::GetRandomSpawnLocation(FVector& OutLocation) const
{
    UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!NavSys) return false;

    FNavLocation NavLocation;
    const bool bFound = NavSys->GetRandomReachablePointInRadius(GetActorLocation(), SpawnRadius, NavLocation);

    if (bFound)
    {
        OutLocation = NavLocation.Location;
    }
    return bFound;
}

int32 AEnemySpawner::GetActiveEnemyCount() const
{
    UWorld* World = GetWorld();
    if (!World) return 0;
    UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
    if (!Pool) return 0;

    int32 Total, Active, Inactive;
    Pool->GetPoolStats(EnemyClass, Total, Active, Inactive);
    return Active;
}
