/**
 * @file PetHealthTests.cpp
 * @brief Pet 피격과 Downed 전이 및 적 최근접 공격을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "BrainComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Player/PlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/StatComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatDamageEvent.h"
#include "Data/PetBaseDataAsset.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include <limits>

namespace
{
struct FPetHealthFixture
{
	UGameInstance* GI = nullptr;
	UWorld* World = nullptr;
	UPetManagerComponent* Manager = nullptr;
	UPetBaseDataAsset* Data = nullptr;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture;

	bool Initialize()
	{
		// 격리 월드와 DA 사본 준비
		GI = NewObject<UGameInstance>(GEngine);
		GI->AddToRoot();
		GI->InitializeStandalone();
		World = GI->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World->SetGameMode(URL))
		{
			return false;
		}
		World->CreateAISystem();
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		UDataTable* Weapons = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
		UPetBaseDataAsset* Source = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
		UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
		if (!Weapons || !Source || !PetClass)
		{
			return false;
		}
		UDataTable* TestWeaponTable = DuplicateObject<UDataTable>(Weapons, GI);
		FireWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Fire_01"));
		if (!FireWeaponFixture)
		{
			return false;
		}
		GI->GetSubsystem<UItemPoolSubsystem>()->InitializeItemPoolSubsystem(TestWeaponTable, 1);
		Data = DuplicateObject<UPetBaseDataAsset>(Source, GI);
		Data->BaseStats.BaseValues.Add(EPetStatType::MaxHealth, 100.f);
		Data->BaseStats.BaseValues.Add(EPetStatType::CurrentHealth, 80.f);
		Data->BaseStats.BaseValues.Add(EPetStatType::Defense, 100.f);
		Data->ElementResistances.Add(FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire")), 0.5f);
		APawn* Owner = World->SpawnActor<APawn>();
		Manager = NewObject<UPetManagerComponent>(Owner);
		Owner->AddInstanceComponent(Manager);
		Manager->RegisterComponent();
		Manager->DefaultPetClass = PetClass;
		return true;
	}

	~FPetHealthFixture()
	{
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GI->RemoveFromRoot();
		}
	}

	ABaseEnemyCharacter* PrepareEnemy()
	{
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
		FEnemyDataRow Row {};
		Row.Health = 1000.f;
		return Enemy && Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) ? Enemy : nullptr;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetHealthTest, "BornToEndure.Pet.P04.Health",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetHealthTest::RunTest(const FString& Parameters)
{
	FPetHealthFixture Fixture;
	if (!TestTrue(TEXT("격리 초기화"), Fixture.Initialize()))
	{
		return false;
	}
	APetCompanionCharacter* Pet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_02"), Fixture.Data);
	ABaseEnemyCharacter* Enemy = Fixture.PrepareEnemy();
	if (!TestNotNull(TEXT("Pet"), Pet) || !TestNotNull(TEXT("Enemy"), Enemy))
	{
		return false;
	}
	Enemy->SetActorLocation(Pet->GetActorLocation() + FVector(300.f, 0.f, 0.f));
	Enemy->MarkEnemyCombatReady();
	UPetStatComponent* Stats = Pet->GetStatComponent();
	TestEqual(TEXT("초기 HP"), Stats->GetCurrentHealth(), 80.f);

	// 방어·저항 및 출처 판정
	FDamageEvent Generic;
	TestEqual(TEXT("Pet 아군 피해 차단"), Pet->TakeDamage(10.f, Generic, nullptr, Pet), 0.f);
	TestEqual(TEXT("비유한 피해 차단"), Pet->TakeDamage(std::numeric_limits<float>::infinity(), Generic, nullptr, nullptr), 0.f);
	TestEqual(TEXT("방어100 환경 피해100"), Pet->TakeDamage(100.f, Generic, nullptr, nullptr), 50.f);
	FCombatDamageContext Context;
	Context.AttackId = FGuid::NewGuid();
	Context.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Context.Target = FCombatTargetRef::Capture(Pet);
	TestEqual(TEXT("저항50% 및 방어100"), Pet->TakeDamage(40.f, FCombatDamageEvent(Context), nullptr, Enemy), 10.f);

	// 최대 HP가 줄어들면 제한하고 복구 시 회복 금지
	const FGuid MaxSource = FGuid::NewGuid();
	FStatModifier MaxOverride;
	MaxOverride.StatType = EPetStatType::MaxHealth;
	MaxOverride.ModType = EStatModifierType::Override;
	MaxOverride.Value = 15.f;
	Stats->ReplaceModifiersForSource(MaxSource, MakeArrayView(&MaxOverride, 1));
	TestEqual(TEXT("최대 HP 감소 제한"), Stats->GetFinalStats().FindRef(EPetStatType::CurrentHealth), 15.f);
	Stats->RemoveModifiersForSource(MaxSource);
	TestEqual(TEXT("최대 HP 증가로 회복하지 않음"), Stats->GetCurrentHealth(), 15.f);

	// Downed 이전에 발사한 탄 확보
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	TestTrue(TEXT("Downed 이전 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
	Combat->StopAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	UObjectPoolSubsystem* Pool = Fixture.World->GetSubsystem<UObjectPoolSubsystem>();
	ABaseProjectile* Shot = nullptr;
	for (const auto& Pair : Pool->GetActorPools())
	{
		for (AActor* Actor : Pair.Value)
		{
			if (IsValid(Actor) && !Actor->IsHidden())
			{
				Shot = Cast<ABaseProjectile>(Actor);
				if (Shot)
				{
					break;
				}
			}
		}
		if (Shot)
		{
			break;
		}
	}
	if (!TestNotNull(TEXT("발사된 탄"), Shot))
	{
		return false;
	}
	const auto Weapon = Combat->DefaultWeaponClassTest;
	const int32 OwnedCount = Pet->GetItemComponent()->GetOwnedItems().Num();
	int32 DownedCount = 0;
	Pet->OnPetLifeStateChanged.AddLambda([&DownedCount](APetCompanionCharacter*, EPetLifeState State)
	{
		if (State == EPetLifeState::Downed)
		{
			++DownedCount;
		}
	});
	TestEqual(TEXT("치명 피해 실제 감소량"), Pet->TakeDamage(1000.f, Generic, nullptr, Enemy), 15.f);
	TestEqual(TEXT("Downed 반복 피해 차단"), Pet->TakeDamage(1000.f, Generic, nullptr, Enemy), 0.f);
	TestEqual(TEXT("Downed 1회"), DownedCount, 1);
	TestFalse(TEXT("생명 상태"), Pet->IsPetAlive());
	TestTrue(TEXT("이동 중단"), Pet->GetCharacterMovement()->MovementMode == MOVE_None);
	auto* AI = Cast<APetCompanionAIController>(Pet->GetController());
	TestTrue(TEXT("AI Brain 중단"), AI && (!AI->GetBrainComponent() || !AI->GetBrainComponent()->IsRunning()));
	TestTrue(TEXT("장착·목록 보존"), Combat->DefaultWeaponClassTest == Weapon && Fixture.Manager->GetPetList().Contains(Pet));
	TestEqual(TEXT("아이템 목록 보존"), Pet->GetItemComponent()->GetOwnedItems().Num(), OwnedCount);
	TestFalse(TEXT("Downed 이후 발사 권한 거부"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 2));
	Combat->StartAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	TestNull(TEXT("새 공격 대상 차단"), Combat->GetCurrentTarget());
	Shot->OnProjectileHit(nullptr, Enemy, Enemy->GetCapsuleComponent(), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("Downed 이전 발사 피해 적용"), Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_02")) > 0.f);
	Pet->OnPetLifeStateChanged.Clear();

	Fixture.Data->BaseStats.BaseValues.Add(EPetStatType::CurrentHealth, 0.f);
	APetCompanionCharacter* InitiallyDowned = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_02"), Fixture.Data);
	if (TestNotNull(TEXT("초기 Downed도 소유 등록"), InitiallyDowned))
	{
		TestFalse(TEXT("초기 HP 0 Downed"), InitiallyDowned->IsPetAlive());
		const auto* DownedAI = Cast<APetCompanionAIController>(InitiallyDowned->GetController());
		TestTrue(TEXT("초기 Downed BT 미실행"), DownedAI && (!DownedAI->GetBrainComponent() || !DownedAI->GetBrainComponent()->IsRunning()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyNearestTargetTest, "BornToEndure.Pet.P04.EnemyNearestTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyNearestTargetTest::RunTest(const FString& Parameters)
{
	FPetHealthFixture Fixture;
	if (!TestTrue(TEXT("격리 초기화"), Fixture.Initialize()))
	{
		return false;
	}
	ABaseEnemyCharacter* Enemy = Fixture.PrepareEnemy();
	APetCompanionCharacter* Pet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_02"), Fixture.Data);
	const FTransform PlayerTransform(FVector(250.f, 0.f, 0.f));
	APlayerCharacter* Player = Fixture.World->SpawnActorDeferred<APlayerCharacter>(APlayerCharacter::StaticClass(),
		PlayerTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!TestNotNull(TEXT("Enemy"), Enemy) || !TestNotNull(TEXT("Pet"), Pet) || !TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	UStatComponent* PlayerStats = NewObject<UStatComponent>(Player);
	Player->AddInstanceComponent(PlayerStats);
	PlayerStats->RegisterComponent();
	Player->FinishSpawning(PlayerTransform);
	UPlayerHealthComponent* PlayerHealth = Player->GetPlayerHealthComp();
	UPetStatComponent* PetStats = Pet->GetStatComponent();
	const float InitialPlayerHealth = PlayerHealth->GetCurrentHealth();
	FDamageEvent Generic;
	TestEqual(TEXT("Player 아군 피해 차단"), Pet->TakeDamage(10.f, Generic, nullptr, Player), 0.f);

	// 격리 콜리전으로 실제 겹침과 공격 타이머 검증
	UBoxComponent* Range = Enemy->FindComponentByClass<UBoxComponent>();
	Range->SetBoxExtent(FVector(400.f));
	Range->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Range->SetCollisionResponseToAllChannels(ECR_Overlap);
	for (ACharacter* Candidate : { static_cast<ACharacter*>(Pet), static_cast<ACharacter*>(Player) })
	{
		UCapsuleComponent* Capsule = Candidate->GetCapsuleComponent();
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Capsule->SetCollisionResponseToAllChannels(ECR_Overlap);
		Capsule->SetGenerateOverlapEvents(true);
	}
	Enemy->SetActorLocation(FVector::ZeroVector);
	Pet->SetActorLocation(FVector(100.f, 0.f, 0.f));
	Enemy->MarkEnemyCombatReady();

	uint64 TestFrame = GFrameCounter;
	const auto TickTimers = [&Fixture, &TestFrame](float Seconds)
	{
		// TimerManager가 같은 프레임의 중복 Tick을 생략하므로 매 호출의 프레임을 증가
		TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
		Fixture.World->GetTimerManager().Tick(Seconds);
	};
	TickTimers(0.01f);
	TestEqual(TEXT("가까운 Pet 피해"), PetStats->GetCurrentHealth(), 75.f);
	TestEqual(TEXT("먼 Player 피해 없음"), PlayerHealth->GetCurrentHealth(), InitialPlayerHealth);
	Player->SetActorLocation(FVector(75.f, 0.f, 0.f));
	Pet->SetActorLocation(FVector(200.f, 0.f, 0.f));
	TickTimers(3.1f);
	TestEqual(TEXT("가까워진 Player 피해"), PlayerHealth->GetCurrentHealth(), InitialPlayerHealth - 10.f);
	TestEqual(TEXT("먼 Pet 피해 없음"), PetStats->GetCurrentHealth(), 75.f);

	Pet->TakeDamage(1000.f, Generic, nullptr, Enemy);
	Player->SetActorLocation(FVector(600.f, 0.f, 0.f));
	TickTimers(3.1f);
	TestEqual(TEXT("범위 이탈 Player 피해 없음"), PlayerHealth->GetCurrentHealth(), InitialPlayerHealth - 10.f);
	TestEqual(TEXT("Downed Pet HP 유지"), PetStats->GetCurrentHealth(), 0.f);
	Player->SetActorLocation(FVector(75.f, 0.f, 0.f));
	TickTimers(0.01f);
	TestEqual(TEXT("Downed 제외 후 Player 선택"), PlayerHealth->GetCurrentHealth(), InitialPlayerHealth - 20.f);
	IPoolable::Execute_DeactivateActor(Enemy);
	TickTimers(3.1f);
	TestEqual(TEXT("반환 후 추가 피해 없음"), PlayerHealth->GetCurrentHealth(), InitialPlayerHealth - 20.f);
	return true;
}
#endif
