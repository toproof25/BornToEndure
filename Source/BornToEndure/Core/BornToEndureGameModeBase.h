/**
* @file BornToEndureGameModeBase.h
* @brief BornToEndure의 게임 플레이를 관리하는 GameModeBase 클래스
*/

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/CurveTable.h"
#include "Core/MerchantSpawnTypes.h"

#include "BornToEndureGameModeBase.generated.h"

class AEnemySpawnDirector;
class AMerchant;
class AMerchantSpawnPoint;

UENUM(BlueprintType)
enum EGameState : uint8
{
	// 게임 시작 전 상태, 시작 상태, 게임 오버 상태, 퍼즈 상태에 대한 열거형 정의
	WatingToStart UMETA(DisplayName = "WaitingToStart"),
	Playing UMETA(DisplayName = "Playing"),
	Paused UMETA(DisplayName = "Paused"),
	GameOver UMETA(DisplayName = "GameOver")

};

USTRUCT(BlueprintType)
struct FWaveDifficultyValues
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	float HealthMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly)
	float GoldMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly)
	float ExpMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly)
	float AttackMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly)
	float DefenseMultiplier = 1.0f;

	UPROPERTY(BlueprintReadOnly)
	float SpeedMultiplier = 1.0f;
};

UENUM(BlueprintType)
enum class EGameAnnouncementKind : uint8
{
	GameStart UMETA(DisplayName = "GameStart"),
	WaveStart UMETA(DisplayName = "WaveStart"),
	MerchantEvent UMETA(DisplayName = "MerchantEvent"),
	BossWarning UMETA(DisplayName = "BossWarning"),
	Generic UMETA(DisplayName = "Generic")
};

USTRUCT(BlueprintType)
struct BORNTOENDURE_API FGameAnnouncementData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Announcement")
	FText Title;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Announcement")
	FText Subtitle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Announcement", meta = (ClampMin = "0.25"))
	float DurationSeconds = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Announcement")
	EGameAnnouncementKind Kind = EGameAnnouncementKind::Generic;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnGameAnnouncement, const FGameAnnouncementData&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnMerchantSpawnStateChanged, AMerchant*, bool);

UCLASS()
class BORNTOENDURE_API ABornToEndureGameModeBase : public AGameModeBase
{
	GENERATED_BODY()
	
public:

	FOnGameAnnouncement OnGameAnnouncement;
	FOnMerchantSpawnStateChanged OnMerchantSpawnStateChanged;

	void StartGame();
	void EndGame();

	void StartWave();
	void EndWave();
	bool SkipToNextWave();
	bool CanSkipToNextWave() const;
	const FGuid& GetEnemyRewardRunId() const { return EnemyRewardRunId; }
	bool RegisterEnemyRewardRecipient(class UPlayerExperienceComponent& Experience);

	/** 게임 시작·웨이브·상점·보스 등 공용 안내 배너 이벤트를 전파합니다. */
	void BroadcastAnnouncement(const FGameAnnouncementData& Data);

	/** 현재 요청의 준비가 끝났을 때 웨이브 시작 조건을 다시 확인합니다. */
	void OnEnemyWavePrepared(const AEnemySpawnDirector& Director);

	void SetSpawnEnemies();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** true이면 전투 맵 진입 후 PreStartDelaySeconds 경과 시 자동으로 게임을 시작합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GameFlow")
	bool bAutoStartGameOnBeginPlay = false;

