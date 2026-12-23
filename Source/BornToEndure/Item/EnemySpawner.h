/**
 * @file EnemySpawner.h
 * @brief 적 스포너 클래스 정의
 * @author toproof (kmnlmn123@gmail.com)
 * @date 2026-04-27
 * @details
 * - 디렉터가 선택한 적의 배치와 풀 초기화만 담당
 */


#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/PrimaryAssetId.h"

#include "EnemySpawner.generated.h"

struct FEnemyPreparedValues;
struct FStreamableHandle;
class ABaseEnemyCharacter;

UCLASS()
class BORNTOENDURE_API AEnemySpawner : public AActor
{
	GENERATED_BODY()
	
public:	
	AEnemySpawner();

	/** 배치와 준비만 진행합니다. 디렉터가 현재 활성 세대를 등록한 후 충돌을 켭니다. */
	ABaseEnemyCharacter* PrepareSpawn(TSubclassOf<AActor> SpawnClass, const FPrimaryAssetId& DefinitionId,
		const FEnemyPreparedValues& Values, const TSharedPtr<FStreamableHandle>& AssetLease, int32 BonusSeed);

private:
	// 기존 배치 에셋이 보유한 필드. 클래스와 주기는 디렉터에서 결정.
	UPROPERTY(EditAnywhere, Category = "Spawner")
	TSubclassOf<AActor> EnemyClass;

	UPROPERTY(EditAnywhere, Category = "Spawner", meta = (ClampMin = "100.0"))
	float SpawnRadius = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Spawner", meta = (ClampMin = "0.1"))
	float SpawnInterval = 2.f;

	UPROPERTY(EditAnywhere, Category = "Spawner")
	int32 MaxActiveEnemies = 30;

	UPROPERTY(EditAnywhere, Category = "Spawner")
	int32 PoolSize = 50;

	bool FindSpawnLocation(const ABaseEnemyCharacter& Defaults, FVector& OutLocation) const;
};
