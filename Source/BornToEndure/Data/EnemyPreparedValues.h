/**
 * @file EnemyPreparedValues.h
 * @brief 웨이브 준비 입력과 활성화에 사용할 적별 유효 값입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/DataTableRow/SpawnEnemyDataRow.h"

struct FWaveDifficultyValues;
struct FCurveTableRowHandle;

struct FEnemyPreparedValues
{
	float Health = 0.f;
	float Attack = 0.f;
	float Defense = 0.f;
	float Speed = 0.f;
	float ContactInterval = 0.f;
	float ContactReach = 0.f;
	FGameplayTag ContactElement;
	TArray<FEnemyElementResistanceEntry> Resistances;
	float RewardExp = 0.f;
	int32 RewardGold = 0;
	int32 BonusGoldAmount = 0;
	float BonusGoldChance = 0.f;
	bool bSwift = false;

	/** 행 검증 뒤 난이도와 독립 Swift 시드로 활성화 값을 계산합니다. 실패 시 출력 불변. */
	static bool TryResolve(const FEnemyDataRow& Row, const FWaveDifficultyValues& Difficulty, int32 SwiftSeed,
		FEnemyPreparedValues& OutValues);
};

struct FEnemyWaveChoice
{
	FEnemyDataRow Definition;
	double CumulativeWeight = 0.0;
};

struct FEnemyPreparedWave
{
	FSpawnEnemyDataRow Settings;
	TArray<FEnemyWaveChoice> Choices;

	/** 요청한 콘텐츠 행을 찾습니다. 마지막 행 선언은 이후 웨이브에도 적용됩니다. */
	static const FSpawnEnemyDataRow* FindWaveRow(const UDataTable& SpawnTable, int32 WaveNumber,
		bool& bOutHasExplicitFinal);

	/** 양 끝 키에 고정하여 난이도 곡선을 평가합니다. */
	static bool TrySampleDifficulty(const FCurveTableRowHandle& Handle, int32 WaveNumber, float& OutValue);

	/** 전체 행과 가중치를 확인한 뒤 테이블을 참조하지 않는 스냅샷을 출력합니다. */
	static bool TryResolve(const FSpawnEnemyDataRow& Wave, const UDataTable& EnemyTable,
		FEnemyPreparedWave& OutWave, FString& OutError);

	/** 호출자가 소유한 스폰 RNG에서 한 번 추첨합니다. */
	const FEnemyWaveChoice* Choose(FRandomStream& Random) const;
};
