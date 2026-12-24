/**
 * @file EnemySpawnDirector.cpp
 * @brief 현재 웨이브의 데이터와 번들을 확인하고 한 주기로 활성 슬롯을 배정합니다.
 */
#include "Actors/EnemySpawnDirector.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Data/EnemyDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Item/EnemySpawner.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "TimerManager.h"

AEnemySpawnDirector::AEnemySpawnDirector()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AEnemySpawnDirector::BeginPlay()
{
	Super::BeginPlay();
	TArray<AActor*> Points;
	UGameplayStatics::GetAllActorsOfClass(this, AEnemySpawner::StaticClass(), Points);
	Points.Sort([](const AActor& Left, const AActor& Right)
	{
		return Left.GetFName().LexicalLess(Right.GetFName());
	});
	for (AActor* Point : Points)
	{
		SpawnPoints.Add(CastChecked<AEnemySpawner>(Point));
	}
	if (EnemyClass && EnemyClass->IsChildOf(ABaseEnemyCharacter::StaticClass()))
	{
		if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
		{
			Pool->InitializePoolForClass(EnemyClass, 32);
			bOwnsPool = true;
		}
	}
}

void AEnemySpawnDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopWeaveSpawning();
	KillAllEnemies();
	if (bOwnsPool)
	{
		if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
		{
			Pool->RemovePoolActor(EnemyClass);
		}
		bOwnsPool = false;
	}
	Super::EndPlay(EndPlayReason);
}

const FSpawnEnemyDataRow* AEnemySpawnDirector::FindWaveRow(int32 WaveNumber, bool& bOutHasExplicitFinal) const
{
	return SpawnEnemyDataTable ? FEnemyPreparedWave::FindWaveRow(*SpawnEnemyDataTable, WaveNumber, bOutHasExplicitFinal) : nullptr;
}

void AEnemySpawnDirector::SetSpawnEnemies(int32 WaveNumber, const FSpawnEnemyDataRow& Row,
	const FWaveDifficultyValues& Difficulty)
{
	StopWeaveSpawning();
	FString Error;
	if (!bOwnsPool || SpawnPoints.IsEmpty() || !EnemyDataTable
		|| !FEnemyPreparedWave::TryResolve(Row, *EnemyDataTable, PendingWave, Error))
	{
		UE_LOG(LogTemp, Warning, TEXT("[AEnemySpawnDirector] 웨이브 준비 거부 웨이브=%d 원인=%s"), WaveNumber, *Error);
		return;
	}

	// 모든 필수 외형을 한 손잡이로 준비하고, 변경된 요청의 콜백은 폐기
	UAssetManager& Assets = UAssetManager::Get();
	TArray<FSoftObjectPath> Paths;
	for (const FEnemyWaveChoice& Choice : PendingWave.Choices)
	{
		TArray<FSoftObjectPath> DefinitionPaths;
		FEnemyPreparedValues Values;
		FEnemyDataRow ValidationRow = Choice.Definition;
		ValidationRow.SwiftChance = 0.f;
		const bool bBaseValid = FEnemyPreparedValues::TryResolve(ValidationRow, Difficulty, 0, Values);
		ValidationRow.SwiftChance = 1.f;
		if (!bBaseValid || (Choice.Definition.SwiftChance > 0.f
			&& !FEnemyPreparedValues::TryResolve(ValidationRow, Difficulty, 0, Values))
			|| !Assets.GetPrimaryAssetLoadList(DefinitionPaths, Choice.Definition.EnemyPrimaryDataAsset,
				{FName(TEXT("Game"))}, false) || DefinitionPaths.IsEmpty())
		{
			UE_LOG(LogTemp, Warning, TEXT("[AEnemySpawnDirector] 준비 값 또는 에셋 경로 거부 적=%s"), *Choice.Definition.EnemyID.ToString());
			PendingWave = {};
			return;
		}
		for (const FSoftObjectPath& Path : DefinitionPaths)
		{
			Paths.AddUnique(Path);
		}
	}
	PreparedDifficulty = Difficulty;
	bool bHasFinal = false;
	FindWaveRow(WaveNumber, bHasFinal);
	PendingAssets = Assets.GetStreamableManager().RequestAsyncLoad(Paths,
		FStreamableDelegate::CreateUObject(this, &AEnemySpawnDirector::OnEnemyAssetsLoaded,
			PreparationGeneration, WaveNumber, bHasFinal));
	if (!PendingAssets)
	{
		PendingWave = {};
		UE_LOG(LogTemp, Warning, TEXT("[AEnemySpawnDirector] 웨이브 번들 요청 실패 웨이브=%d"), WaveNumber);
	}
}

