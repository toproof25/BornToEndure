/**
 * @file EnemyDataTests.cpp
 * @brief 저장한 적 정의, 웨이브, Game 번들과 난이도 핸들을 콜드 로드합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Core/BornToEndureGameModeBase.h"
#include "Data/EnemyDataAsset.h"
#include "Data/EnemyPreparedValues.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "NiagaraSystem.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemyContentTest, "BornToEndure.Enemy.Content",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemyContentTest::RunTest(const FString& Parameters)
{
	const UDataTable* Definitions = LoadObject<UDataTable>(nullptr,
		TEXT("/Game/Data/DataTableRow/DT_EnemyData.DT_EnemyData"));
	const UDataTable* Schedule = LoadObject<UDataTable>(nullptr,
		TEXT("/Game/Data/DataTableRow/DT_EnemySpawnWave.DT_EnemySpawnWave"));
	if (!TestNotNull(TEXT("Saved enemy table"), Definitions) || !TestNotNull(TEXT("Saved wave table"), Schedule))
	{
		return false;
	}

	// 이전 행의 직렬화 기본값과 타입을 보존하는지 확인
	for (int32 Index = 1; Index <= 3; ++Index)
	{
		const FName Key(*FString::Printf(TEXT("Test_%d"), Index));
		const FEnemyDataRow* Row = Definitions->FindRow<FEnemyDataRow>(Key, TEXT("EnemyContent"), false);
		if (TestNotNull(TEXT("Historical row exists"), Row))
		{
			FString Error;
			TestTrue(TEXT("Historical typed identity remains valid"), Row->ValidateForWave(Key, Error));
			TestEqual(TEXT("Historical interval default"), Row->ContactInterval, 3.f);
			TestEqual(TEXT("Historical enhancement disabled by default"), Row->SwiftChance, 0.f);
			TestEqual(TEXT("Historical bonus disabled by default"), Row->BonusGoldChance, 0.f);
		}
	}

	// 프로덕션과 같은 행 리졸버 및 Game 번들 참조를 사용
	UAssetManager& Assets = UAssetManager::Get();
	const FName ExpectedOrder[][3] = {
		{TEXT("Enemy_Slime"), NAME_None, NAME_None},
		{TEXT("Enemy_Slime"), TEXT("Enemy_Cactus"), NAME_None},
		{TEXT("Enemy_SlimeRunner"), TEXT("Enemy_Cactus"), TEXT("Enemy_Slime")}
	};
	TSet<FPrimaryAssetId> VerifiedAssets;
	for (int32 WaveNumber = 1; WaveNumber <= 3; ++WaveNumber)
	{
		bool bHasFinal = false;
		const FSpawnEnemyDataRow* Wave = FEnemyPreparedWave::FindWaveRow(*Schedule, WaveNumber, bHasFinal);
		if (!TestNotNull(TEXT("Resolve saved wave row"), Wave))
		{
			continue;
		}
		TestTrue(TEXT("Schedule declares a final wave"), bHasFinal);
		TestEqual(TEXT("Authored terminal marker"), Wave->bFinalWave, WaveNumber == 3);
		TestEqual(TEXT("Authored global cap"), Wave->MaxAliveEnemies, 50);
		TestEqual(TEXT("Authored global cadence"), Wave->SpawnInterval, 1.f);
		TestEqual(TEXT("Authored wave duration"), Wave->WaveDuration, 60.f);
		FEnemyPreparedWave Prepared;
		FString Error;
		if (!TestTrue(TEXT("Runtime accepts saved wave rows"), FEnemyPreparedWave::TryResolve(*Wave, *Definitions, Prepared, Error)))
		{
			AddError(Error);
			continue;
		}
		TestEqual(TEXT("Saved choice count"), Prepared.Choices.Num(), WaveNumber);
		for (int32 Index = 0; Index < FMath::Min(Prepared.Choices.Num(), 3); ++Index)
		{
			const FEnemyDataRow& Row = Prepared.Choices[Index].Definition;
			TestEqual(TEXT("Saved weighted order"), Row.EnemyID, ExpectedOrder[WaveNumber - 1][Index]);
			TestTrue(TEXT("Authored Swift chance"), FMath::IsNearlyEqual(Row.SwiftChance, 0.05f));
			TestTrue(TEXT("Authored bonus chance"), FMath::IsNearlyEqual(Row.BonusGoldChance, 0.1f));
			TestEqual(TEXT("Authored bonus amount"), Row.BonusGoldAmount, 5);
			const FPrimaryAssetId& Id = Row.EnemyPrimaryDataAsset;
			if (Row.EnemyID == FName(TEXT("Enemy_SlimeRunner")))
			{
				TestEqual(TEXT("Runner reuses Slime primary asset"), Id.PrimaryAssetName, FName(TEXT("DA_Enemy_Slime")));
				TestEqual(TEXT("Runner has its own authored movement speed"), Row.MovementSpeed, 390.f);
			}
			if (VerifiedAssets.Contains(Id))
			{
				continue;
			}
			TArray<FSoftObjectPath> Paths;
			if (!TestTrue(TEXT("Typed Game bundle registered"), Assets.GetPrimaryAssetLoadList(Paths, Id, {FName(TEXT("Game"))}, false)))
			{
				continue;
			}
			TSharedPtr<FStreamableHandle> Handle = Assets.GetStreamableManager().RequestSyncLoad(Paths);
			const UEnemyDataAsset* Presentation = Cast<UEnemyDataAsset>(Assets.GetPrimaryAssetPath(Id).ResolveObject());
			if (TestTrue(TEXT("Bundle loaded"), Handle.IsValid()) && TestNotNull(TEXT("Typed DA resolved"), Presentation))
			{
				TestTrue(TEXT("Mesh, skeleton and animation accepted"), Presentation->ValidatePreparedPresentation(true, Error));
				TestNotNull(TEXT("Bonus mesh is in the loaded bundle"), Presentation->BonusGoldMesh.Get());
				TestTrue(TEXT("Swift aura in loaded bundle"), Presentation->SwiftAura.IsValid());
				VerifiedAssets.Add(Id);
			}
		}
	}
	TestEqual(TEXT("Two saved presentation definitions"), VerifiedAssets.Num(), 2);

	// Blueprint 클래스의 실행 기본값에서 여섯 곡선의 연결과 샘플을 확인
	const UClass* Mode = LoadClass<ABornToEndureGameModeBase>(nullptr,
		TEXT("/Game/Core/BP_BornToEndureGameModeBase.BP_BornToEndureGameModeBase_C"));
	if (TestNotNull(TEXT("Saved gameplay mode class"), Mode))
	{
		const UObject* CDO = Mode->GetDefaultObject();
		for (const TCHAR* Name : {TEXT("Health"), TEXT("Attack"), TEXT("Defense"), TEXT("Speed"), TEXT("Exp"), TEXT("Gold")})
		{
			const FStructProperty* Property = FindFProperty<FStructProperty>(Mode, FName(*(FString(Name) + TEXT("Curve"))));
			if (!TestNotNull(TEXT("Difficulty handle field"), Property))
			{
				continue;
			}
			const FCurveTableRowHandle* Handle = Property->ContainerPtrToValuePtr<FCurveTableRowHandle>(CDO);
			TestEqual(TEXT("Saved multiplier row name"), Handle->RowName, FName(*(FString(Name) + TEXT("Multiplier"))));
			for (const int32 Wave : {1, 2, 1000})
			{
				float Value = 0.f;
				TestTrue(TEXT("Saved curve sample"), FEnemyPreparedWave::TrySampleDifficulty(*Handle, Wave, Value));
				TestTrue(TEXT("Saved curve sample is usable"), Value > 0.f);
			}
		}
	}
	const TCHAR* Result = HasAnyErrors() ? TEXT("Failed") : TEXT("Passed");
	AddInfo(FString::Printf(TEXT("TestId=BornToEndure.Enemy.Content AttemptId=%s Assertions=%s Cleanup=Passed Outcome=%s"),
		*FGuid::NewGuid().ToString(EGuidFormats::Digits), Result, Result));
	return !HasAnyErrors();
}

#endif
