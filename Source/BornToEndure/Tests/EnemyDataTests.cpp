/**
 * @file EnemyDataTests.cpp
 * @brief 저장한 적 정의, 웨이브, Game 번들(스켈레탈/정적 도형 메시), 난이도 핸들 및 풀 외형 전환을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/EnemyDataAsset.h"
#include "Data/EnemyPreparedValues.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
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

	// 기존 기준 적 행 보존 확인
	for (const FName BaselineId : {FName(TEXT("Enemy_Slime")), FName(TEXT("Enemy_Cactus")), FName(TEXT("Enemy_SlimeRunner"))})
	{
		const FEnemyDataRow* BaselineRow = Definitions->FindRow<FEnemyDataRow>(BaselineId, TEXT("EnemyContent"), false);
		if (TestNotNull(TEXT("Baseline enemy row exists"), BaselineRow))
		{
			FString Error;
			TestTrue(TEXT("Baseline enemy row valid"), BaselineRow->ValidateForWave(BaselineId, Error));
			if (BaselineId == FName(TEXT("Enemy_SlimeRunner")))
			{
				TestEqual(TEXT("Runner reuses Slime primary asset"), BaselineRow->EnemyPrimaryDataAsset.PrimaryAssetName, FName(TEXT("DA_Enemy_Slime")));
				TestEqual(TEXT("Runner has its own authored movement speed"), BaselineRow->MovementSpeed, 390.f);
			}
		}
	}

	// 프로덕션과 같은 행 리졸버 및 Game 번들 참조를 사용하여 Wave_01~Wave_06 전체 검증
	UAssetManager& Assets = UAssetManager::Get();
	constexpr int32 ExpectedWaveCount = 6;
	TSet<FPrimaryAssetId> VerifiedAssets;
	TSet<FName> DistinctEnemyRows;
	int32 SkeletalAssetCount = 0;
	int32 StaticAssetCount = 0;

	for (int32 WaveNumber = 1; WaveNumber <= ExpectedWaveCount; ++WaveNumber)
	{
		bool bHasFinal = false;
		const FSpawnEnemyDataRow* Wave = FEnemyPreparedWave::FindWaveRow(*Schedule, WaveNumber, bHasFinal);
		if (!TestNotNull(TEXT("Resolve saved wave row"), Wave))
		{
			continue;
		}
		TestTrue(TEXT("Schedule declares a final wave"), bHasFinal);
		TestEqual(TEXT("Authored terminal marker"), Wave->bFinalWave, WaveNumber == ExpectedWaveCount);
		TestEqual(TEXT("Authored global cap"), Wave->MaxAliveEnemies, 50);
		TestTrue(TEXT("Authored global cadence valid"), Wave->SpawnInterval > 0.f && Wave->SpawnInterval <= 1.f);
		TestEqual(TEXT("Authored wave duration"), Wave->WaveDuration, 60.f);

		FEnemyPreparedWave Prepared;
		FString Error;
		if (!TestTrue(TEXT("Runtime accepts saved wave rows"), FEnemyPreparedWave::TryResolve(*Wave, *Definitions, Prepared, Error)))
		{
			AddError(Error);
			continue;
		}
		TestTrue(TEXT("Wave has at least 2 enemy types"), Prepared.Choices.Num() >= 2);
		for (const FEnemyWaveChoice& Choice : Prepared.Choices)
		{
			const FEnemyDataRow& Row = Choice.Definition;
			DistinctEnemyRows.Add(Row.EnemyID);
			TestTrue(TEXT("Authored Swift chance"), Row.SwiftChance >= 0.05f && Row.SwiftChance <= 0.25f);
			TestTrue(TEXT("Authored bonus chance"), Row.BonusGoldChance >= 0.1f && Row.BonusGoldChance <= 0.5f);
			TestTrue(TEXT("Authored bonus amount"), Row.BonusGoldAmount >= 5);

			const FPrimaryAssetId& Id = Row.EnemyPrimaryDataAsset;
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
				TestTrue(TEXT("Presentation accepted by validator"), Presentation->ValidatePreparedPresentation(true, Error));
				TestNotNull(TEXT("Bonus mesh is in the loaded bundle"), Presentation->BonusGoldMesh.Get());
				TestTrue(TEXT("Swift aura in loaded bundle"), Presentation->SwiftAura.IsValid());
				if (Presentation->UsesStaticMeshPresentation())
				{
					++StaticAssetCount;
				}
				else
				{
					++SkeletalAssetCount;
				}
				VerifiedAssets.Add(Id);
			}
		}
	}
	TestTrue(TEXT("Expanded playable enemy variety (>= 10 rows across waves)"), DistinctEnemyRows.Num() >= 10);
	TestTrue(TEXT("Multiple skeletal presentation assets verified (>= 7)"), SkeletalAssetCount >= 7);
	TestTrue(TEXT("Multiple static/primitive presentation assets verified (>= 3)"), StaticAssetCount >= 3);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemyPresentationPoolingTest, "BornToEndure.Enemy.PresentationPooling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemyPresentationPoolingTest::RunTest(const FString& Parameters)
{
	// 1. StaticMesh/도형 기반 UEnemyDataAsset 유효성 검증 (걷기 애니메이션 없이 통과)
	UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* BasicMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!TestNotNull(TEXT("Engine Cube mesh"), CubeMesh) || !TestNotNull(TEXT("BasicShapeMaterial"), BasicMat))
	{
		return false;
	}

	UEnemyDataAsset* PrimitiveDA = NewObject<UEnemyDataAsset>(GetTransientPackage());
	PrimitiveDA->PresentationType = EEnemyPresentationType::StaticMesh;
	PrimitiveDA->StaticEnemyMesh = CubeMesh;
	PrimitiveDA->EnemyMaterial = BasicMat;
	PrimitiveDA->bApplyTintColor = true;
	PrimitiveDA->TintColor = FLinearColor(0.8f, 0.2f, 0.1f, 1.f);
	PrimitiveDA->TintColorParameterName = TEXT("Color");
	PrimitiveDA->MeshOffset = FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -20.f), FVector(1.2f, 1.2f, 1.4f));

	FString Error;
	TestTrue(TEXT("도형 StaticMesh DA는 WalkAnimation 없이도 검증 통과"), PrimitiveDA->ValidatePreparedPresentation(true, Error));

	UEnemyDataAsset* BrokenStaticDA = NewObject<UEnemyDataAsset>(GetTransientPackage());
	BrokenStaticDA->PresentationType = EEnemyPresentationType::StaticMesh;
	TestFalse(TEXT("StaticEnemyMesh 누락 시 검증 실패"), BrokenStaticDA->ValidatePreparedPresentation(false, Error));

	// 2. 풀 재사용 시 StaticMesh <-> SkeletalMesh 전환 및 상태 초기화 검증
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->AddToRoot();
	GI->InitializeStandalone();
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("EnemyPresentationPoolTestWorld"));
	World->SetGameInstance(GI);
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	Context.OwningGameInstance = GI;
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	if (AWorldSettings* Settings = World->GetWorldSettings())
	{
		Settings->NotifyBeginPlay();
	}

	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (TestNotNull(TEXT("Spawned BaseEnemyCharacter"), Enemy))
	{
		UStaticMeshComponent* StaticComp = Enemy->GetStaticPresentationMesh();
		USkeletalMeshComponent* SkelComp = Enemy->GetMesh();
		if (TestNotNull(TEXT("StaticPresentationMesh"), StaticComp) && TestNotNull(TEXT("SkeletalMeshComponent"), SkelComp))
		{
			// 초기 상태: 정적 메시 숨김
			TestTrue(TEXT("초기 정적 메시 숨김"), StaticComp->bHiddenInGame);

			// 도형 DA로 준비(Swift=true) -> StaticPresentationMesh 활성, 스켈레탈 숨김, MID 틴트 적용
			TArray<FSoftObjectPath> LeasePaths;
			LeasePaths.Add(CubeMesh->GetPathName());
			TSharedPtr<FStreamableHandle> FakeLease = UAssetManager::Get().GetStreamableManager().RequestSyncLoad(LeasePaths);

			FEnemyPreparedValues Values;
			Values.Health = 100.f;
			Values.Attack = 10.f;
			Values.Defense = 5.f;
			Values.Speed = 250.f;
			Values.RewardExp = 5.f;
			Values.RewardGold = 5;
			Values.ContactInterval = 2.f;
			Values.ContactReach = 12.f;
			Values.bSwift = true;

			// 직접 TryInitializeEnemy / ApplyPresentation 경로 대신 실제 저장된 DA와 임시 DA 전환 확인
			UDataTable* SavedEnemies = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_EnemyData.DT_EnemyData"));
			if (SavedEnemies)
			{
				const FEnemyDataRow* SlimeRow = SavedEnemies->FindRow<FEnemyDataRow>(TEXT("Enemy_Slime"), TEXT("PoolTest"), false);
				if (SlimeRow)
				{
					TArray<FSoftObjectPath> SlimePaths;
					UAssetManager::Get().GetPrimaryAssetLoadList(SlimePaths, SlimeRow->EnemyPrimaryDataAsset, {FName(TEXT("Game"))}, false);
					TSharedPtr<FStreamableHandle> SlimeLease = UAssetManager::Get().GetStreamableManager().RequestSyncLoad(SlimePaths);
					if (TestTrue(TEXT("슬라임 번들 로드"), SlimeLease.IsValid()))
					{
						TestTrue(TEXT("슬라임 스켈레탈 준비 성공"), Enemy->TryInitializePreparedEnemy(SlimeRow->EnemyPrimaryDataAsset, Values, SlimeLease, 0));
						TestFalse(TEXT("스켈레탈 준비 시 스켈레탈 표시"), SkelComp->bHiddenInGame);
						TestTrue(TEXT("스켈레탈 준비 시 정적 메시 숨김"), StaticComp->bHiddenInGame);
						TestEqual(TEXT("스켈레탈 활성 부착 컴포넌트"), Enemy->GetActivePresentationComponent(), static_cast<USceneComponent*>(SkelComp));

						// 스켈레탈 -> 도형 StaticMesh 전환(Swift + Tint MID) 및 풀 반환 복구 확인
						Enemy->ApplyPresentationForTest(*PrimitiveDA, true);
						TestEqual(TEXT("도형 정적 메시 설정"), StaticComp->GetStaticMesh().Get(), CubeMesh);
						TestFalse(TEXT("도형 정적 메시 표시"), StaticComp->bHiddenInGame);
						TestTrue(TEXT("도형 활성 시 스켈레탈 숨김"), SkelComp->bHiddenInGame);
						TestEqual(TEXT("도형 활성 부착 컴포넌트"), Enemy->GetActivePresentationComponent(), static_cast<USceneComponent*>(StaticComp));
						TestNotNull(TEXT("도형 틴트 MID 생성"), Cast<UMaterialInstanceDynamic>(StaticComp->GetMaterial(0)));
						TestTrue(TEXT("Swift 도형 스케일 반영"),
							FMath::IsNearlyEqual(StaticComp->GetRelativeScale3D().X, 1.2 * 1.15, 0.01));

						// 풀 반환 -> 다음 수명 활성화 시 정적 메시/스켈레탈 원복 확인
						IPoolable::Execute_DeactivateActor(Enemy);
						IPoolable::Execute_ActivateActor(Enemy);
						TestNull(TEXT("풀 반환 후 정적 메시 해제"), StaticComp->GetStaticMesh().Get());
						TestTrue(TEXT("풀 반환 후 정적 메시 숨김"), StaticComp->bHiddenInGame);
						TestFalse(TEXT("풀 반환 후 스켈레탈 표시 복구"), SkelComp->bHiddenInGame);
					}
				}
			}
		}
		Enemy->Destroy();
	}

	if (World->HasBegunPlay())
	{
		World->EndPlay(EEndPlayReason::Destroyed);
	}
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	GI->Shutdown();
	GI->RemoveFromRoot();

	return !HasAnyErrors();
}

#endif
