/**
 * @file BornToEndureGameModeBase.cpp
 * @brief 웨이브 준비와 대기 시간이 완료된 후에만 전투 시간을 진행합니다.
 */
#include "Core/BornToEndureGameModeBase.h"

#include "Actors/EnemySpawnDirector.h"
#include "Actors/Merchant.h"
#include "Actors/MerchantSpawnPoint.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/DefaultPlayerController.h"
#include "Core/MerchantSpawnLocationResolver.h"
#include "Data/EnemyPreparedValues.h"
#include "EngineUtils.h"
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

	// 주기적 상인 스폰이 활성화된 경우 첫 등장 타이머 예약
	GetWorldTimerManager().ClearTimer(MerchantSpawnTimerHandle);
	GetWorldTimerManager().ClearTimer(MerchantDespawnTimerHandle);
	if (MerchantSpawnSettings.bEnablePeriodicMerchant)
	{
		if (MerchantSpawnSettings.bSuppressMapPlacedMerchantsWhenPeriodicEnabled)
		{
			SuppressMapPlacedMerchants();
		}

		const float InitialDelay = FMath::IsFinite(MerchantSpawnSettings.InitialSpawnDelaySeconds)
			? FMath::Max(0.f, MerchantSpawnSettings.InitialSpawnDelaySeconds)
			: FMath::Max(0.1f, MerchantSpawnSettings.SpawnIntervalSeconds);
		if (InitialDelay <= 0.f)
		{
			TrySpawnPeriodicMerchantInternal(true);
		}
		else
		{
			SchedulePeriodicMerchantSpawn(InitialDelay);
		}
	}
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
	GetWorldTimerManager().ClearTimer(MerchantSpawnTimerHandle);
	GetWorldTimerManager().ClearTimer(MerchantDespawnTimerHandle);
	DespawnActiveMerchant(EMerchantDespawnReason::GameEnded);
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

	// 주기적 상인 모드에서는 맵에 고정 배치된 중복 상인을 숨기고 비활성화
	if (MerchantSpawnSettings.bEnablePeriodicMerchant && MerchantSpawnSettings.bSuppressMapPlacedMerchantsWhenPeriodicEnabled)
	{
		SuppressMapPlacedMerchants();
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
	OnMerchantSpawnStateChanged.Clear();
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

bool ABornToEndureGameModeBase::HasActiveSpawnedMerchant() const
{
	return IsValid(ActiveSpawnedMerchant) && !ActiveSpawnedMerchant->IsActorBeingDestroyed();
}

float ABornToEndureGameModeBase::GetMerchantNextSpawnRemaining() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(MerchantSpawnTimerHandle)
		? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(MerchantSpawnTimerHandle))
		: 0.f;
}

float ABornToEndureGameModeBase::GetMerchantActiveRemaining() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(MerchantDespawnTimerHandle)
		? FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(MerchantDespawnTimerHandle))
		: 0.f;
}

void ABornToEndureGameModeBase::SetMerchantSpawnLocationProvider(TSharedPtr<const IMerchantSpawnLocationProvider> Provider)
{
	CustomMerchantLocationProvider = MoveTemp(Provider);
}

void ABornToEndureGameModeBase::ConfigurePeriodicMerchantForTest(const FMerchantSpawnSettings& InSettings)
{
	MerchantSpawnSettings = InSettings;
}

bool ABornToEndureGameModeBase::TrySpawnPeriodicMerchantNow()
{
	if (bEndingPlay || GameState != EGameState::Playing || !MerchantSpawnSettings.bEnablePeriodicMerchant)
	{
		return false;
	}

	GetWorldTimerManager().ClearTimer(MerchantSpawnTimerHandle);
	return TrySpawnPeriodicMerchantInternal(true);
}

void ABornToEndureGameModeBase::SuppressMapPlacedMerchants()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AMerchant> It(World); It; ++It)
	{
		AMerchant* Merchant = *It;
		if (!IsValid(Merchant) || Merchant == ActiveSpawnedMerchant.Get() || Merchant->IsDynamicallySpawned())
		{
			continue;
		}

		// 맵에 미리 배치된 상인은 삭제하지 않고 상호작용과 노출만 차단
		Merchant->SetMerchantAvailable(false);
		for (FConstPlayerControllerIterator PCIt = World->GetPlayerControllerIterator(); PCIt; ++PCIt)
		{
			if (ADefaultPlayerController* Controller = Cast<ADefaultPlayerController>(PCIt->Get()))
			{
				Controller->HandleMerchantDespawned(Merchant, true);
			}
		}
	}
}