	/** 맵 진입 후 자동 시작까지의 대기 시간(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GameFlow", meta = (ClampMin = "0.0"))
	float PreStartDelaySeconds = 3.0f;

	/** 각 웨이브 시작 전 준비 대기 시간(초)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GameFlow", meta = (ClampMin = "0.0"))
	float WaveWarmupSeconds = 10.0f;

	/** 주기적 상인 스폰·퇴장 및 위치 선택 설정입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Merchant")
	FMerchantSpawnSettings MerchantSpawnSettings;

private:

	int32 CurrentWave;
	EGameState GameState;
	double StartPlayTime;
	//double CurrentPlayTime;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle HealthCurve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle GoldCurve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle ExpCurve;

	FWaveDifficultyValues CurrentDifficulty;

	UPROPERTY(Transient)
	TObjectPtr<AEnemySpawnDirector> EnemySpawnDirector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle AttackCurve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle DefenseCurve;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Wave|Difficulty", meta = (AllowPrivateAccess = "true"))
	FCurveTableRowHandle SpeedCurve;

	TWeakObjectPtr<class UPlayerHealthComponent> BoundPlayerHealth;
	FGuid EnemyRewardRunId;
	TWeakObjectPtr<class UPlayerExperienceComponent> EnemyRewardRecipient;
	bool bWarmupComplete = false;
	bool bWaveActive = false;
	bool bEndingPlay = false;

	UPROPERTY(Transient)
	TObjectPtr<AMerchant> ActiveSpawnedMerchant;

	TWeakObjectPtr<AMerchantSpawnPoint> LastMerchantSpawnPoint;
	TSharedPtr<const IMerchantSpawnLocationProvider> CustomMerchantLocationProvider;
	uint32 MerchantSpawnGeneration = 0;
	FVector LastMerchantSpawnLocation = FVector::ZeroVector;
	bool bDespawningMerchant = false;

	void HandlePreStartCountdownComplete();
	void PrepareWave(bool bSkipWarmup);
	void AdvanceWave(bool bSkipWarmup);
	void TryStartPreparedWave();

	void SuppressMapPlacedMerchants();
	void SchedulePeriodicMerchantSpawn(float DelaySeconds);
	void HandleMerchantSpawnTimer();
	void HandleMerchantDespawnTimer();
	bool TrySpawnPeriodicMerchantInternal(bool bScheduleRetryOnFailure);

	FTimerHandle PreStartTimerHandle;
	FTimerHandle WaveTimerHandle;
	FTimerHandle MerchantSpawnTimerHandle;
	FTimerHandle MerchantDespawnTimerHandle;

	bool UpdateWaveDifficulty(bool bRequireAllCurves);

public:

	int32 GetCurrentWave() const { return CurrentWave; }
	EGameState GetGameState() const { return GameState; }
	double GetStartPlayTime() const { return StartPlayTime; }
	const FTimerHandle& GetWaveTimerHandle() const { return WaveTimerHandle; }
	const FWaveDifficultyValues& GetCurrentWaveDifficulty() const { return CurrentDifficulty; }
	bool IsWaveActive() const { return bWaveActive; }
	bool IsPreStartCountdownActive() const;
	float GetPreStartCountdownRemaining() const;
	void ConfigureAutoStartForTest(bool bAutoStart, float DelaySeconds)
	{
		bAutoStartGameOnBeginPlay = bAutoStart;
		PreStartDelaySeconds = FMath::Max(0.f, DelaySeconds);
	}

	/** 주기적 상인 스폰이 활성화되었는지 반환합니다. */
	bool IsPeriodicMerchantEnabled() const { return MerchantSpawnSettings.bEnablePeriodicMerchant; }

	/** 현재 동적으로 스폰되어 활성화된 상인을 반환합니다. */
	AMerchant* GetActiveSpawnedMerchant() const { return ActiveSpawnedMerchant.Get(); }

	bool HasActiveSpawnedMerchant() const;
	float GetMerchantNextSpawnRemaining() const;
	float GetMerchantActiveRemaining() const;
	uint32 GetMerchantSpawnGeneration() const { return MerchantSpawnGeneration; }
	const FVector& GetLastMerchantSpawnLocation() const { return LastMerchantSpawnLocation; }
	const FMerchantSpawnSettings& GetMerchantSpawnSettings() const { return MerchantSpawnSettings; }

	/** Playing 상태에서 즉시 상인을 스폰합니다. 이미 활성 상인이 있으면 false를 반환합니다. */
	bool TrySpawnPeriodicMerchantNow();

	/** 현재 동적 스폰된 상인을 안전하게 퇴장시킵니다. */
	bool DespawnActiveMerchant(EMerchantDespawnReason Reason = EMerchantDespawnReason::ManualDebug);

	/** 동적 상인이 외부에서 파괴될 때 GameMode 상태를 복구합니다. */
	void HandleMerchantActorEndPlay(AMerchant* MerchantActor);

	/** 테스트 또는 향후 커스텀 맵 전략을 위해 상인 위치 제공자를 교체합니다. */
	void SetMerchantSpawnLocationProvider(TSharedPtr<const IMerchantSpawnLocationProvider> Provider);

	/** 테스트용으로 주기적 상인 설정을 적용합니다. */
	void ConfigurePeriodicMerchantForTest(const FMerchantSpawnSettings& InSettings);

};
