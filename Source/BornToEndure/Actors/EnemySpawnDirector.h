/**
 * @file EnemySpawnDirector.h
 * @brief 웨이브 준비 수명, 공용 스폰 주기와 활성 세대 수를 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/EnemyPreparedValues.h"

#include "EnemySpawnDirector.generated.h"

class ABaseEnemyCharacter;
class AEnemySpawner;
struct FStreamableHandle;

UCLASS()
class BORNTOENDURE_API AEnemySpawnDirector : public AActor
{
	GENERATED_BODY()

public:
	AEnemySpawnDirector();

	const FSpawnEnemyDataRow* FindWaveRow(int32 WaveNumber, bool& bOutHasExplicitFinal) const;
	void SetSpawnEnemies(int32 WaveNumber, const FSpawnEnemyDataRow& Row, const FWaveDifficultyValues& Difficulty);
	float GetPreparedDuration(int32 WaveNumber) const;
	void StartWeaveSpawning();
	void StopWeaveSpawning();
	void KillAllEnemies();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FEnemyLifecycleTestAccess;
#endif

	UPROPERTY(EditAnywhere)
	TObjectPtr<UDataTable> SpawnEnemyDataTable;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UDataTable> EnemyDataTable;

	UPROPERTY(EditAnywhere, Category = "Enemy")
	TSubclassOf<AActor> EnemyClass;

	UPROPERTY(EditAnywhere, Category = "Enemy")
	int32 SpawnSeed = 41771;

	TArray<TWeakObjectPtr<AEnemySpawner>> SpawnPoints;
	TMap<TWeakObjectPtr<ABaseEnemyCharacter>, uint32> LiveEnemies;
	FEnemyPreparedWave PendingWave;
	FEnemyPreparedWave PreparedWave;
	FWaveDifficultyValues PreparedDifficulty;
	TSharedPtr<FStreamableHandle> PendingAssets;
	TSharedPtr<FStreamableHandle> PreparedAssets;
	/** 웨이브 준비 완료 후 비차단으로 유지하는 적 피격·사망 선택 연출 핸들입니다. */
	TSharedPtr<FStreamableHandle> OptionalCueAssets;
	FTimerHandle SpawnTimer;
	FRandomStream SpawnRandom;
	uint64 PreparationGeneration = 0;
	uint32 AttemptOrdinal = 0;
	int32 PreparedWaveNumber = 0;
	int32 Reservations = 0;
	int32 NextSpawnPoint = 0;
	bool bOwnsPool = false;

	void OnEnemyAssetsLoaded(uint64 Generation, int32 WaveNumber, bool bRequireWalk);
	void AttemptSpawn();
};