void ABornToEndureGameModeBase::SchedulePeriodicMerchantSpawn(float DelaySeconds)
{
	UWorld* World = GetWorld();
	if (bEndingPlay || !World || World->bIsTearingDown || GameState != EGameState::Playing
		|| !MerchantSpawnSettings.bEnablePeriodicMerchant || HasActiveSpawnedMerchant())
	{
		return;
	}

	const float ClampedDelay = FMath::IsFinite(DelaySeconds) ? FMath::Max(0.05f, DelaySeconds) : 40.0f;
	World->GetTimerManager().SetTimer(
		MerchantSpawnTimerHandle,
		this,
		&ABornToEndureGameModeBase::HandleMerchantSpawnTimer,
		ClampedDelay,
		false);
}

void ABornToEndureGameModeBase::HandleMerchantSpawnTimer()
{
	if (bEndingPlay || GameState != EGameState::Playing || !MerchantSpawnSettings.bEnablePeriodicMerchant)
	{
		return;
	}

	TrySpawnPeriodicMerchantInternal(true);
}

void ABornToEndureGameModeBase::HandleMerchantDespawnTimer()
{
	if (bEndingPlay || GameState != EGameState::Playing)
	{
		return;
	}

	DespawnActiveMerchant(EMerchantDespawnReason::DurationExpired);
}

bool ABornToEndureGameModeBase::TrySpawnPeriodicMerchantInternal(bool bScheduleRetryOnFailure)
{
	UWorld* World = GetWorld();
	if (bEndingPlay || !World || World->bIsTearingDown || GameState != EGameState::Playing
		|| !MerchantSpawnSettings.bEnablePeriodicMerchant || HasActiveSpawnedMerchant())
	{
		return false;
	}

	UClass* SpawnClass = MerchantSpawnSettings.MerchantClass.Get();
	if (!SpawnClass)
	{
		SpawnClass = AMerchant::StaticClass();
	}

	// 위치 제공자(커스텀 또는 기본 NavMesh/고정 포인트 선택기)로 유효 위치 탐색
	const FDefaultMerchantSpawnLocationProvider DefaultProvider;
	const IMerchantSpawnLocationProvider& Provider = CustomMerchantLocationProvider.IsValid()
		? *CustomMerchantLocationProvider
		: static_cast<const IMerchantSpawnLocationProvider&>(DefaultProvider);

	const AActor* ReferenceActor = UGameplayStatics::GetPlayerPawn(World, 0);
	FMerchantSpawnCandidateResult Candidate;
	if (!Provider.TryResolveSpawnTransform(*World, MerchantSpawnSettings, ReferenceActor, LastMerchantSpawnPoint.Get(), Candidate)
		|| !Candidate.bFound)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ABornToEndureGameModeBase] 주기적 상인 스폰 위치 탐색 실패 (모드=%d)"),
			static_cast<int32>(MerchantSpawnSettings.LocationMode));
		if (bScheduleRetryOnFailure)
		{
			const float RetryDelay = FMath::IsFinite(MerchantSpawnSettings.RetryDelayOnPlacementFailureSeconds)
				? FMath::Max(0.1f, MerchantSpawnSettings.RetryDelayOnPlacementFailureSeconds)
				: 5.0f;
			SchedulePeriodicMerchantSpawn(RetryDelay);
		}
		return false;
	}

	// 상인 액터 스폰 및 세대·유지 타이머 확정
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AMerchant* SpawnedMerchant = World->SpawnActor<AMerchant>(SpawnClass, Candidate.SpawnTransform, SpawnParams);
	if (!IsValid(SpawnedMerchant))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ABornToEndureGameModeBase] 주기적 상인 스폰 실패: 클래스=%s"), *SpawnClass->GetName());
		if (bScheduleRetryOnFailure)
		{
			const float RetryDelay = FMath::IsFinite(MerchantSpawnSettings.RetryDelayOnPlacementFailureSeconds)
				? FMath::Max(0.1f, MerchantSpawnSettings.RetryDelayOnPlacementFailureSeconds)
				: 5.0f;
			SchedulePeriodicMerchantSpawn(RetryDelay);
		}
		return false;
	}

	++MerchantSpawnGeneration;
	SpawnedMerchant->MarkDynamicallySpawned(MerchantSpawnGeneration);
	ActiveSpawnedMerchant = SpawnedMerchant;
	LastMerchantSpawnPoint = Candidate.SelectedPoint;
	LastMerchantSpawnLocation = Candidate.SpawnTransform.GetLocation();

	const float ActiveDuration = FMath::IsFinite(MerchantSpawnSettings.ActiveDurationSeconds)
		? FMath::Max(0.05f, MerchantSpawnSettings.ActiveDurationSeconds)
		: 25.0f;
	World->GetTimerManager().SetTimer(
		MerchantDespawnTimerHandle,
		this,
		&ABornToEndureGameModeBase::HandleMerchantDespawnTimer,
		ActiveDuration,
		false);

	// 상태 확정 후 구독자 및 안내 배너 알림
	OnMerchantSpawnStateChanged.Broadcast(SpawnedMerchant, true);

	if (MerchantSpawnSettings.bBroadcastAnnouncements)
	{
		FGameAnnouncementData SpawnNotice;
		SpawnNotice.Title = FText::FromString(TEXT("상인 출현"));
		SpawnNotice.Subtitle = FText::FromString(TEXT("전장 어딘가에 떠돌이 상인이 나타났습니다."));
		SpawnNotice.DurationSeconds = 2.5f;
		SpawnNotice.Kind = EGameAnnouncementKind::MerchantEvent;
		BroadcastAnnouncement(SpawnNotice);
	}

	UE_LOG(LogTemp, Display, TEXT("[ABornToEndureGameModeBase] 주기적 상인 스폰 완료 세대=%u 위치=%s 유지=%.1f초"),
		MerchantSpawnGeneration, *Candidate.SpawnTransform.GetLocation().ToCompactString(), ActiveDuration);
	return true;
}

