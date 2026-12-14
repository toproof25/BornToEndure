/**
* @file BornToEndureGameModeBase.h
* @brief BornToEndure의 게임 플레이를 관리하는 GameModeBase 클래스
*/

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Engine/CurveTable.h"

#include "BornToEndureGameModeBase.generated.h"

class AEnemySpawnDirector;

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

UCLASS()
class BORNTOENDURE_API ABornToEndureGameModeBase : public AGameModeBase
{
	GENERATED_BODY()
	
public:

	void StartGame();
	void EndGame();

	void StartWave();
	void EndWave();
	bool SkipToNextWave();
	bool CanSkipToNextWave() const;
	const FGuid& GetEnemyRewardRunId() const { return EnemyRewardRunId; }
	bool RegisterEnemyRewardRecipient(class UPlayerExperienceComponent& Experience);

	/** 현재 요청의 준비가 끝났을 때 웨이브 시작 조건을 다시 확인합니다. */
	void OnEnemyWavePrepared(const AEnemySpawnDirector& Director);

	void SetSpawnEnemies();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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

	void PrepareWave(bool bSkipWarmup);
	void AdvanceWave(bool bSkipWarmup);
	void TryStartPreparedWave();

	FTimerHandle WaveTimerHandle;

	bool UpdateWaveDifficulty(bool bRequireAllCurves);

public:

	int32 GetCurrentWave() const { return CurrentWave; }
	EGameState GetGameState() const { return GameState; }
	double GetStartPlayTime() const { return StartPlayTime; }
	const FTimerHandle& GetWaveTimerHandle() const { return WaveTimerHandle; }
	const FWaveDifficultyValues& GetCurrentWaveDifficulty() const { return CurrentDifficulty; }

};
