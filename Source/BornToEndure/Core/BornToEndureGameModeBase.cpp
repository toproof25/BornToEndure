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
	if (bEndingPlay || GameState == EGameState::Playing)
	{
		return;
	}

	// 자동 시작 카운트다운 정리 후 첫 웨이브 준비
	GetWorldTimerManager().ClearTimer(PreStartTimerHandle);
	CurrentWave = 1;
	EnemyRewardRunId = FGuid::NewGuid();
	EnemyRewardRecipient.Reset();
	GameState = EGameState::Playing;
	StartPlayTime = GetWorld()->GetTimeSeconds();

	FGameAnnouncementData StartNotice;
	StartNotice.Title = FText::FromString(TEXT("게임 시작"));
	StartNotice.Subtitle = FText::FromString(TEXT("적 웨이브가 곧 시작됩니다."));
	StartNotice.DurationSeconds = 2.5f;
	StartNotice.Kind = EGameAnnouncementKind::GameStart;
	BroadcastAnnouncement(StartNotice);

	PrepareWave(false);
}

void ABornToEndureGameModeBase::BroadcastAnnouncement(const FGameAnnouncementData& Data)
{
	const UWorld* World = GetWorld();
	if (bEndingPlay || !World || World->bIsTearingDown || Data.Title.IsEmpty())
	{
		return;
	}

	OnGameAnnouncement.Broadcast(Data);
}

void ABornToEndureGameModeBase::HandlePreStartCountdownComplete()
{
	if (!bEndingPlay && GameState == EGameState::WatingToStart)
	{
		StartGame();
	}
}

bool ABornToEndureGameModeBase::IsPreStartCountdownActive() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(PreStartTimerHandle);
}

float ABornToEndureGameModeBase::GetPreStartCountdownRemaining() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(PreStartTimerHandle)
		? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(PreStartTimerHandle))
		: 0.f;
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
	GetWorldTimerManager().ClearTimer(PreStartTimerHandle);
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
	const float EffectiveWarmup = FMath::IsFinite(WaveWarmupSeconds) ? FMath::Max(0.f, WaveWarmupSeconds) : 10.f;
	bWarmupComplete = bSkipWarmup || EffectiveWarmup <= 0.f;
	SetSpawnEnemies();
	if (!bWarmupComplete)
	{
		GetWorldTimerManager().SetTimer(WaveTimerHandle, this, &ABornToEndureGameModeBase::StartWave, EffectiveWarmup, false);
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

	FGameAnnouncementData WaveNotice;
	WaveNotice.Title = FText::FromString(FString::Printf(TEXT("WAVE %d 시작"), CurrentWave));
	WaveNotice.DurationSeconds = 2.0f;
	WaveNotice.Kind = EGameAnnouncementKind::WaveStart;
	BroadcastAnnouncement(WaveNotice);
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
	bEndingPlay = false;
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

	// 설정된 경우 맵 진입 후 카운트다운으로 자동 시작
	if (bAutoStartGameOnBeginPlay)
	{
		const float Delay = FMath::IsFinite(PreStartDelaySeconds) ? FMath::Max(0.f, PreStartDelaySeconds) : 0.f;
		if (Delay <= 0.f)
		{
			StartGame();
		}
		else
		{
			GetWorldTimerManager().SetTimer(PreStartTimerHandle, this,
				&ABornToEndureGameModeBase::HandlePreStartCountdownComplete, Delay, false);
		}
	}
}

void ABornToEndureGameModeBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	OnGameAnnouncement.Clear();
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
