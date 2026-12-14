/**
 * @file EnemyPreparedValues.cpp
 * @brief 스폰 가중치, 난이도와 강화 적용 결과의 유효성을 확인합니다.
 */
#include "Data/EnemyPreparedValues.h"

#include "Combat/CombatDamageMath.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Curves/RealCurve.h"

bool FEnemyPreparedValues::TryResolve(const FEnemyDataRow& Row, const FWaveDifficultyValues& Difficulty,
	int32 SwiftSeed, FEnemyPreparedValues& OutValues)
{
	// 기본 행은 준비 단계에서 검증하며, 배율 적용 결과도 활성화 전 확인
	const FRandomStream SwiftRandom(SwiftSeed);
	const bool bSwift = SwiftRandom.GetFraction() < Row.SwiftChance;
	const double Health = static_cast<double>(Row.Health) * Difficulty.HealthMultiplier;
	const double Attack = static_cast<double>(Row.AttackPower) * Difficulty.AttackMultiplier;
	const double Defense = static_cast<double>(Row.DefensePower) * Difficulty.DefenseMultiplier;
	const double Speed = static_cast<double>(Row.MovementSpeed) * Difficulty.SpeedMultiplier
		* (bSwift ? Row.SwiftSpeedMultiplier : 1.f);
	const double Interval = static_cast<double>(Row.ContactInterval) * (bSwift ? Row.SwiftCooldownMultiplier : 1.f);
	const double Exp = static_cast<double>(Row.RewardExp) * Difficulty.ExpMultiplier;
	const double Gold = static_cast<double>(Row.RewardGold) * Difficulty.GoldMultiplier
		* (bSwift ? Row.SwiftGoldMultiplier : 1.f);
	const auto FitsFloat = [](double Value) { return FMath::IsFinite(Value) && Value >= 0.0 && Value <= MAX_flt; };
	if (!FitsFloat(Health) || static_cast<float>(Health) <= 0.f || !FitsFloat(Attack) || !FitsFloat(Defense)
		|| !FitsFloat(Speed) || !FitsFloat(Interval) || static_cast<float>(Interval) <= 0.f || !FitsFloat(Exp)
		|| !FMath::IsFinite(Gold) || Gold < 0.0 || FMath::FloorToDouble(Gold) > MAX_int32)
	{
		return false;
	}

	// 최종 보상에만 내림 적용
	OutValues.Health = static_cast<float>(Health);
	OutValues.Attack = static_cast<float>(Attack);
	OutValues.Defense = static_cast<float>(Defense);
	OutValues.Speed = static_cast<float>(Speed);
	OutValues.ContactInterval = static_cast<float>(Interval);
	OutValues.ContactReach = Row.ContactReach;
	OutValues.ContactElement = BTECombatDamage::NormalizeElement(Row.ContactElement);
	OutValues.Resistances = Row.ElementResistances;
	OutValues.RewardExp = static_cast<float>(Exp);
	OutValues.RewardGold = FMath::FloorToInt32(Gold);
	OutValues.BonusGoldAmount = Row.BonusGoldAmount;
	OutValues.BonusGoldChance = Row.BonusGoldChance;
	OutValues.bSwift = bSwift;
	return true;
}

bool FEnemyPreparedWave::TryResolve(const FSpawnEnemyDataRow& Wave, const UDataTable& EnemyTable,
	FEnemyPreparedWave& OutWave, FString& OutError)
{
	OutError.Reset();
	if (!FMath::IsFinite(Wave.WaveDuration) || Wave.WaveDuration <= 0.f || !FMath::IsFinite(Wave.SpawnInterval)
		|| Wave.SpawnInterval <= 0.f || Wave.MaxAliveEnemies <= 0 || Wave.Enemies.IsEmpty()
		|| EnemyTable.GetRowStruct() != FEnemyDataRow::StaticStruct())
	{
		OutError = TEXT("웨이브 시간, 최대 적 수 또는 적 행 구조 오류");
		return false;
	}

	// 공유 테이블의 주소를 보관하지 않고 유효한 행만 복사
	FEnemyPreparedWave Prepared;
	Prepared.Settings = Wave;
	TSet<FName> Seen;
	double TotalWeight = 0.0;
	for (const FEnemySpawnEntry& Entry : Wave.Enemies)
	{
		const double NextWeight = TotalWeight + Entry.Weight;
		if (!FMath::IsFinite(NextWeight) || NextWeight <= TotalWeight || Seen.Contains(Entry.EnemyRowName))
		{
			OutError = FString::Printf(TEXT("중복 적 행 또는 가중치 오류: %s"), *Entry.EnemyRowName.ToString());
			return false;
		}
		const FEnemyDataRow* Row = EnemyTable.FindRow<FEnemyDataRow>(Entry.EnemyRowName, TEXT("EnemyWave"), false);
		if (!Row)
		{
			OutError = FString::Printf(TEXT("웨이브 적 행 누락: %s"), *Entry.EnemyRowName.ToString());
			return false;
		}
		if (!Row->ValidateForWave(Entry.EnemyRowName, OutError))
		{
			OutError = Entry.EnemyRowName.ToString() + TEXT(": ") + OutError;
			return false;
		}
		Seen.Add(Entry.EnemyRowName);
		TotalWeight = NextWeight;
		Prepared.Choices.Add({*Row, TotalWeight});
	}
	OutWave = MoveTemp(Prepared);
	return true;
}

