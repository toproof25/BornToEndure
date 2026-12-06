/**
 * @file PetLifecycleTests.cpp
 * @brief 격리된 게임 월드에서 Pet 초기화와 무기 및 풀 해제의 회귀를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/DataTable.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Item/Weapon/FireWeapon.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "StateTree.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetLifecycleTest, "BornToEndure.Pet.P01.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetLifecycleTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> WaterWeaponFixture;

	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	GameInstance->AddToRoot();
	GameInstance->InitializeStandalone();
	UWorld* World = GameInstance->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::EndPlayInEditor);
		GameInstance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GameInstance->RemoveFromRoot();
	};

	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!TestTrue(TEXT("격리 GameMode"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	UItemPoolSubsystem* Items = GameInstance->GetSubsystem<UItemPoolSubsystem>();
	UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
	UDataTable* SourceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	UPetBaseDataAsset* Data01 = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
	UPetBaseDataAsset* Data02 = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	if (!TestNotNull(TEXT("Item subsystem"), Items) || !TestNotNull(TEXT("Pool subsystem"), Pool)
		|| !TestNotNull(TEXT("Weapon DT"), SourceTable) || !TestNotNull(TEXT("Pet01 DA"), Data01)
		|| !TestNotNull(TEXT("Pet02 DA"), Data02) || !TestNotNull(TEXT("Pet BP class"), PetClass))
	{
		return false;
	}
	UDataTable* WeaponTable = DuplicateObject<UDataTable>(SourceTable, GameInstance);
	FireWeaponFixture = InstallEffectlessWeaponFixture(*WeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), FireWeaponFixture.Get()))
	{
		return false;
	}
	WaterWeaponFixture = InstallEffectlessWeaponFixture(*WeaponTable, TEXT("Weapon_Water_01"));
	if (!TestNotNull(TEXT("동기 장착용 Water DA 사본"), WaterWeaponFixture.Get()))
	{
		return false;
	}
	Items->InitializeItemPoolSubsystem(WeaponTable, 1);

	APawn* OwnerPawn = World->SpawnActor<APawn>();
	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;
	int32 Added = 0;
	int32 Removed = 0;
	Manager->OnPetAdded.AddLambda([&Added](UPetManagerComponent*) { ++Added; });
	Manager->OnPetRemoved.AddLambda([&Removed](UPetManagerComponent*) { ++Removed; });

	const FWeaponItemDataRow* FireRow = Items->GetWeaponItemDataRowByID(TEXT("Weapon_Fire_01"));
	const FWeaponItemDataRow* WaterRow = Items->GetWeaponItemDataRowByID(TEXT("Weapon_Water_01"));
	if (!TestNotNull(TEXT("Fire row"), FireRow) || !TestNotNull(TEXT("Water row"), WaterRow))
	{
		return false;
	}
	UPetFireWeaponItemDataAsset* FireData = Cast<UPetFireWeaponItemDataAsset>(FireRow->WeaponItemDataAsset.LoadSynchronous());
	UPetFireWeaponItemDataAsset* WaterData = Cast<UPetFireWeaponItemDataAsset>(WaterRow->WeaponItemDataAsset.LoadSynchronous());
	if (!TestNotNull(TEXT("Fire DA"), FireData) || !TestNotNull(TEXT("Water DA"), WaterData))
	{
		return false;
	}
	const TSubclassOf<ABaseProjectile> BulletClass = FireData->ProjectileClass;
	const TSubclassOf<ABaseProjectile> ArrowClass = WaterData->ProjectileClass;

	APetCompanionCharacter* Pet01 = Manager->SpawnAndAddPet(TEXT("Pet_01"), Data01);
	APetCompanionCharacter* Pet02 = Manager->SpawnAndAddPet(TEXT("Pet_02"), Data02);
	if (!TestNotNull(TEXT("Pet01"), Pet01) || !TestNotNull(TEXT("Pet02"), Pet02))
	{
		return false;
	}
	TestTrue(TEXT("두 종 준비"), Pet01->IsPetReady() && Pet02->IsPetReady());
	TestTrue(TEXT("인스턴스 GUID 분리"), Pet01->GetPetInstanceId() != Pet02->GetPetInstanceId());
	TestEqual(TEXT("Pet02 실제 Mesh"), Pet02->GetMesh()->GetSkeletalMeshAsset(), Data02->PetMesh.LoadSynchronous());
	TestEqual(TEXT("Added 2회"), Added, 2);
	TestEqual(TEXT("공유 Bullet 참조 2"), Pool->GetPoolUseCount(BulletClass), 2);
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet02->GetController());
	if (!TestNotNull(TEXT("Pet AI"), AI) || !TestNotNull(TEXT("Pet BB"), AI->GetBlackboardComponent()))
	{
		return false;
	}
	TestTrue(TEXT("초기화 후 BT 실행"), AI->GetBrainComponent() && AI->GetBrainComponent()->IsRunning());
	TestEqual(TEXT("BB Owner"), AI->GetBlackboardComponent()->GetValueAsObject(TEXT("OwnerActor")), static_cast<UObject*>(OwnerPawn));
	TestTrue(TEXT("초기화 재호출"), Pet02->TryInitializePet(TEXT("Pet_02"), Data02, OwnerPawn, Pet02->GetPetInstanceId()));
	Pet02->SetFollowOwner(OwnerPawn);
	TestTrue(TEXT("BT 재호출 성공"), AI->TryStartPetAI());
	TestEqual(TEXT("시작 아이템 중복 없음"), Pet02->GetItemComponent()->GetOwnedItems().Num(), 1);
	TestEqual(TEXT("재초기화 뒤 풀 참조"), Pool->GetPoolUseCount(BulletClass), 2);

	ABaseWeapon* ExistingWeapon = Pet02->GetCombatComponent()->DefaultWeaponClassTest;
	TestTrue(TEXT("무기 동일 데이터 재설정"), ExistingWeapon->TryInitializeWeapon(*FireData));
	TestEqual(TEXT("무기 재설정 풀 중복 없음"), Pool->GetPoolUseCount(BulletClass), 2);
	Manager->RemovePet(Pet01);
	TestEqual(TEXT("공유 사용자 1 유지"), Pool->GetPoolUseCount(BulletClass), 1);
	TestEqual(TEXT("Removed 1회"), Removed, 1);
	TestTrue(TEXT("교체 성공"), Pet02->GetCombatComponent()->TryInitializeDefaultWeapon(*WaterRow));
	TestEqual(TEXT("마지막 Bullet 해제"), Pool->GetPoolUseCount(BulletClass), 0);
	TestEqual(TEXT("Arrow 등록"), Pool->GetPoolUseCount(ArrowClass), 1);
	Pet02->Destroy();
	TestEqual(TEXT("외부 파괴 목록 정리"), Manager->GetPetCount(), 0);
	TestEqual(TEXT("외부 파괴 통지 1회"), Removed, 2);
	TestEqual(TEXT("마지막 Arrow 해제"), Pool->GetPoolUseCount(ArrowClass), 0);

	// Owner가 늦게 공급되는 기존 초기화 진입점을 같은 준비 게이트로 검증합니다.
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerPawn;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APetCompanionCharacter* DelayedPet = World->SpawnActor<APetCompanionCharacter>(PetClass, FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("지연 Pet"), DelayedPet))
	{
		return false;
	}
	APetCompanionAIController* DelayedAI = Cast<APetCompanionAIController>(DelayedPet->GetController());
	if (!TestNotNull(TEXT("지연 AI"), DelayedAI))
	{
		return false;
	}
	TestTrue(TEXT("준비 전 BT 미실행"), !DelayedAI->GetBrainComponent() || !DelayedAI->GetBrainComponent()->IsRunning());
	TestTrue(TEXT("Owner 없는 데이터 준비"), DelayedPet->TryInitializePet(TEXT("Pet_02"), Data02, nullptr, FGuid::NewGuid()));
	TestFalse(TEXT("Owner 미공급 대기"), DelayedPet->IsPetReady());
	DelayedPet->SetFollowOwner(OwnerPawn);
	TestTrue(TEXT("Owner 공급 후 시작"), DelayedAI->TryStartPetAI());
	Manager->RemovePet(DelayedPet);
	TestFalse(TEXT("비소유 Pet 제거 거부"), DelayedPet->IsActorBeingDestroyed());
	DelayedPet->Destroy();
	TestEqual(TEXT("비소유 제거 통지 없음"), Removed, 2);
	TestEqual(TEXT("지연 Pet 해제"), Pool->GetPoolUseCount(BulletClass), 0);

	// 원본 DA와 DT를 저장하지 않고 잘못된 입력을 메모리 복제본에만 만듭니다.
	TestNull(TEXT("null DA 실패"), Manager->SpawnAndAddPet(TEXT("Pet_02"), nullptr));
	UPetBaseDataAsset* BadData = DuplicateObject<UPetBaseDataAsset>(Data02, GameInstance);
	BadData->PetMesh.Reset();
	TestNull(TEXT("Mesh 없음 실패"), Manager->SpawnAndAddPet(TEXT("Pet_02"), BadData));
	BadData->PetMesh = Data02->PetMesh;
	BadData->BehaviorTree.Reset();
	TestNull(TEXT("BT 없음 실패"), Manager->SpawnAndAddPet(TEXT("Pet_02"), BadData));
	BadData->BehaviorTree = Data02->BehaviorTree;
	BadData->StartWeaponID = TEXT("P01_MissingWeapon");
	TestNull(TEXT("시작 무기 없음 실패"), Manager->SpawnAndAddPet(TEXT("Pet_02"), BadData));
	UPetFireWeaponItemDataAsset* BadWeapon = DuplicateObject<UPetFireWeaponItemDataAsset>(FireData, GameInstance);
	BadWeapon->ProjectileClass = nullptr;
	FWeaponItemDataRow BadRow = *FireRow;
	BadRow.ItemID = TEXT("P01_InvalidWeapon");
	BadRow.WeaponItemDataAsset = BadWeapon;
	WeaponTable->AddRow(BadRow.ItemID, BadRow);
	BadData->StartWeaponID = BadRow.ItemID;
	TestNull(TEXT("발사체 없음 실패"), Manager->SpawnAndAddPet(TEXT("Pet_02"), BadData));
	Manager->DefaultPetClass = nullptr;
	TestNull(TEXT("클래스 없음 실패"), Manager->SpawnAndAddPet(TEXT("Pet_01"), Data01));
	Manager->DefaultPetClass = PetClass;
	TestEqual(TEXT("실패 후 목록 0"), Manager->GetPetCount(), 0);
	TestEqual(TEXT("실패 후 Added 유지"), Added, 2);
	TestEqual(TEXT("실패 후 Removed 유지"), Removed, 2);
	TestEqual(TEXT("실패 후 Bullet 참조 0"), Pool->GetPoolUseCount(BulletClass), 0);
	TestEqual(TEXT("실패 후 Arrow 참조 0"), Pool->GetPoolUseCount(ArrowClass), 0);

	APetCompanionCharacter* FinalPet = Manager->SpawnAndAddPet(TEXT("Pet_01"), Data01);
	TestNotNull(TEXT("실패 이후 재스폰"), FinalPet);

	// P03: 시험 StateTree DA가 저장돼 있으면 단일 StateTree Brain 생성 및 종료 회귀를 함께 확인
	if (UPetBaseDataAsset* PilotSTData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot")))
	{
		if (PilotSTData->UsesStateTreeExecutor() && PilotSTData->StateTree.LoadSynchronous())
		{
			const int32 RemovedBeforePilot = Removed;
			APetCompanionCharacter* PilotPet = Manager->SpawnAndAddPet(TEXT("Pet_01"), PilotSTData);
			if (TestNotNull(TEXT("P03 Pilot ST Pet 생성"), PilotPet))
			{
				APetCompanionAIController* PilotAI = Cast<APetCompanionAIController>(PilotPet->GetController());
				TestNotNull(TEXT("P03 Pilot ST AI"), PilotAI);
				TestTrue(TEXT("P03 Pilot ST 실행 중"), PilotAI && PilotAI->GetBrainComponent() && PilotAI->GetBrainComponent()->IsRunning());
				TestNull(TEXT("P03 Pilot ST BB 미사용"), PilotAI ? PilotAI->GetBlackboardComponent() : nullptr);
				Manager->RemovePet(PilotPet);
				TestEqual(TEXT("P03 Pilot ST 제거 통지 1회"), Removed, RemovedBeforePilot + 1);
			}
		}
	}

	const int32 RemovedBeforeOwnerDestroy = Removed;
	OwnerPawn->Destroy();
	TestEqual(TEXT("Owner 종료 목록 정리"), Manager->GetPetCount(), 0);
	TestEqual(TEXT("Owner 종료 UI 통지 억제"), Removed, RemovedBeforeOwnerDestroy);
	TestEqual(TEXT("Owner 종료 풀 해제"), Pool->GetPoolUseCount(BulletClass), 0);
	int32 Total = 0;
	int32 Active = 0;
	int32 Inactive = 0;
	Pool->GetPoolStats(BulletClass, Total, Active, Inactive);
	TestEqual(TEXT("Bullet Actor 잔류 0"), Total, 0);
	Pool->GetPoolStats(ArrowClass, Total, Active, Inactive);
	TestEqual(TEXT("Arrow Actor 잔류 0"), Total, 0);

	UE_LOG(LogTemp, Display, TEXT("[FPetLifecycleTest] [P01][RunTest] 자동 검증 종료 오류=%d Added=%d Removed=%d"),
		HasAnyErrors(), Added, Removed);
	return !HasAnyErrors();
}

#endif