void AEnemySpawnDirector::OnEnemyAssetsLoaded(uint64 Generation, int32 WaveNumber, bool bRequireWalk)
{
	if (Generation != PreparationGeneration || !PendingAssets || IsActorBeingDestroyed())
	{
		return;
	}

	UAssetManager& Assets = UAssetManager::Get();
	TArray<FSoftObjectPath> OptionalCuePaths;
	for (const FEnemyWaveChoice& Choice : PendingWave.Choices)
	{
		const FPrimaryAssetId& Id = Choice.Definition.EnemyPrimaryDataAsset;
		const UEnemyDataAsset* Definition = Cast<UEnemyDataAsset>(Assets.GetPrimaryAssetPath(Id).ResolveObject());
		FString Error;
		if (!Definition || Definition->GetPrimaryAssetId() != Id || !Definition->ValidatePreparedPresentation(bRequireWalk, Error))
		{
			UE_LOG(LogTemp, Warning, TEXT("[AEnemySpawnDirector] 적 Game 번들 준비 실패 ID=%s 원인=%s"), *Id.ToString(), *Error);
			PendingWave = {};
			PendingAssets.Reset();
			return;
		}
		Definition->AppendOptionalCuePaths(OptionalCuePaths);
	}
	PreparedAssets = MoveTemp(PendingAssets);
	// 적 피격·사망 선택 연출은 웨이브 준비를 막지 않고 별도 비차단 핸들로 유지
	if (OptionalCueAssets)
	{
		if (OptionalCueAssets->IsLoadingInProgress())
		{
			OptionalCueAssets->CancelHandle();
		}
		OptionalCueAssets.Reset();
	}
	if (!OptionalCuePaths.IsEmpty())
	{
		OptionalCueAssets = Assets.GetStreamableManager().RequestAsyncLoad(MoveTemp(OptionalCuePaths));
	}
	PreparedWave = MoveTemp(PendingWave);
	PreparedWaveNumber = WaveNumber;
	AttemptOrdinal = 0;
	SpawnRandom.Initialize(static_cast<int32>(HashCombineFast(GetTypeHash(SpawnSeed), GetTypeHash(WaveNumber))));
	if (ABornToEndureGameModeBase* Mode = GetWorld()->GetAuthGameMode<ABornToEndureGameModeBase>())
	{
		Mode->OnEnemyWavePrepared(*this);
	}
}

float AEnemySpawnDirector::GetPreparedDuration(int32 WaveNumber) const
{
	return PreparedAssets && WaveNumber == PreparedWaveNumber ? PreparedWave.Settings.WaveDuration : 0.f;
}

void AEnemySpawnDirector::StartWeaveSpawning()
{
	if (PreparedAssets && !GetWorldTimerManager().TimerExists(SpawnTimer))
	{
		GetWorldTimerManager().SetTimer(SpawnTimer, this, &AEnemySpawnDirector::AttemptSpawn,
			PreparedWave.Settings.SpawnInterval, FTimerManagerTimerParameters{.bLoop = true, .bMaxOncePerFrame = true});
	}
}