const FEnemyWaveChoice* FEnemyPreparedWave::Choose(FRandomStream& Random) const
{
	if (Choices.IsEmpty())
	{
		return nullptr;
	}

	const double Pick = Random.GetFraction() * Choices.Last().CumulativeWeight;
	for (const FEnemyWaveChoice& Choice : Choices)
	{
		if (Pick < Choice.CumulativeWeight)
		{
			return &Choice;
		}
	}
	return &Choices.Last();
}

const FSpawnEnemyDataRow* FEnemyPreparedWave::FindWaveRow(const UDataTable& SpawnTable, int32 WaveNumber,
	bool& bOutHasExplicitFinal)
{
	bOutHasExplicitFinal = false;
	if (WaveNumber <= 0 || SpawnTable.GetRowStruct() != FSpawnEnemyDataRow::StaticStruct())
	{
		return nullptr;
	}

	// 마지막 마커가 붙은 행은 정규 웨이브 키 하나만 허용
	int32 FinalNumber = 0;
	int32 LastAuthoredNumber = 0;
	for (const FName RowName : SpawnTable.GetRowNames())
	{
		const FSpawnEnemyDataRow* Row = SpawnTable.FindRow<FSpawnEnemyDataRow>(RowName, TEXT("EnemyWave"), false);
		const FString Key = RowName.ToString();
		int32 Number = 0;
		const bool bWaveKey = Key.StartsWith(TEXT("Wave_"))
			&& LexTryParseString(Number, *Key.RightChop(5)) && Number > 0
			&& Key == FString::Printf(TEXT("Wave_%02d"), Number);
		if (Row && Row->bFinalWave)
		{
			if (!bWaveKey || FinalNumber != 0)
			{
				return nullptr;
			}
			FinalNumber = Number;
		}
		if (bWaveKey)
		{
			LastAuthoredNumber = FMath::Max(LastAuthoredNumber, Number);
		}
	}
	if (FinalNumber != 0 && FinalNumber != LastAuthoredNumber)
	{
		return nullptr;
	}

	bOutHasExplicitFinal = FinalNumber != 0;
	const int32 ContentNumber = bOutHasExplicitFinal ? FMath::Min(WaveNumber, FinalNumber) : WaveNumber;
	const FName ContentKey(*FString::Printf(TEXT("Wave_%02d"), ContentNumber));
	return SpawnTable.FindRow<FSpawnEnemyDataRow>(ContentKey, TEXT("EnemyWave"), false);
}

bool FEnemyPreparedWave::TrySampleDifficulty(const FCurveTableRowHandle& Handle, int32 WaveNumber, float& OutValue)
{
	const FRealCurve* Curve = Handle.GetCurve(TEXT("EnemyWave"), false);
	if (!Curve || !Curve->HasAnyData())
	{
		return false;
	}
	float MinTime = 0.f;
	float MaxTime = 0.f;
	Curve->GetTimeRange(MinTime, MaxTime);
	if (!FMath::IsFinite(MinTime) || !FMath::IsFinite(MaxTime))
	{
		return false;
	}

	const float Value = Curve->Eval(FMath::Clamp(static_cast<float>(WaveNumber), MinTime, MaxTime));
	if (!FMath::IsFinite(Value) || Value < 0.f)
	{
		return false;
	}
	OutValue = Value;
	return true;
}
