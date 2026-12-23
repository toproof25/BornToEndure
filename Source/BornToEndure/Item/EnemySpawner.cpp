/**
 * @file EnemySpawner.cpp
 * @brief 준비된 적을 이동 가능한 위치에 배치하고 보상 수신자를 등록합니다.
 */
#include "Item/EnemySpawner.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "PlayerState/CombatPlayerState.h"
#include "Subsystem/ObjectPoolSubsystem.h"

AEnemySpawner::AEnemySpawner()
{
	PrimaryActorTick.bCanEverTick = false;
}

ABaseEnemyCharacter* AEnemySpawner::PrepareSpawn(TSubclassOf<AActor> SpawnClass, const FPrimaryAssetId& DefinitionId,
	const FEnemyPreparedValues& Values, const TSharedPtr<FStreamableHandle>& AssetLease, int32 BonusSeed)
{
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	ABornToEndureGameModeBase* Mode = World ? World->GetAuthGameMode<ABornToEndureGameModeBase>() : nullptr;
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	ACombatPlayerState* State = PC ? PC->GetPlayerState<ACombatPlayerState>() : nullptr;
	UPlayerExperienceComponent* Experience = State ? State->FindComponentByClass<UPlayerExperienceComponent>() : nullptr;
	const ABaseEnemyCharacter* Defaults = Cast<ABaseEnemyCharacter>(SpawnClass.GetDefaultObject());
	FVector Location;
	if (!Pool || !Mode || !Experience || !Defaults || !FindSpawnLocation(*Defaults, Location))
	{
		return nullptr;
	}

	// 충돌이 꺼진 현재 풀 수명만 준비하고 실패 시 그대로 회수
	ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Pool->RequestPoolActor(SpawnClass));
	if (!IsValid(Enemy))
	{
		return nullptr;
	}
	const uint32 Life = Enemy->GetActivationGeneration();
	if (!Enemy->TryInitializePreparedEnemy(DefinitionId, Values, AssetLease, BonusSeed) || !IsValid(Enemy)
		|| !Enemy->IsActiveEnemyGeneration(Life) || !IsValid(Experience)
		|| !Enemy->SetActorLocationAndRotation(Location, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics)
		|| !IsValid(Enemy) || !Enemy->IsActiveEnemyGeneration(Life))
	{
		if (IsValid(Enemy) && Enemy->IsActiveEnemyGeneration(Life))
		{
			Pool->ReturnPoolActor(Enemy);
		}
		return nullptr;
	}
	Enemy->SetOwningSpawner(this);
	if (!IsValid(Mode) || !Mode->RegisterEnemyRewardRecipient(*Experience)
		|| !Enemy->RegisterPreparedReward(*Experience, Mode->GetEnemyRewardRunId()))
	{
		Pool->ReturnPoolActor(Enemy);
		return nullptr;
	}
	return Enemy;
}

bool AEnemySpawner::FindSpawnLocation(const ABaseEnemyCharacter& Defaults, FVector& OutLocation) const
{
	UWorld* World = GetWorld();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	const UCapsuleComponent* Capsule = Defaults.GetCapsuleComponent();
	if (!Navigation || !Capsule || !FMath::IsFinite(SpawnRadius) || SpawnRadius <= 0.f)
	{
		return false;
	}
	FNavLocation NavOrigin;
	FNavLocation Floor;
	if (!Navigation->ProjectPointToNavigation(GetActorLocation(), NavOrigin)
		|| !Navigation->GetRandomReachablePointInRadius(NavOrigin.Location, SpawnRadius, Floor))
	{
		return false;
	}

	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Center = Floor.Location + FVector(0.0, 0.0, HalfHeight + 2.0);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight);
	// BP의 Custom 충돌도 포함하도록 실제 캡슐 채널과 응답 사용
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemySpawnPlacement), false, this);
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	if (World->OverlapBlockingTestByChannel(Center, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Query, Responses))
	{
		return false;
	}
	OutLocation = Center;
	return true;
}