void AEnemySpawnDirector::StopWeaveSpawning()
{
	++PreparationGeneration;
	GetWorldTimerManager().ClearTimer(SpawnTimer);
	if (PendingAssets)
	{
		PendingAssets->CancelHandle();
	}
	PendingAssets.Reset();
	PreparedAssets.Reset();
	if (OptionalCueAssets)
	{
		if (OptionalCueAssets->IsLoadingInProgress())
		{
			OptionalCueAssets->CancelHandle();
		}
		OptionalCueAssets.Reset();
	}
	PendingWave = {};
	PreparedWave = {};
	PreparedWaveNumber = 0;
}

void AEnemySpawnDirector::AttemptSpawn()
{
	for (auto Entry = LiveEnemies.CreateIterator(); Entry; ++Entry)
	{
		const ABaseEnemyCharacter* Enemy = Entry.Key().Get();
		if (!Enemy || !Enemy->IsActiveEnemyGeneration(Entry.Value()))
		{
			Entry.RemoveCurrent();
		}
	}
	if (!PreparedAssets || SpawnPoints.IsEmpty() || LiveEnemies.Num() + Reservations >= PreparedWave.Settings.MaxAliveEnemies)
	{
		return;
	}

	// 활성화 콜백 전 슬롯 예약. 준비 세대가 바뀌면 현재 후보만 회수
	const FEnemyWaveChoice* Choice = PreparedWave.Choose(SpawnRandom);
	const uint32 Ordinal = ++AttemptOrdinal;
	const uint64 Generation = PreparationGeneration;
	const int32 SwiftSeed = static_cast<int32>(HashCombineFast(HashCombineFast(GetTypeHash(SpawnSeed),
		GetTypeHash(PreparedWaveNumber)), GetTypeHash(Ordinal)));
	FEnemyPreparedValues Values;
	if (!Choice || !FEnemyPreparedValues::TryResolve(Choice->Definition, PreparedDifficulty, SwiftSeed, Values))
	{
		return;
	}
	const FPrimaryAssetId Id = Choice->Definition.EnemyPrimaryDataAsset;
	const TSharedPtr<FStreamableHandle> AssetLease = PreparedAssets;
	AEnemySpawner* Point = SpawnPoints[NextSpawnPoint].Get();
	NextSpawnPoint = (NextSpawnPoint + 1) % SpawnPoints.Num();
	if (!Point)
	{
		return;
	}
	++Reservations;
	bool bTransferred = false;
	ON_SCOPE_EXIT
	{
		if (!bTransferred)
		{
			--Reservations;
		}
	};

	const int32 BonusSeed = static_cast<int32>(HashCombineFast(GetTypeHash(SwiftSeed), 0x4f1bbcdcu));
	ABaseEnemyCharacter* Enemy = Point->PrepareSpawn(EnemyClass, Id, Values, AssetLease, BonusSeed);
	if (!IsValid(Enemy))
	{
		return;
	}
	const uint32 Life = Enemy->GetActivationGeneration();
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (Generation != PreparationGeneration || !Enemy->IsActiveEnemyGeneration(Life))
	{
		if (Pool && Enemy->IsActiveEnemyGeneration(Life))
		{
			Pool->ReturnPoolActor(Enemy);
		}
		return;
	}
	LiveEnemies.Add(Enemy, Life);
	--Reservations;
	bTransferred = true;
	if (!Enemy->MarkEnemyCombatReady() && IsValid(Enemy) && Enemy->IsActiveEnemyGeneration(Life) && Pool)
	{
		Pool->ReturnPoolActor(Enemy);
	}
}

void AEnemySpawnDirector::KillAllEnemies()
{
	// 반환 콜백과 겹치지 않도록 소유 목록을 먼저 분리
	TMap<TWeakObjectPtr<ABaseEnemyCharacter>, uint32> Retiring = MoveTemp(LiveEnemies);
	if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		for (const auto& Entry : Retiring)
		{
			ABaseEnemyCharacter* Enemy = Entry.Key.Get();
			if (Enemy && Enemy->IsActiveEnemyGeneration(Entry.Value))
			{
				Pool->ReturnPoolActor(Enemy);
			}
		}
	}
}
