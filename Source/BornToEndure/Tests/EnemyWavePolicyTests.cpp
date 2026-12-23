/**
 * @file EnemyWavePolicyTests.cpp
 * @brief 적 웨이브 마이그레이션 기본값과 준비 계산을 확인합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Core/BornToEndureGameModeBase.h"
#include "Data/EnemyDataAsset.h"
#include "Data/EnemyPreparedValues.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemyWavePolicyTest, "BornToEndure.Enemy.WavePolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemyWavePolicyTest::RunTest(const FString& Parameters)
{
	// 구형 에셋에서 신설 필드가 비어 있는 경우의 기본값
	const FEnemyDataRow Legacy;
	const FSpawnEnemyDataRow LegacyWave;
	const UEnemyDataAsset* Defaults = GetDefault<UEnemyDataAsset>();
	TestFalse(TEXT("Legacy wave does not declare a terminal row"), LegacyWave.bFinalWave);
	TestEqual(TEXT("Legacy wave interval"), LegacyWave.SpawnInterval, 1.f);
	TestEqual(TEXT("Legacy contact interval"), Legacy.ContactInterval, 3.f);
	TestEqual(TEXT("Legacy contact reach"), Legacy.ContactReach, 12.f);
	TestTrue(TEXT("Legacy presentation offset is identity"), Defaults->MeshOffset.Equals(FTransform::Identity));
	TestTrue(TEXT("Legacy walk is optional"), Defaults->WalkAnimation.IsNull());

	FEnemyDataRow Row = Legacy;
	Row.EnemyID = TEXT("Slime");
	Row.EnemyPrimaryDataAsset = FPrimaryAssetId(FPrimaryAssetType(TEXT("EnemyData")), TEXT("Slime"));
	Row.Health = 40.f;
	Row.AttackPower = 10.f;
	Row.DefensePower = 20.f;
	Row.MovementSpeed = 280.f;
	Row.RewardExp = 1.5f;
	Row.RewardGold = 3;
	FString Error;
	TestTrue(TEXT("Legacy new-field defaults allow a typed wave row"), Row.ValidateForWave(Row.EnemyID, Error));

	FWaveDifficultyValues Difficulty;
	Difficulty.AttackMultiplier = 2.f;
	Difficulty.DefenseMultiplier = 1.5f;
	Difficulty.ExpMultiplier = 1.5f;
	Difficulty.GoldMultiplier = 1.25f;
	FEnemyPreparedValues Prepared;
	TestTrue(TEXT("Resolve legacy row"), FEnemyPreparedValues::TryResolve(Row, Difficulty, 42, Prepared));
	TestFalse(TEXT("Legacy life has no enhancement"), Prepared.bSwift);
	TestEqual(TEXT("Legacy life has no bonus"), Prepared.BonusGoldChance, 0.f);
	TestEqual(TEXT("Missing element is Normal"), Prepared.ContactElement.GetTagName(), FName(TEXT("Combat.Element.Normal")));
	TestEqual(TEXT("Attack curve applied"), Prepared.Attack, 20.f);
	TestEqual(TEXT("Defense curve applied"), Prepared.Defense, 30.f);
	TestEqual(TEXT("XP retains fractions"), Prepared.RewardExp, 2.25f);

	// 강화 전에는 골드를 내림하지 않음
	Row.SwiftChance = 1.f;
	TestTrue(TEXT("Resolve forced Swift"), FEnemyPreparedValues::TryResolve(Row, Difficulty, 42, Prepared));
	TestTrue(TEXT("Chance 1 always enhances"), Prepared.bSwift);
	TestEqual(TEXT("Gold floored after Swift"), Prepared.RewardGold, 7);
	TestEqual(TEXT("Swift speed"), Prepared.Speed, 350.f);
	TestTrue(TEXT("Swift cooldown"), FMath::IsNearlyEqual(Prepared.ContactInterval, 2.4f));
	Difficulty.GoldMultiplier = MAX_flt;
	TestFalse(TEXT("Reject gold overflow"), FEnemyPreparedValues::TryResolve(Row, Difficulty, 42, Prepared));
	TestEqual(TEXT("Rejected change preserves prior result"), Prepared.RewardGold, 7);

	// 복사한 행과 호출자 시드의 독립성 검증
	TStrongObjectPtr<UDataTable> Table(NewObject<UDataTable>());
	Table->RowStruct = FEnemyDataRow::StaticStruct();
	Table->AddRow(Row.EnemyID, Row);
	FEnemyDataRow Alternate = Row;
	Alternate.EnemyID = TEXT("Cactus");
	Table->AddRow(Alternate.EnemyID, Alternate);
	FSpawnEnemyDataRow Wave;
	Wave.Enemies = {{Row.EnemyID, 1.f}, {Alternate.EnemyID, 3.f}};
	FEnemyPreparedWave Snapshot;
	if (!TestTrue(TEXT("Resolve valid weighted wave"), FEnemyPreparedWave::TryResolve(Wave, *Table, Snapshot, Error)))
	{
		return false;
	}
	Table->RemoveRow(Row.EnemyID);
	TestEqual(TEXT("Snapshot keeps independent row copy"), Snapshot.Choices[0].Definition.Health, 40.f);
	Table->AddRow(Row.EnemyID, Row);
	FRandomStream Random(307);
	FRandomStream SameSeed(307);
	int32 AlternateDraws = 0;
	for (int32 Index = 0; Index < 128; ++Index)
	{
		const FEnemyWaveChoice* Chosen = Snapshot.Choose(Random);
		TestTrue(TEXT("Weighted selection is repeatable"), Chosen == Snapshot.Choose(SameSeed));
		AlternateDraws += Chosen->Definition.EnemyID == Alternate.EnemyID ? 1 : 0;
	}
	TestTrue(TEXT("Heavier row is selected more often"), AlternateDraws > 64 && AlternateDraws < 128);
	Wave.Enemies[1].EnemyRowName = Row.EnemyID;
	TestFalse(TEXT("Reject duplicate wave entry"), FEnemyPreparedWave::TryResolve(Wave, *Table, Snapshot, Error));
	Wave.Enemies[1].EnemyRowName = TEXT("Missing");
	TestFalse(TEXT("Reject missing row"), FEnemyPreparedWave::TryResolve(Wave, *Table, Snapshot, Error));
	Wave.Enemies[1].Weight = 0.f;
	TestFalse(TEXT("Reject zero weight"), FEnemyPreparedWave::TryResolve(Wave, *Table, Snapshot, Error));
	TestEqual(TEXT("Rejected wave preserves prior result"), Snapshot.Choices.Num(), 2);
	Table.Reset();

	TStrongObjectPtr<UDataTable> Waves(NewObject<UDataTable>());
	Waves->RowStruct = FSpawnEnemyDataRow::StaticStruct();
	Waves->AddRow(TEXT("Wave_01"), LegacyWave);
	bool bHasFinal = false;
	TestNull(TEXT("Legacy missing wave cannot reuse cached content"), FEnemyPreparedWave::FindWaveRow(*Waves, 2, bHasFinal));
	Wave.bFinalWave = true;
	Waves->AddRow(TEXT("Wave_03"), Wave);
	TestNull(TEXT("Final marker cannot conceal missing intermediate row"), FEnemyPreparedWave::FindWaveRow(*Waves, 2, bHasFinal));
	TestTrue(TEXT("Explicit terminal marker detected"), bHasFinal);
	const auto* Final = Waves->FindRow<FSpawnEnemyDataRow>(TEXT("Wave_03"), TEXT("Test"));
	TestTrue(TEXT("Higher wave repeats explicit final row"), FEnemyPreparedWave::FindWaveRow(*Waves, 9, bHasFinal) == Final);
	Waves->AddRow(TEXT("Wave_01"), Wave);
	TestNull(TEXT("Duplicate terminal markers fail"), FEnemyPreparedWave::FindWaveRow(*Waves, 9, bHasFinal));
	Waves.Reset();

	TStrongObjectPtr<UCurveTable> Curves(NewObject<UCurveTable>());
	const TArray<FString> Problems = Curves->CreateTableFromCSVString(TEXT("Name,1,3\nSpeed,1,2\n"));
	TestTrue(TEXT("Curve fixture imported"), Problems.IsEmpty());
	FCurveTableRowHandle SpeedCurve;
	SpeedCurve.CurveTable = Curves.Get();
	SpeedCurve.RowName = TEXT("Speed");
	float Sample = 0.f;
	TestTrue(TEXT("Sample clamped past final key"), FEnemyPreparedWave::TrySampleDifficulty(SpeedCurve, 100, Sample));
	TestEqual(TEXT("Final value never extrapolates"), Sample, 2.f);
	TestTrue(TEXT("Sample intermediate wave"), FEnemyPreparedWave::TrySampleDifficulty(SpeedCurve, 2, Sample));
	TestEqual(TEXT("Curve interpolates intermediate value"), Sample, 1.5f);
	SpeedCurve.RowName = TEXT("Missing");
	TestFalse(TEXT("Unknown handle is rejected"), FEnemyPreparedWave::TrySampleDifficulty(SpeedCurve, 2, Sample));
	Curves.Reset();

	const FString Attempt = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const TCHAR* Result = HasAnyErrors() ? TEXT("Failed") : TEXT("Passed");
	AddInfo(FString::Printf(TEXT("TestId=BornToEndure.Enemy.WavePolicy AttemptId=%s Assertions=%s Cleanup=Passed Outcome=%s"),
		*Attempt, Result, Result));
	return !HasAnyErrors();
}

#endif