bool ABornToEndureGameModeBase::DespawnActiveMerchant(EMerchantDespawnReason Reason)
{
	if (bDespawningMerchant)
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		World->GetTimerManager().ClearTimer(MerchantDespawnTimerHandle);
	}

	AMerchant* Target = ActiveSpawnedMerchant.Get();
	if (!Target)
	{
		return false;
	}

	// 콜백 재진입과 중복 상호작용을 막기 위해 상태 먼저 확정
	TGuardValue<bool> DespawnGuard(bDespawningMerchant, true);
	ActiveSpawnedMerchant = nullptr;

	if (IsValid(Target))
	{
		Target->BeginDespawn();
	}

	const bool bRestoreInput = (Reason != EMerchantDespawnReason::GameEnded && !bEndingPlay && GameState == EGameState::Playing);
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ADefaultPlayerController* Controller = Cast<ADefaultPlayerController>(It->Get()))
			{
				Controller->HandleMerchantDespawned(Target, bRestoreInput);
			}
		}
	}

	if (!bEndingPlay && World && !World->bIsTearingDown)
	{
		OnMerchantSpawnStateChanged.Broadcast(Target, false);
	}

	if (IsValid(Target) && !Target->IsActorBeingDestroyed())
	{
		Target->Destroy();
	}

	// 정상 진행 중 만료·수동 퇴장·외부 파괴 시 다음 등장 간격 예약
	if (!bEndingPlay && GameState == EGameState::Playing && MerchantSpawnSettings.bEnablePeriodicMerchant
		&& Reason != EMerchantDespawnReason::GameEnded)
	{
		if (Reason == EMerchantDespawnReason::DurationExpired && MerchantSpawnSettings.bBroadcastAnnouncements)
		{
			FGameAnnouncementData DespawnNotice;
			DespawnNotice.Title = FText::FromString(TEXT("상인 퇴장"));
			DespawnNotice.Subtitle = FText::FromString(TEXT("떠돌이 상인이 자리를 떠났습니다."));
			DespawnNotice.DurationSeconds = 2.0f;
			DespawnNotice.Kind = EGameAnnouncementKind::MerchantEvent;
			BroadcastAnnouncement(DespawnNotice);
		}

		const float NextInterval = FMath::IsFinite(MerchantSpawnSettings.SpawnIntervalSeconds)
			? FMath::Max(0.1f, MerchantSpawnSettings.SpawnIntervalSeconds)
			: 40.0f;
		SchedulePeriodicMerchantSpawn(NextInterval);
	}

	UE_LOG(LogTemp, Display, TEXT("[ABornToEndureGameModeBase] 주기적 상인 퇴장 완료 사유=%d"), static_cast<int32>(Reason));
	return true;
}

void ABornToEndureGameModeBase::HandleMerchantActorEndPlay(AMerchant* MerchantActor)
{
	if (!MerchantActor || bDespawningMerchant || ActiveSpawnedMerchant.Get() != MerchantActor)
	{
		return;
	}

	DespawnActiveMerchant(bEndingPlay || GameState != EGameState::Playing
		? EMerchantDespawnReason::GameEnded
		: EMerchantDespawnReason::ExternalDestruction);
}
