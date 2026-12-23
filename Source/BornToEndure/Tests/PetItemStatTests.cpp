/**
 * @file PetItemStatTests.cpp
 * @brief Pet 단일 무기 슬롯과 Source 스탯 및 실패 구매의 상태 보존을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetStatContractTest, "BornToEndure.Pet.P02.StatContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetStatContractTest::RunTest(const FString& Parameters)
{
	UPetStatComponent* Stats = NewObject<UPetStatComponent>();
	FPetBaseStatSheet Base;
	Base.BaseValues.Add(EPetStatType::AttackPower, 100.f);
	Base.BaseValues.Add(EPetStatType::AttackSpeed, 3.f);
	Base.BaseValues.Add(EPetStatType::CriticalRate, 0.5f);
	Stats->InitializeBaseStats(Base);
	TestEqual(TEXT("개별 조회 전 전체 snapshot"), Stats->GetFinalStats().Num(), StaticEnum<EPetStatType>()->NumEnums() - 1);
	TestEqual(TEXT("초기 공격력"), Stats->GetFinalStats().FindRef(EPetStatType::AttackPower), 100.f);
	int32 Changes = 0;
	bool bSnapshotComplete = true;
	Stats->OnStatChanged.AddLambda([&](EPetStatType Type, float Value)
	{
		++Changes;
		bSnapshotComplete &= Stats->GetFinalStats().FindRef(Type) == Value;
	});
	const FGuid A = FGuid::NewGuid();
	const FGuid B = FGuid::NewGuid();
	const FGuid C = FGuid::NewGuid();
	const FGuid D = FGuid::NewGuid();
	FStatModifier Add;
	Add.Value = 20.f;
	FStatModifier Mul;
	Mul.ModType = EStatModifierType::Multiplicative;
	Mul.Value = 0.5f;
	Stats->ReplaceModifiersForSource(A, MakeArrayView(&Add, 1));
	Stats->ReplaceModifiersForSource(B, MakeArrayView(&Mul, 1));
	TestEqual(TEXT("(100+20)*1.5"), Stats->GetFinalStat(EPetStatType::AttackPower), 180.f);
	Stats->ReplaceModifiersForSource(Stats->GetStatModifiers()[0].SourceId, MakeArrayView(Stats->GetStatModifiers().GetData(), 1));
	TestEqual(TEXT("내부 수정자 참조 입력 보존"), Stats->GetFinalStat(EPetStatType::AttackPower), 180.f);
	const int32 BeforeNoOp = Changes;
	Stats->ReplaceModifiersForSource(A, MakeArrayView(&Add, 1));
	TestEqual(TEXT("같은 값 중복 통지 없음"), Changes, BeforeNoOp);
	FStatModifier Override;
	Override.ModType = EStatModifierType::Override;
	Override.Value = 40.f;
	Stats->ReplaceModifiersForSource(C, MakeArrayView(&Override, 1));
	Override.Value = 60.f;
	Stats->ReplaceModifiersForSource(D, MakeArrayView(&Override, 1));
	TestEqual(TEXT("나중 Override 우선"), Stats->GetFinalStat(EPetStatType::AttackPower), 60.f);
	Override.Value = 50.f;
	Stats->ReplaceModifiersForSource(C, MakeArrayView(&Override, 1));
	TestEqual(TEXT("Source 갱신은 부여 순서 유지"), Stats->GetFinalStat(EPetStatType::AttackPower), 60.f);
	Stats->RemoveModifiersForSource(D);
	TestEqual(TEXT("나중 Source 제거"), Stats->GetFinalStat(EPetStatType::AttackPower), 50.f);
	Stats->RemoveModifiersForSource(C);
	Stats->RemoveModifiersForSource(A);
	TestEqual(TEXT("Add 제거"), Stats->GetFinalStat(EPetStatType::AttackPower), 150.f);
	Stats->RemoveModifiersForSource(B);
	TestEqual(TEXT("전체 원복"), Stats->GetFinalStat(EPetStatType::AttackPower), 100.f);
	Override.Value = std::numeric_limits<float>::quiet_NaN();
	Stats->ReplaceModifiersForSource(C, MakeArrayView(&Override, 1));
	TestEqual(TEXT("NaN 수정자 거부"), Stats->GetFinalStat(EPetStatType::AttackPower), 100.f);
	Override.Value = -10.f;
	Stats->ReplaceModifiersForSource(C, MakeArrayView(&Override, 1));
	TestEqual(TEXT("음수 결과 0"), Stats->GetFinalStat(EPetStatType::AttackPower), 0.f);
	Stats->RemoveModifiersForSource(C);
	Override.StatType = EPetStatType::CriticalRate;
	for (const float Rate : { -1.f, 0.f, 0.5f, 1.f, 50.f })
	{
		Override.Value = Rate;
		Stats->ReplaceModifiersForSource(C, MakeArrayView(&Override, 1));
		TestEqual(TEXT("치명타 확률 경계"), Stats->GetFinalStat(EPetStatType::CriticalRate), FMath::Clamp(Rate, 0.f, 1.f));
	}
	TestTrue(TEXT("변경 알림에서 완성 snapshot 조회"), bSnapshotComplete);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetItemTransactionTest, "BornToEndure.Pet.P02.ItemTransaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetItemTransactionTest::RunTest(const FString& Parameters)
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
	if (!TestNotNull(TEXT("Items"), Items) || !TestNotNull(TEXT("Pool"), Pool) || !TestNotNull(TEXT("Weapon DT"), SourceTable)
		|| !TestNotNull(TEXT("Pet01 DA"), Data01) || !TestNotNull(TEXT("Pet02 DA"), Data02) || !TestNotNull(TEXT("Pet class"), PetClass))
	{
		return false;
	}
	TestEqual(TEXT("Pet01 확률 저장값"), Data01->BaseStats.BaseValues.FindRef(EPetStatType::CriticalRate), 0.5f);
	TestEqual(TEXT("Pet02 확률 저장값"), Data02->BaseStats.BaseValues.FindRef(EPetStatType::CriticalRate), 0.5f);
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
	// 테스트 전용 행은 직접 지급용 ID 조회에서만 노출
	const FName DebugWeaponId(TEXT("P02_DebugOnlyWeapon"));
	FWeaponItemDataRow DebugWeaponRow{};
	DebugWeaponRow.ItemID = DebugWeaponId;
	DebugWeaponRow.ItemType = EItemType::Weapon;
	DebugWeaponRow.WeaponType = EWeaponType::Fire;
	DebugWeaponRow.bDebugOnly = true;
	WeaponTable->AddRow(DebugWeaponId, DebugWeaponRow);

	Items->InitializeItemPoolSubsystem(WeaponTable, 1);
	const FWeaponItemDataRow* DebugWeapon = Items->GetWeaponItemDataRowByID(DebugWeaponId);
	TestTrue(TEXT("테스트 무기는 ID로 조회"), DebugWeapon && DebugWeapon->bDebugOnly);
	const TArray<FItemDataHandle> RandomWeapons = Items->GetRandomWeaponItemData(WeaponTable->GetRowNames().Num());
	TestFalse(TEXT("테스트 무기는 상점 및 보상 무기 추첨에서 제외"), RandomWeapons.ContainsByPredicate([DebugWeaponId](const FItemDataHandle& Item)
	{
		return Item.ItemRowName == DebugWeaponId;
	}));
	TestTrue(TEXT("기존 Fire 무기는 추첨 후보 유지"), RandomWeapons.ContainsByPredicate([](const FItemDataHandle& Item)
	{
		return Item.ItemRowName == TEXT("Weapon_Fire_01");
	}));

	UDataTable* StatTable = NewObject<UDataTable>(GameInstance);
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	FStatItemDataRow StatRow;
	StatRow.ItemType = EItemType::Stat;
	StatRow.ItemCost = 0;
	FStatModifier Mod;
	Mod.Value = 20.f;
	StatRow.StatModifiers.Add(Mod);
	StatTable->AddRow(TEXT("P02_Add20"), StatRow);
	StatRow.StatModifiers[0].Value = std::numeric_limits<float>::quiet_NaN();
	StatTable->AddRow(TEXT("P02_BadStat"), StatRow);
	Items->InitializeItemPoolSubsystem(StatTable, 0);
	APawn* OwnerPawn = World->SpawnActor<APawn>();
	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;
	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_02"), Data02);
	APetCompanionCharacter* OtherPet = Manager->SpawnAndAddPet(TEXT("Pet_01"), Data01);
	if (!TestNotNull(TEXT("Pet"), Pet) || !TestNotNull(TEXT("Other Pet"), OtherPet))
	{
		return false;
	}
	UPetItemComponent* Inventory = Pet->GetItemComponent();
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	UPetStatComponent* Stats = Pet->GetStatComponent();
	for (APetCompanionCharacter* ReadyPet : { Pet, OtherPet })
	{
		if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(ReadyPet->GetController()))
		{
			AI->GetBrainComponent()->StopLogic(TEXT("P02 고정 입력"));
		}
	}
	const FWeaponItemDataRow* FireRow = Items->GetWeaponItemDataRowByID(TEXT("Weapon_Fire_01"));
	UPetFireWeaponItemDataAsset* FireData = FireRow ? Cast<UPetFireWeaponItemDataAsset>(FireRow->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
	if (!TestNotNull(TEXT("Fire DA"), FireData))
	{
		return false;
	}
	const TSubclassOf<ABaseProjectile> BulletClass = FireData->ProjectileClass;
	int32 Received = 0;
	Manager->OnPetItemReceived.AddLambda([&Received](APetCompanionCharacter*) { ++Received; });
	const FGuid OldId = Inventory->GetLastAddedInstanceId();
	ABaseWeapon* OldWeapon = Combat->DefaultWeaponClassTest;
	const FItemDataHandle Fire { EItemType::Weapon, TEXT("Weapon_Fire_01") };
	const FItemDataHandle Water { EItemType::Weapon, TEXT("Weapon_Water_01") };
	const FItemDataHandle Add20 { EItemType::Stat, TEXT("P02_Add20") };
	TestTrue(TEXT("Water 지급"), Manager->TryGiveItemToPet(Pet, Water));
	TestTrue(TEXT("이전 Actor 종료"), OldWeapon->IsActorBeingDestroyed());
	TestEqual(TEXT("교체 후 단일 레코드"), Inventory->GetOwnedItems().Num(), 1);
	TestFalse(TEXT("과거 GUID 제거 거부"), Manager->TryRemoveItemFromPet(Pet, OldId));
	for (int32 Index = 0; Index < 5; ++Index)
	{
		TestTrue(TEXT("동일 무기 연속 지급"), Manager->TryGiveItemToPet(Pet, Fire));
		TestEqual(TEXT("동일 무기 단일 레코드"), Inventory->GetOwnedItems().Num(), 1);
	}
	TestEqual(TEXT("공유 풀 임대 균형"), Pool->GetPoolUseCount(BulletClass), 2);
	const FGuid GoodId = Inventory->GetLastAddedInstanceId();
	ABaseWeapon* GoodWeapon = Combat->DefaultWeaponClassTest;
	const int32 BeforeFailures = Received;
	FGuid FailedId = FGuid::NewGuid();
	TestFalse(TEXT("없는 행 거부"), Inventory->TryAddItem({ EItemType::Weapon, TEXT("P02_Missing") }, FailedId));
	TestFalse(TEXT("실패 output GUID 무효"), FailedId.IsValid());
	for (int32 Case = 0; Case < 3; ++Case)
	{
		FWeaponItemDataRow BadRow = *FireRow;
		UPetFireWeaponItemDataAsset* BadData = DuplicateObject<UPetFireWeaponItemDataAsset>(FireData, GameInstance);
		if (Case == 0)
		{
			BadRow.WeaponItemDataAsset.Reset();
		}
		else
		{
			if (Case == 1)
			{
				BadData->WeaponClass = nullptr;
			}
			if (Case == 2)
			{
				BadData->ProjectileClass = nullptr;
			}
			BadRow.WeaponItemDataAsset = BadData;
		}
		WeaponTable->AddRow(TEXT("P02_BadWeapon"), BadRow);
		TestFalse(TEXT("불량 무기 지급 거부"), Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("P02_BadWeapon") }));
		TestEqual(TEXT("실패 후 기존 Actor"), Combat->DefaultWeaponClassTest.Get(), GoodWeapon);
		TestTrue(TEXT("실패 후 기존 Actor 생존"), IsValid(GoodWeapon) && !GoodWeapon->IsActorBeingDestroyed());
		TestEqual(TEXT("실패 후 기존 GUID"), Inventory->GetLastAddedInstanceId(), GoodId);
		TestEqual(TEXT("실패 후 공유 참조"), Pool->GetPoolUseCount(BulletClass), 2);
	}
	TestEqual(TEXT("실패 통지 없음"), Received, BeforeFailures);
	TestFalse(TEXT("다른 Pet GUID 제거 거부"), Manager->TryRemoveItemFromPet(OtherPet, GoodId));
	TestFalse(TEXT("잘못된 Stat 거부"), Manager->TryGiveItemToPet(Pet, { EItemType::Stat, TEXT("P02_BadStat") }));
	const float BeforeAttack = Stats->GetFinalStat(EPetStatType::AttackPower);
	bool bReentryGranted = true;
	bool bViewConsistent = false;
	const FDelegateHandle ReentryHandle = Stats->OnStatChanged.AddLambda([&](EPetStatType Type, float Value)
	{
		bViewConsistent = Inventory->GetOwnedItems().Num() == 2 && Stats->GetFinalStats().FindRef(Type) == Value;
		bReentryGranted = Manager->TryGiveItemToPet(Pet, Add20);
	});
	TestTrue(TEXT("Stat 지급"), Manager->TryGiveItemToPet(Pet, Add20));
	Stats->OnStatChanged.Remove(ReentryHandle);
	TestTrue(TEXT("알림은 인벤토리와 스탯 확정 후"), bViewConsistent);
	TestFalse(TEXT("반영 중 재지급 차단"), bReentryGranted);
	TestEqual(TEXT("지급 스탯 반영"), Stats->GetFinalStat(EPetStatType::AttackPower), BeforeAttack + 20.f);
	const FGuid StatId = Inventory->GetLastAddedInstanceId();
	TestTrue(TEXT("Stat 제거"), Manager->TryRemoveItemFromPet(Pet, StatId));
	TestEqual(TEXT("제거 스탯 원복"), Stats->GetFinalStat(EPetStatType::AttackPower), BeforeAttack);

	UPlayerExperienceComponent* Money = NewObject<UPlayerExperienceComponent>(OwnerPawn);
	FEnemyRewardPayload Reward;
	Reward.GoldReward = 100;
	Money->OnEnemyKilledHandler(Reward);
	int32 CommitCalls = 0;
	TestFalse(TEXT("잔액 부족"), Money->TrySpendGoldForPurchase(101, [&]() { ++CommitCalls; return true; }));
	TestFalse(TEXT("음수 가격"), Money->TrySpendGoldForPurchase(-1, [&]() { ++CommitCalls; return true; }));
	TestEqual(TEXT("검증 실패 콜백 없음"), CommitCalls, 0);
	TestFalse(TEXT("지급 실패 환불"), Money->TrySpendGoldForPurchase(30, [&]()
	{
		return Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("P02_Missing") });
	}));
	TestEqual(TEXT("실패 잔액 유지"), Money->GetCurrentGold(), 100);
	TestTrue(TEXT("지급 성공 차감"), Money->TrySpendGoldForPurchase(30, [&]()
	{
		TestFalse(TEXT("구매 중 기존 소비 재진입 차단"), Money->TrySpendGold(1));
		TestFalse(TEXT("구매 중 구매 재진입 차단"), Money->TrySpendGoldForPurchase(1, []() { return true; }));
		return Manager->TryGiveItemToPet(Pet, Fire);
	}));
	TestEqual(TEXT("차감 1회"), Money->GetCurrentGold(), 70);
	TestFalse(TEXT("실패 중 추가 보상 보존"), Money->TrySpendGoldForPurchase(20, [&]()
	{
		Reward.GoldReward = 7;
		Money->OnEnemyKilledHandler(Reward);
		return false;
	}));
	TestEqual(TEXT("예약 환불과 추가 보상"), Money->GetCurrentGold(), 77);

	Mod.StatType = EPetStatType::AttackSpeed;
	Mod.ModType = EStatModifierType::Override;
	Mod.Value = 0.f;
	const FGuid SpeedSource = FGuid::NewGuid();
	Stats->ReplaceModifiersForSource(SpeedSource, MakeArrayView(&Mod, 1));
	ABaseEnemyCharacter* Target = World->SpawnActor<ABaseEnemyCharacter>();
	FEnemyDataRow TargetRow {};
	TargetRow.Health = 10000.f;
	TargetRow.MovementSpeed = 0.f;
	TargetRow.RewardExp = 0.f;
	TargetRow.RewardGold = 0;
	TestTrue(TEXT("P02 대상 데이터 준비"), Target->TryInitializeEnemy(TargetRow, FWaveDifficultyValues()));
	Target->SetActorLocation(Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
	TestTrue(TEXT("P02 대상 전투 준비"), Target->MarkEnemyCombatReady());
	TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Target), 1));
	Combat->OnAttack(Target->GetActorLocation());
	int32 Total = 0, Active = 0, Inactive = 0;
	World->GetTimerManager().Tick(0.5f);
	Pool->GetPoolStats(BulletClass, Total, Active, Inactive);
	TestEqual(TEXT("공속0 직접·타이머 발사 없음"), Active, 0);
	Stats->RemoveModifiersForSource(SpeedSource);
	{
		// TimerManager는 같은 엔진 프레임에 두 번 Tick하지 않으므로 다음 프레임을 명시합니다.
		TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
		World->GetTimerManager().Tick(0.5f);
	}
	Pool->GetPoolStats(BulletClass, Total, Active, Inactive);
	TestTrue(TEXT("공속 복구 후 타이머 재시작"), Active > 0);
	Combat->ClearAttackTarget();
	const FGuid CritSource = FGuid::NewGuid();
	Mod.StatType = EPetStatType::CriticalRate;
	for (const float Rate : { 0.f, 1.f })
	{
		if (const TArray<AActor*>* Projectiles = Pool->GetActorPools().Find(BulletClass))
		{
			for (AActor* Projectile : *Projectiles)
			{
				if (IsValid(Projectile) && !Projectile->IsHidden())
				{
					Pool->ReturnPoolActor(Projectile);
				}
			}
		}
		Mod.Value = Rate;
		Stats->ReplaceModifiersForSource(CritSource, MakeArrayView(&Mod, 1));
		TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Target), 1));
		Combat->StopAttack();
		Combat->OnAttack(Target->GetActorLocation());
		ABaseProjectile* Fired = nullptr;
		if (const TArray<AActor*>* Projectiles = Pool->GetActorPools().Find(BulletClass))
		{
			for (AActor* Projectile : *Projectiles)
			{
				if (IsValid(Projectile) && !Projectile->IsHidden())
				{
					Fired = Cast<ABaseProjectile>(Projectile);
					break;
				}
			}
		}
		if (TestNotNull(TEXT("경계 확률 발사"), Fired))
		{
			TestEqual(TEXT("Combat 치명타 경계"), Fired->GetCurrentAttackInfo().bIsCritical, Rate == 1.f);
		}
	}
	Stats->RemoveModifiersForSource(CritSource);
	TestTrue(TEXT("현재 무기 제거"), Manager->TryRemoveItemFromPet(Pet, Inventory->GetOwnedItems().Last().InstanceId));
	TestNull(TEXT("장착 Actor 없음"), Combat->DefaultWeaponClassTest.Get());
	TestEqual(TEXT("현재 무기 목록 없음"), Inventory->GetOwnedItems().Num(), 0);
	TestEqual(TEXT("다른 Pet 공유 풀 유지"), Pool->GetPoolUseCount(BulletClass), 1);
	TestEqual(TEXT("다른 Pet 목록 유지"), OtherPet->GetItemComponent()->GetOwnedItems().Num(), 1);
	Manager->RemovePet(OtherPet);
	TestEqual(TEXT("마지막 임대 해제"), Pool->GetPoolUseCount(BulletClass), 0);
	Manager->RemovePet(Pet);
	return true;
}
#endif
