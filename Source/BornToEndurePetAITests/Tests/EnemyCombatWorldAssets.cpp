/**
 * @file EnemyCombatWorldAssets.cpp
 * @brief 적 전투 전용 맵의 명시적 생성 및 콜드 리드백을 담당합니다.
 */
#include "Tests/EnemyCombatFunctionalTest.h"

#include "ActorFactories/ActorFactory.h"
#include "Actors/EnemySpawnDirector.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Builders/CubeBuilder.h"
#include "AI/NavigationSystemBase.h"
#include "Components/BrushComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Item/EnemySpawner.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr TCHAR EnemyMap[] = TEXT("/Game/Tests/Enemies/L_EnemyCombat");
	constexpr TCHAR ModeClass[] = TEXT("/Game/Core/BP_BornToEndureGameModeBase.BP_BornToEndureGameModeBase_C");
	constexpr TCHAR DirectorClass[] = TEXT("/Game/Bluepinrts/BP_EnemySpawnDirector.BP_EnemySpawnDirector_C");
	constexpr TCHAR SpawnerClass[] = TEXT("/Game/Bluepinrts/BP_EnemySpawner.BP_EnemySpawner_C");
	constexpr TCHAR FloorMesh[] = TEXT("/Engine/BasicShapes/Cube.Cube");
	const FVector NavSize(12000, 12000, 1000);
	constexpr EEnemyCombatScenario Scenarios[] = { EEnemyCombatScenario::Waves, EEnemyCombatScenario::Contact,
		EEnemyCombatScenario::Chain, EEnemyCombatScenario::Rewards };

	template <typename T>
	T* Place(UWorld& World, UClass* Class, const FName Name, const FVector& Position)
	{
		FActorSpawnParameters Params;
		Params.Name = Name;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		T* Actor = World.SpawnActor<T>(Class, Position, FRotator::ZeroRotator, Params);
		if (Actor)
		{
			Actor->SetActorLabel(Name.ToString());
		}
		return Actor;
	}

	bool PlaceSpawnerAt(AEnemySpawner& Spawner, const FVector& Position)
	{
		// 루트가 없는 저장 BP 인스턴스에도 지속되는 월드 변환 부여
		if (!Spawner.GetRootComponent())
		{
			USceneComponent* Root = NewObject<USceneComponent>(&Spawner, TEXT("EnemyCombatSpawnOrigin"), RF_Transactional);
			Spawner.AddInstanceComponent(Root);
			Spawner.SetRootComponent(Root);
			Root->RegisterComponent();
		}
		const FTransform Transform(FQuat::Identity, Position);
		Spawner.GetRootComponent()->SetWorldTransform(Transform);
		return Spawner.GetActorTransform().Equals(Transform);
	}

	bool SaveEnemyWorld(UWorld& World)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(EnemyMap, FPackageName::GetMapPackageExtension());
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		World.MarkPackageDirty();
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(World.GetPackage(), &World, *Filename, SaveArgs);
	}

	void ConfigureBlockingFloor(UStaticMeshComponent& Mesh)
	{
		Mesh.SetCollisionProfileName(TEXT("BlockAll"));
		Mesh.SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
		Mesh.SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block);
		Mesh.SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Block);
	}

	bool HasEnemyNavigation(UWorld& World)
	{
		const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation Center;
		FNavLocation East;
		FNavLocation West;
		const FVector Extent(100, 100, 250);
		if (!Nav || !Nav->ProjectPointToNavigation(FVector::ZeroVector, Center, Extent)
			|| !Nav->ProjectPointToNavigation(FVector(2500, 0, 100), East, Extent)
			|| !Nav->ProjectPointToNavigation(FVector(-2500, 0, 100), West, Extent))
		{
			return false;
		}
		const ANavigationData* Data = Nav->GetDefaultNavDataInstance();
		return Data && Nav->TestPathSync(FPathFindingQuery(nullptr, *Data, East.Location, Center.Location))
			&& Nav->TestPathSync(FPathFindingQuery(nullptr, *Data, West.Location, Center.Location));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCombatSetupAssets, "BornToEndure.Enemy.SetupAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyCombatSetupAssets::RunTest(const FString& Parameters)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BTEAuthorEnemyCombatMap"))
		|| FPackageName::DoesPackageExist(EnemyMap) || FindPackage(nullptr, EnemyMap))
	{
		AddError(TEXT("명시적 생성 플래그 및 새 맵 경로 필요"));
		return false;
	}

	UClass* Mode = LoadClass<ABornToEndureGameModeBase>(nullptr, ModeClass);
	UClass* Director = LoadClass<AEnemySpawnDirector>(nullptr, DirectorClass);
	UClass* Spawner = LoadClass<AEnemySpawner>(nullptr, SpawnerClass);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, FloorMesh);
	if (!Mode || !Director || !Spawner || !Cube)
	{
		AddError(TEXT("Gameplay 클래스 또는 기본 Cube 로드 실패"));
		return false;
	}

	// 현재 Editor 월드와 분리된 새 패키지에서 배치
	UPackage* Package = CreatePackage(EnemyMap);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("L_EnemyCombat"), Package);
	if (!TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	World->SetFlags(RF_Public | RF_Standalone);
	World->GetWorldSettings()->DefaultGameMode = Mode;
	AStaticMeshActor* Floor = Place<AStaticMeshActor>(*World, AStaticMeshActor::StaticClass(), TEXT("EC_Floor"), FVector(0, 0, -50));
	ANavMeshBoundsVolume* Bounds = Place<ANavMeshBoundsVolume>(*World, ANavMeshBoundsVolume::StaticClass(),
		TEXT("EC_Nav"), FVector(0, 0, 250));
	AEnemySpawner* East = Place<AEnemySpawner>(*World, Spawner, TEXT("EC_East"), FVector(2500, 0, 100));
	AEnemySpawner* West = Place<AEnemySpawner>(*World, Spawner, TEXT("EC_West"), FVector(-2500, 0, 100));
	if (!Floor || !Bounds
		|| !Place<APlayerStart>(*World, APlayerStart::StaticClass(), TEXT("EC_Start"), FVector(0, 0, 110))
		|| !Place<AEnemySpawnDirector>(*World, Director, TEXT("EC_Director"), FVector::ZeroVector)
		|| !East || !West || !PlaceSpawnerAt(*East, FVector(2500, 0, 100)) || !PlaceSpawnerAt(*West, FVector(-2500, 0, 100)))
	{
		AddError(TEXT("필수 Gameplay 액터 배치 실패"));
		return false;
	}
	Floor->SetActorScale3D(FVector(120, 120, 1));
	Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
	ConfigureBlockingFloor(*Floor->GetStaticMeshComponent());

	UCubeBuilder* Builder = NewObject<UCubeBuilder>(Bounds);
	Builder->X = NavSize.X;
	Builder->Y = NavSize.Y;
	Builder->Z = NavSize.Z;
	UActorFactory::CreateBrushForVolumeActor(Bounds, Builder);
	Bounds->GetBrushComponent()->UpdateBounds();
	if (!Bounds->GetBrushComponent()->Bounds.BoxExtent.Equals(NavSize * 0.5f, 1.f))
	{
		AddError(TEXT("NavMeshBoundsVolume 크기 불일치"));
		return false;
	}

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Scenarios); ++Index)
	{
		const FString Name = AEnemyCombatFunctionalTest::GetScenarioActorName(Scenarios[Index]);
		AEnemyCombatFunctionalTest* Actor = Place<AEnemyCombatFunctionalTest>(*World,
			AEnemyCombatFunctionalTest::StaticClass(), FName(*Name), FVector(200 * Index, 4000, 100));
		if (!Actor)
		{
			AddError(FString::Printf(TEXT("Functional Actor 배치 실패: %s"), *Name));
			return false;
		}
		Actor->TestLabel = Name;
		Actor->Scenario = Scenarios[Index];
	}

	// 양쪽 스폰 지점의 저장 전 경로 확인
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorMode);
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!TestNotNull(TEXT("Navigation system"), Nav))
	{
		return false;
	}
	Nav->OnNavigationBoundsUpdated(Bounds);
	Nav->Build();
	if (ANavigationData* Data = Nav->GetDefaultNavDataInstance())
	{
		Data->EnsureBuildCompletion();
	}
	if (!TestTrue(TEXT("Connected navigation at both origins"), HasEnemyNavigation(*World)))
	{
		return false;
	}

	FAssetRegistryModule::AssetCreated(World);
	return TestTrue(TEXT("Only the isolated Enemy map is saved"), SaveEnemyWorld(*World));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCombatRepairSpawnOrigins, "BornToEndure.Enemy.RepairOrigins.SetupAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyCombatRepairSpawnOrigins::RunTest(const FString& Parameters)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BTERepairEnemyCombatOrigins")) || FindPackage(nullptr, EnemyMap))
	{
		AddError(TEXT("명시적 복구 플래그 및 콜드 패키지 필요"));
		return false;
	}
	UPackage* Package = LoadPackage(nullptr, EnemyMap, LOAD_None);
	UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	AEnemySpawner* East = World ? FindObject<AEnemySpawner>(World->PersistentLevel, TEXT("EC_East")) : nullptr;
	AEnemySpawner* West = World ? FindObject<AEnemySpawner>(World->PersistentLevel, TEXT("EC_West")) : nullptr;
	if (!East || !West || Package->IsDirty()
		|| East->GetClass()->GetPathName() != SpawnerClass || West->GetClass()->GetPathName() != SpawnerClass)
	{
		AddError(TEXT("기존 Batch F 스포너 인스턴스 식별 실패"));
		return false;
	}
	return TestTrue(TEXT("Both saved spawn origins are repaired"), PlaceSpawnerAt(*East, FVector(2500, 0, 100))
		&& PlaceSpawnerAt(*West, FVector(-2500, 0, 100)) && SaveEnemyWorld(*World));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCombatRepairFloor, "BornToEndure.Enemy.RepairFloor.SetupAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyCombatRepairFloor::RunTest(const FString& Parameters)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("BTERepairEnemyCombatFloor")) || FindPackage(nullptr, EnemyMap))
	{
		AddError(TEXT("명시적 바닥 복구 플래그 및 콜드 패키지 필요"));
		return false;
	}
	UPackage* Package = LoadPackage(nullptr, EnemyMap, LOAD_None);
	UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	AStaticMeshActor* Floor = World ? FindObject<AStaticMeshActor>(World->PersistentLevel, TEXT("EC_Floor")) : nullptr;
	UStaticMeshComponent* Mesh = Floor ? Floor->GetStaticMeshComponent() : nullptr;
	if (!Mesh || Package->IsDirty() || GetPathNameSafe(Mesh->GetStaticMesh()) != FloorMesh)
	{
		AddError(TEXT("기존 테스트 바닥의 Cube 식별 실패"));
		return false;
	}
	ConfigureBlockingFloor(*Mesh);
	return TestTrue(TEXT("Only the test floor's gameplay-channel responses are saved"), SaveEnemyWorld(*World));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyCombatReadbackAssets, "BornToEndure.Enemy.WorldReadback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyCombatReadbackAssets::RunTest(const FString& Parameters)
{
	if (FindPackage(nullptr, EnemyMap))
	{
		AddError(TEXT("콜드 리드백은 맵이 로드되지 않은 새 Editor에서 필요"));
		return false;
	}
	UPackage* Package = LoadPackage(nullptr, EnemyMap, LOAD_None);
	UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	if (!TestNotNull(TEXT("Saved map"), World))
	{
		return false;
	}
	TestFalse(TEXT("Saved map is clean"), Package->IsDirty());
	ULevel* Level = World->PersistentLevel;
	TestEqual(TEXT("GameMode"), GetPathNameSafe(World->GetWorldSettings()->DefaultGameMode.Get()), FString(ModeClass));
	const auto Check = [this, Level](const TCHAR* Name, const TCHAR* ClassPath, const FVector& Position,
		const FVector& Scale = FVector::OneVector) -> const AActor*
	{
		const AActor* Actor = FindObject<AActor>(Level, Name);
		if (TestNotNull(Name, Actor))
		{
			TestEqual(TEXT("Saved label"), Actor->GetActorLabel(), FString(Name));
			TestEqual(TEXT("Saved class"), Actor->GetClass()->GetPathName(), FString(ClassPath));
			TestTrue(FString::Printf(TEXT("Saved transform %s actual=%s"), Name, *Actor->GetActorTransform().ToString()),
				Actor->GetActorTransform().Equals(FTransform(FQuat::Identity, Position, Scale)));
			AddInfo(Actor->GetPathName());
		}
		return Actor;
	};
	Check(TEXT("EC_Start"), TEXT("/Script/Engine.PlayerStart"), FVector(0, 0, 110));
	if (const AActor* Director = Check(TEXT("EC_Director"), DirectorClass, FVector::ZeroVector))
	{
		const auto CheckReference = [this, Director](FName PropertyName, const TCHAR* ExpectedPath)
		{
			const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Director->GetClass(), PropertyName);
			TestEqual(PropertyName.ToString(), GetPathNameSafe(Property ? Property->GetObjectPropertyValue_InContainer(Director) : nullptr),
				FString(ExpectedPath));
		};
		CheckReference(TEXT("EnemyDataTable"), TEXT("/Game/Data/DataTableRow/DT_EnemyData.DT_EnemyData"));
		CheckReference(TEXT("SpawnEnemyDataTable"), TEXT("/Game/Data/DataTableRow/DT_EnemySpawnWave.DT_EnemySpawnWave"));
		CheckReference(TEXT("EnemyClass"), TEXT("/Game/Bluepinrts/BP_TestBaseEnemyCharacter.BP_TestBaseEnemyCharacter_C"));
	}
	Check(TEXT("EC_East"), SpawnerClass, FVector(2500, 0, 100));
	Check(TEXT("EC_West"), SpawnerClass, FVector(-2500, 0, 100));
	if (const AStaticMeshActor* Floor = Cast<AStaticMeshActor>(Check(TEXT("EC_Floor"), TEXT("/Script/Engine.StaticMeshActor"),
		FVector(0, 0, -50), FVector(120, 120, 1))))
	{
		const UStaticMeshComponent* Mesh = Floor->GetStaticMeshComponent();
		TestTrue(TEXT("Blocking Cube"), Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetPathName() == FloorMesh
			&& Mesh->IsQueryCollisionEnabled()
			&& Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
			&& Mesh->GetCollisionResponseToChannel(ECC_GameTraceChannel2) == ECR_Block
			&& Mesh->GetCollisionResponseToChannel(ECC_GameTraceChannel3) == ECR_Block
			&& Mesh->GetCollisionResponseToChannel(ECC_GameTraceChannel4) == ECR_Block);
	}
	if (const ANavMeshBoundsVolume* Bounds = Cast<ANavMeshBoundsVolume>(Check(TEXT("EC_Nav"),
		TEXT("/Script/NavigationSystem.NavMeshBoundsVolume"), FVector(0, 0, 250))))
	{
		TestTrue(TEXT("Saved navigation bounds"), Bounds->GetBrushComponent()->CalcBounds(Bounds->GetActorTransform())
			.BoxExtent.Equals(NavSize * 0.5f, 1.f));
	}
	int32 FunctionalCount = 0;
	int32 ActiveNavTiles = 0;
	for (const AActor* Actor : Level->Actors)
	{
		FunctionalCount += IsValid(Actor) && Actor->IsA<AEnemyCombatFunctionalTest>() ? 1 : 0;
		if (const ARecastNavMesh* Recast = Cast<ARecastNavMesh>(Actor))
		{
			TArray<FNavTileRef> SavedTiles;
			Recast->GetAllNavMeshTiles(SavedTiles);
			for (const FNavTileRef Tile : SavedTiles)
			{
				ActiveNavTiles += Recast->GetNavMeshTileBounds(Tile).IsValid ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("Independent saved Functional Actors"), FunctionalCount, 4);
	TestTrue(TEXT("Saved Recast data contains active tiles"), ActiveNavTiles > 0);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Scenarios); ++Index)
	{
		const FString Name = AEnemyCombatFunctionalTest::GetScenarioActorName(Scenarios[Index]);
		if (const AEnemyCombatFunctionalTest* Actor = Cast<AEnemyCombatFunctionalTest>(Check(*Name,
			*AEnemyCombatFunctionalTest::StaticClass()->GetPathName(), FVector(200 * Index, 4000, 100))))
		{
			TestTrue(TEXT("Scenario and test label"), Actor->Scenario == Scenarios[Index] && Actor->TestLabel == Name);
		}
	}
	return !HasAnyErrors();
}
