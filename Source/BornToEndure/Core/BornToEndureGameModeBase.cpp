/**
 * @file BornToEndureGameModeBase.cpp
 * @brief 웨이브 준비와 대기 시간이 완료된 후에만 전투 시간을 진행합니다.
 */
#include "Core/BornToEndureGameModeBase.h"

#include "Actors/EnemySpawnDirector.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/EnemyPreparedValues.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

void ABornToEndureGameModeBase::StartGame()
{
	if (GameState == EGameState::Playing)
	{
		return;
	}
	CurrentWave = 1;
	EnemyRewardRunId = FGuid::NewGuid();
	EnemyRewardRecipient.Reset();
	GameState = EGameState::Playing;
	StartPlayTime = GetWorld()->GetTimeSeconds();
	PrepareWave(false);
}

bool ABornToEndureGameModeBase::RegisterEnemyRewardRecipient(UPlayerExperienceComponent& Experience)
{
	if (GameState != EGameState::Playing || (EnemyRewardRecipient.IsValid() && EnemyRewardRecipient.Get() != &Experience))
	{
		return false;
	}
	EnemyRewardRecipient = &Experience;
	Experience.BeginEnemyRewardRun(EnemyRewardRunId);
	return true;
}

void ABornToEndureGameModeBase::EndGame()
{
	GameState = EGameState::GameOver;
	bWarmupComplete = false;
	bWaveActive = false;
	if (UPlayerExperienceComponent* Experience = EnemyRewardRecipient.Get())
	{
		Experience->EndEnemyRewardRun(EnemyRewardRunId);
	}
	GetWorldTimerManager().ClearTimer(WaveTimerHandle);
	if (IsValid(EnemySpawnDirector))
	{
		EnemySpawnDirector->StopWeaveSpawning();
		EnemySpawnDirector->KillAllEnemies();
	}
}

void ABornToEndureGameModeBase::PrepareWave(bool bSkipWarmup)
{
	GetWorldTimerManager().ClearTimer(WaveTimerHandle);
	bWaveActive = false;
	bWarmupComplete = bSkipWarmup;
	SetSpawnEnemies();
	if (!bWarmupComplete)
	{
		GetWorldTimerManager().SetTimer(WaveTimerHandle, this, &ABornToEndureGameModeBase::StartWave, 10.f, false);
	}
	TryStartPreparedWave();
}

void ABornToEndureGameModeBase::StartWave()
{
	if (GameState == EGameState::Playing && !bWaveActive)
	{
		GetWorldTimerManager().ClearTimer(WaveTimerHandle);
		bWarmupComplete = true;
		TryStartPreparedWave();
	}
}

void ABornToEndureGameModeBase::OnEnemyWavePrepared(const AEnemySpawnDirector& Director)
{
	if (&Director == EnemySpawnDirector.Get())
	{
		TryStartPreparedWave();
	}
}

void ABornToEndureGameModeBase::TryStartPreparedWave()
{
	if (GameState != EGameState::Playing || bWaveActive || !bWarmupComplete || !IsValid(EnemySpawnDirector))
	{
		return;
	}
	const float Duration = EnemySpawnDirector->GetPreparedDuration(CurrentWave);
	if (Duration <= 0.f)
	{
		return;
	}

	// 첫 스폰 시도 전에 웨이브 시계와 진행 상태 확정
	bWaveActive = true;
	GetWorldTimerManager().SetTimer(WaveTimerHandle, this, &ABornToEndureGameModeBase::EndWave, Duration, false);
	EnemySpawnDirector->StartWeaveSpawning();
}

void ABornToEndureGameModeBase::EndWave()
{
	if (GameState == EGameState::Playing && bWaveActive)
	{
		AdvanceWave(false);
	}
}

void ABornToEndureGameModeBase::AdvanceWave(bool bSkipWarmup)
{
	if (CurrentWave == MAX_int32)
	{
		EndGame();
		return;
	}
	++CurrentWave;
	PrepareWave(bSkipWarmup);
}

bool ABornToEndureGameModeBase::CanSkipToNextWave() const
{
	return GameState == EGameState::Playing && IsValid(EnemySpawnDirector) && (bWaveActive || !bWarmupComplete);
}

bool ABornToEndureGameModeBase::SkipToNextWave()
{
	if (!CanSkipToNextWave())
	{
		return false;
	}
	if (bWaveActive)
	{
		AdvanceWave(true);
	}
	else
	{
		StartWave();
	}
	return true;
}

void ABornToEndureGameModeBase::SetSpawnEnemies()
{
	if (!IsValid(EnemySpawnDirector))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ABornToEndureGameModeBase] 스폰 디렉터 누락"));
		return;
	}

	// 잘못된 다음 요청이 이전 웨이브 준비를 이어받지 않도록 취소
	EnemySpawnDirector->StopWeaveSpawning();
	bool bHasExplicitFinal = false;
	const FSpawnEnemyDataRow* Row = EnemySpawnDirector->FindWaveRow(CurrentWave, bHasExplicitFinal);
	if (!Row || !UpdateWaveDifficulty(bHasExplicitFinal))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ABornToEndureGameModeBase] 웨이브 행 또는 난이도 거부 웨이브=%d"), CurrentWave);
		return;
	}
	EnemySpawnDirector->SetSpawnEnemies(CurrentWave, *Row, CurrentDifficulty);
}

void ABornToEndureGameModeBase::BeginPlay()
{
	Super::BeginPlay();
	CurrentWave = 1;
	StartPlayTime = 0.0;
	GameState = EGameState::WatingToStart;
	EnemySpawnDirector = Cast<AEnemySpawnDirector>(UGameplayStatics::GetActorOfClass(this, AEnemySpawnDirector::StaticClass()));
	if (APlayerCharacter* Player = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		BoundPlayerHealth = Player->GetPlayerHealthComp();
		if (UPlayerHealthComponent* Health = BoundPlayerHealth.Get())
		{
			Health->OnPlayerDeath.AddUObject(this, &ABornToEndureGameModeBase::EndGame);
		}
	}
}

void ABornToEndureGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UPlayerHealthComponent* Health = BoundPlayerHealth.Get())
	{
		Health->OnPlayerDeath.RemoveAll(this);
	}
	EndGame();
	Super::EndPlay(EndPlayReason);
}

bool ABornToEndureGameModeBase::UpdateWaveDifficulty(bool bRequireAllCurves)
{
	FWaveDifficultyValues Next;
	const auto Sample = [this, bRequireAllCurves](const FCurveTableRowHandle& Handle, float& Value)
	{
		return (!bRequireAllCurves && Handle.IsNull())
			|| FEnemyPreparedWave::TrySampleDifficulty(Handle, CurrentWave, Value);
	};
	if (!Sample(HealthCurve, Next.HealthMultiplier) || Next.HealthMultiplier <= 0.f
		|| !Sample(AttackCurve, Next.AttackMultiplier) || !Sample(DefenseCurve, Next.DefenseMultiplier)
		|| !Sample(SpeedCurve, Next.SpeedMultiplier) || !Sample(ExpCurve, Next.ExpMultiplier)
		|| !Sample(GoldCurve, Next.GoldMultiplier))
	{
		return false;
	}
	CurrentDifficulty = Next;
	return true;
}
