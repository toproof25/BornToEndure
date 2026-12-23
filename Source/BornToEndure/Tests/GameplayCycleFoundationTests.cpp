/**
 * @file GameplayCycleFoundationTests.cpp
 * @brief C01~C03 1사이클 자동 시작·안내 배너·경험치 커브·혼합 풀·선택적 FX 풀 복구 계약을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/CurveTable.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Components/StaticMeshComponent.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Data/CombatTypes.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "Data/PetBaseDataAsset.h"
#include "Item/Projectile/BulletProjectile.h"
#include "PlayerState/CombatPlayerState.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include <limits>

namespace
{
struct FGameplayCycleTestWorld
{
	UGameInstance* GameInstance = nullptr;
	UWorld* World = nullptr;
	FWorldContext* WorldContext = nullptr;

	FGameplayCycleTestWorld()
	{
		GameInstance = NewObject<UGameInstance>(GEngine);
		GameInstance->AddToRoot();
		GameInstance->InitializeStandalone();

		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GameplayCycleTestWorld"));
		World->SetGameInstance(GameInstance);
		WorldContext = &GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContext->SetCurrentWorld(World);
		WorldContext->OwningGameInstance = GameInstance;
		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		if (AWorldSettings* Settings = World->GetWorldSettings())
		{
			Settings->NotifyBeginPlay();
		}
	}

	~FGameplayCycleTestWorld()
	{
		if (World)
		{
			if (World->HasBegunPlay())
			{
				World->EndPlay(EEndPlayReason::Destroyed);
			}
			World->DestroyWorld(false);
		}
		if (WorldContext && GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}
		if (GameInstance)
		{
			GameInstance->Shutdown();
			GameInstance->RemoveFromRoot();
		}
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleAutoStartAnnouncementTest, "BornToEndure.GameplayCycle.C01.AutoStartAndAnnouncement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleAutoStartAnnouncementTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;

	// 기본값(bAutoStartGameOnBeginPlay=false)은 시작 대기 상태 유지
	ABornToEndureGameModeBase* ManualMode = Env.World->SpawnActor<ABornToEndureGameModeBase>();
	TestNotNull(TEXT("수동 GameMode 생성"), ManualMode);
	if (!ManualMode)
	{
		return false;
	}
	TestEqual(TEXT("기본 상태는 시작 대기"), ManualMode->GetGameState(), EGameState::WatingToStart);
	TestFalse(TEXT("기본값은 자동 시작 카운트다운 비활성"), ManualMode->IsPreStartCountdownActive());
	ManualMode->Destroy();

	// 자동 시작 활성화 시 지연 후 Playing 전환 및 GameStart 안내 방송 검증
	ABornToEndureGameModeBase* AutoMode = Env.World->SpawnActorDeferred<ABornToEndureGameModeBase>(
		ABornToEndureGameModeBase::StaticClass(), FTransform::Identity);
	TestNotNull(TEXT("자동 시작 GameMode 생성"), AutoMode);
	if (!AutoMode)
	{
		return false;
	}
	AutoMode->ConfigureAutoStartForTest(true, 0.2f);
	TArray<EGameAnnouncementKind> ReceivedKinds;
	AutoMode->OnGameAnnouncement.AddLambda([&ReceivedKinds](const FGameAnnouncementData& Data)
	{
		ReceivedKinds.Add(Data.Kind);
	});
	AutoMode->FinishSpawning(FTransform::Identity);

	TestTrue(TEXT("자동 시작 카운트다운 활성"), AutoMode->IsPreStartCountdownActive());
	TestEqual(TEXT("카운트다운 중에는 시작 대기"), AutoMode->GetGameState(), EGameState::WatingToStart);

	// Pending -> Active 승격 및 0.2초 경과를 프레임 카운터와 함께 진행시켜 자동 시작 확인
	uint64 TestFrame = GFrameCounter;
	for (int32 Step = 0; Step < 5; ++Step)
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
		Env.World->Tick(LEVELTICK_All, 0.1f);
	}
	TestEqual(TEXT("지연 경과 후 Playing 전환"), AutoMode->GetGameState(), EGameState::Playing);
	TestTrue(TEXT("GameStart 안내 방송 수신"), ReceivedKinds.Contains(EGameAnnouncementKind::GameStart));

	// 공용 이벤트 안내(상점·보스 등) 방송 확인
	FGameAnnouncementData BossNotice;
	BossNotice.Title = FText::FromString(TEXT("보스 출현"));
	BossNotice.Kind = EGameAnnouncementKind::BossWarning;
	AutoMode->BroadcastAnnouncement(BossNotice);
	TestTrue(TEXT("BossWarning 안내 방송 수신"), ReceivedKinds.Contains(EGameAnnouncementKind::BossWarning));

	AutoMode->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleExpCurveTest, "BornToEndure.GameplayCycle.C01.ExpCurveAndFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleExpCurveTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;

	ACombatPlayerState* PlayerState = Env.World->SpawnActor<ACombatPlayerState>();
	TestNotNull(TEXT("PlayerState 생성"), PlayerState);
	UPlayerExperienceComponent* ExpComp = PlayerState ? PlayerState->GetPlayerExperienceComponent() : nullptr;
	TestNotNull(TEXT("PlayerExperienceComponent 존재"), ExpComp);
	if (!ExpComp)
	{
		return false;
	}

	// 커브 미지정 시 기존 기본값 6000 유지
	TestEqual(TEXT("커브 미지정 시 기본 임계치"), ExpComp->GetMaxExpForLevelUpFloat(), 6000.f);
	TestFalse(TEXT("커브 미지정 상태"), ExpComp->HasLevelExpCurve());

	// 레벨별 상승 커브 테이블 구성 (Lv1=20, Lv2=40, Lv3=80)
	UCurveTable* CurveTable = NewObject<UCurveTable>(GetTransientPackage());
	FSimpleCurve& Curve = CurveTable->AddSimpleCurve(TEXT("RequiredExp"));
	Curve.AddKey(1.f, 20.f);
	Curve.AddKey(2.f, 40.f);
	Curve.AddKey(3.f, 80.f);

	TestTrue(TEXT("커브 적용 성공"), ExpComp->SetLevelExpCurve(CurveTable, TEXT("RequiredExp")));
	TestEqual(TEXT("레벨 1 필요 EXP"), ExpComp->GetMaxExpForLevelUpFloat(), 20.f);

	// 25 EXP 획득 -> 레벨 2, 잔여 5, 다음 임계치 40
	FEnemyRewardPayload Reward1;
	Reward1.ExpReward = 25.f;
	Reward1.GoldReward = 10;
	ExpComp->OnEnemyKilledHandler(Reward1);
	TestEqual(TEXT("레벨 2 도달"), ExpComp->GetCurrentLevel(), 2);
	TestEqual(TEXT("레벨 2 잔여 EXP"), ExpComp->GetCurrentEXP(), 5.f);
	TestEqual(TEXT("레벨 2 필요 EXP 갱신"), ExpComp->GetMaxExpForLevelUpFloat(), 40.f);

	// 40 EXP 추가 획득 -> 레벨 3, 잔여 5, 다음 임계치 80
	FEnemyRewardPayload Reward2;
	Reward2.ExpReward = 40.f;
	Reward2.GoldReward = 10;
	ExpComp->OnEnemyKilledHandler(Reward2);
	TestEqual(TEXT("레벨 3 도달"), ExpComp->GetCurrentLevel(), 3);
	TestEqual(TEXT("레벨 3 잔여 EXP"), ExpComp->GetCurrentEXP(), 5.f);
	TestEqual(TEXT("레벨 3 필요 EXP 갱신"), ExpComp->GetMaxExpForLevelUpFloat(), 80.f);

	// 잘못된 커브 행 지정 시 기본값으로 안전 폴백
	ExpComp->SetLevelExpCurve(CurveTable, TEXT("InvalidRow"));
	TestEqual(TEXT("잘못된 행 폴백"), ExpComp->GetMaxExpForLevelUpFloat(), 6000.f);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleMixedPoolTest, "BornToEndure.GameplayCycle.C02.MixedPoolAndStatFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleMixedPoolTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;
	UItemPoolSubsystem* Pool = Env.GameInstance->GetSubsystem<UItemPoolSubsystem>();
	TestNotNull(TEXT("ItemPoolSubsystem 존재"), Pool);
	if (!Pool)
	{
		return false;
	}

	// 스탯 테이블: 일반 2종 + 음수가격 1종 + 디버그전용 1종
	UDataTable* StatTable = NewObject<UDataTable>(GetTransientPackage());
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	auto AddStatRow = [StatTable](FName Id, int32 Cost, bool bDebugOnly)
	{
		FStatItemDataRow Row;
		Row.ItemID = Id;
		Row.ItemType = EItemType::Stat;
		Row.ItemCost = Cost;
		Row.bDebugOnly = bDebugOnly;
		StatTable->AddRow(Id, Row);
	};
	AddStatRow(TEXT("Stat_A"), 15, false);
	AddStatRow(TEXT("Stat_B"), 25, false);
	AddStatRow(TEXT("Stat_Negative"), -5, false);
	AddStatRow(TEXT("Stat_Debug"), 10, true);

	// 무기 테이블: 일반 1종 + 디버그전용 1종
	UDataTable* WeaponTable = NewObject<UDataTable>(GetTransientPackage());
	WeaponTable->RowStruct = FWeaponItemDataRow::StaticStruct();
	auto AddWeaponRow = [WeaponTable](FName Id, int32 Cost, bool bDebugOnly)
	{
		FWeaponItemDataRow Row;
		Row.ItemID = Id;
		Row.ItemType = EItemType::Weapon;
		Row.ItemCost = Cost;
		Row.bDebugOnly = bDebugOnly;
		WeaponTable->AddRow(Id, Row);
	};
	AddWeaponRow(TEXT("Weapon_A"), 20, false);
	AddWeaponRow(TEXT("Weapon_Debug"), 20, true);

	// 재초기화 시 중복 누적 방지 및 bDebugOnly 필터 확인
	Pool->InitializeItemPoolSubsystem(StatTable, 0);
	Pool->InitializeItemPoolSubsystem(StatTable, 0);
	Pool->InitializeItemPoolSubsystem(WeaponTable, 1);

	TestEqual(TEXT("재초기화 후 스탯 후보 수(디버그 제외)"), Pool->StatItemDataList.Num(), 3);
	TestNotNull(TEXT("디버그 스탯 행도 직접 조회 가능"), Pool->GetStatItemDataRowByID(TEXT("Stat_Debug")));

	// 통합 추첨: 스탯 3 + 무기 1 = 4, 중복 없음, 디버그 행 제외
	const TArray<FItemDataHandle> Mixed = Pool->GetRandomItemData(10);
	TestEqual(TEXT("혼합 추첨 개수"), Mixed.Num(), 4);
	bool bHasStat = false;
	bool bHasWeapon = false;
	bool bHasDebug = false;
	for (const FItemDataHandle& Handle : Mixed)
	{
		bHasStat |= (Handle.ItemType == EItemType::Stat);
		bHasWeapon |= (Handle.ItemType == EItemType::Weapon);
		bHasDebug |= (Handle.ItemRowName == TEXT("Stat_Debug") || Handle.ItemRowName == TEXT("Weapon_Debug"));
	}
	TestTrue(TEXT("혼합 추첨에 스탯 포함"), bHasStat);
	TestTrue(TEXT("혼합 추첨에 무기 포함"), bHasWeapon);
	TestFalse(TEXT("혼합 추첨에서 디버그 행 제외"), bHasDebug);

	// 상점 추첨: 음수 가격 행 추가 제외 (스탯 2 + 무기 1 = 3)
	const TArray<FItemDataHandle> StoreOffers = Pool->GetRandomStoreItemData(10);
	TestEqual(TEXT("상점 추첨 개수(음수 가격 제외)"), StoreOffers.Num(), 3);
	const bool bHasNegative = StoreOffers.ContainsByPredicate([](const FItemDataHandle& Handle)
	{
		return Handle.ItemRowName == TEXT("Stat_Negative");
	});
	TestFalse(TEXT("상점 추첨에서 음수 가격 제외"), bHasNegative);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleOptionalFXTest, "BornToEndure.GameplayCycle.C03.OptionalFXAndProjectilePoolReset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleOptionalFXTest::RunTest(const FString& Parameters)
{
	// 신규 선택적 FX 필드가 모두 비어 있는 스킬 DA 검증 통과 확인
	UPetActiveSkillDataAsset* Skill = NewObject<UPetActiveSkillDataAsset>(GetTransientPackage());
	Skill->SkillId = TEXT("Skill_OptionalFX_Test");
	Skill->Target = EPetActiveSkillTarget::Self;
	Skill->CooldownSeconds = 5.f;
	FPetSkillAreaDamageEffect AreaEffect;
	AreaEffect.RadiusCm = 250.f;
	AreaEffect.Damage = 50.f;
	Skill->Effects.Add(FInstancedStruct::Make(AreaEffect));
	TArray<FString> Errors;
	TestTrue(TEXT("FX 미지정 스킬 DA 검증 통과"), Skill->ValidateDefinition(Errors));
	TestEqual(TEXT("오류 없음"), Errors.Num(), 0);

	// 발사체 DA 메시 오버라이드 적용 후 풀 반환 시 기본 메시 복구 검증
	FGameplayCycleTestWorld Env;
	UStaticMesh* DefaultMesh = NewObject<UStaticMesh>(GetTransientPackage());
	UStaticMesh* OverrideMesh = NewObject<UStaticMesh>(GetTransientPackage());
	ABulletProjectile* Projectile = Env.World->SpawnActorDeferred<ABulletProjectile>(
		ABulletProjectile::StaticClass(), FTransform::Identity);
	TestNotNull(TEXT("테스트 발사체 생성"), Projectile);
	if (!Projectile || !Projectile->ProjectileMesh)
	{
		return false;
	}
	Projectile->ProjectileMesh->SetStaticMesh(DefaultMesh);
	Projectile->FinishSpawning(FTransform::Identity);

	// BeginPlay 스냅샷 이후 오버라이드 적용
	FProjectilePresentationOverrides Overrides;
	Overrides.MeshOverride = OverrideMesh;
	Projectile->ApplyPresentationOverrides(Overrides);
	TestEqual(TEXT("오버라이드 메시 적용"), Projectile->ProjectileMesh->GetStaticMesh().Get(), OverrideMesh);

	// 풀 반환(Deactivate) 시 기본 메시로 복구 확인
	IPoolable::Execute_DeactivateActor(Projectile);
	TestEqual(TEXT("풀 반환 후 기본 메시 원복"), Projectile->ProjectileMesh->GetStaticMesh().Get(), DefaultMesh);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameplayCycleStoreStatTransactionTest, "BornToEndure.GameplayCycle.C02.StoreStatPurchaseAndRefund",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameplayCycleStoreStatTransactionTest::RunTest(const FString& Parameters)
{
	FGameplayCycleTestWorld Env;
	UItemPoolSubsystem* Pool = Env.GameInstance->GetSubsystem<UItemPoolSubsystem>();
	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UDataTable* SourceWeapons = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	UPetBaseDataAsset* PetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
	if (!TestNotNull(TEXT("ItemPoolSubsystem"), Pool) || !TestNotNull(TEXT("PetClass"), PetClass)
		|| !TestNotNull(TEXT("DT_WeaponItem"), SourceWeapons) || !TestNotNull(TEXT("DA_Pet_Test_02"), PetData))
	{
		return false;
	}

	// 동기 소환용 무효과 무기 복제 테이블 및 스탯 테이블 준비
	UDataTable* WeaponTable = DuplicateObject<UDataTable>(SourceWeapons, Env.GameInstance);
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> StarterWeapon = InstallEffectlessWeaponFixture(*WeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("StarterWeapon fixture"), StarterWeapon.Get()))
	{
		return false;
	}
	Pool->InitializeItemPoolSubsystem(WeaponTable, 1);

	UDataTable* StatTable = NewObject<UDataTable>(Env.GameInstance);
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	FStatItemDataRow GoodStat;
	GoodStat.ItemID = TEXT("C02_Stat_Good");
	GoodStat.ItemType = EItemType::Stat;
	GoodStat.ItemCost = 20;
	FStatModifier AtkMod;
	AtkMod.StatType = EPetStatType::AttackPower;
	AtkMod.ModType = EStatModifierType::Additive;
	AtkMod.Value = 25.f;
	GoodStat.StatModifiers.Add(AtkMod);
	StatTable->AddRow(GoodStat.ItemID, GoodStat);

	FStatItemDataRow BadStat;
	BadStat.ItemID = TEXT("C02_Stat_NaN");
	BadStat.ItemType = EItemType::Stat;
	BadStat.ItemCost = 20;
	FStatModifier NaNMod = AtkMod;
	NaNMod.Value = std::numeric_limits<float>::quiet_NaN();
	BadStat.StatModifiers.Add(NaNMod);
	StatTable->AddRow(BadStat.ItemID, BadStat);
	Pool->InitializeItemPoolSubsystem(StatTable, 0);

	// 플레이어 재화 및 펫 준비
	ACombatPlayerState* PS = Env.World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* ExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	APawn* OwnerPawn = Env.World->SpawnActor<APawn>();
	UPetManagerComponent* Manager = OwnerPawn ? NewObject<UPetManagerComponent>(OwnerPawn) : nullptr;
	if (!TestNotNull(TEXT("ExpComp"), ExpComp) || !TestNotNull(TEXT("PetManager"), Manager))
	{
		return false;
	}
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;
	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_02"), PetData);
	if (!TestNotNull(TEXT("Spawned Pet"), Pet))
	{
		return false;
	}
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController()); AI && AI->GetBrainComponent())
	{
		AI->GetBrainComponent()->StopLogic(TEXT("C02 테스트 고정"));
	}

	// 골드 50 지급 후 정상 스탯 아이템 동기 구매 검증
	FEnemyRewardPayload SeedGold;
	SeedGold.GoldReward = 50;
	ExpComp->OnEnemyKilledHandler(SeedGold);
	const float InitialAtk = Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower);
	const int32 InitialItems = Pet->GetItemComponent()->GetOwnedItems().Num();

	bool bSoldFlag = false;
	const bool bBoughtGood = ExpComp->TrySpendGoldForPurchase(GoodStat.ItemCost, [&]()
	{
		bSoldFlag = true;
		const bool bGranted = Manager->TryGiveItemToPet(Pet, {EItemType::Stat, GoodStat.ItemID});
		if (!bGranted)
		{
			bSoldFlag = false;
		}
		return bGranted;
	});
	TestTrue(TEXT("정상 스탯 아이템 구매 성공"), bBoughtGood);
	TestTrue(TEXT("정상 구매 후 품절 플래그 유지"), bSoldFlag);
	TestEqual(TEXT("정상 구매 후 잔액 30"), ExpComp->GetCurrentGold(), 30);
	TestEqual(TEXT("스탯 아이템 공격력 +25 반영"), Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower), InitialAtk + 25.f);
	TestEqual(TEXT("보유 아이템 1 증가"), Pet->GetItemComponent()->GetOwnedItems().Num(), InitialItems + 1);

	// 실패하는 스탯 아이템(NaN) 구매 시 골드 100% 환불 및 품절 원복 검증
	bool bBadSoldFlag = false;
	const bool bBoughtBad = ExpComp->TrySpendGoldForPurchase(BadStat.ItemCost, [&]()
	{
		bBadSoldFlag = true;
		const bool bGranted = Manager->TryGiveItemToPet(Pet, {EItemType::Stat, BadStat.ItemID});
		if (!bGranted)
		{
			bBadSoldFlag = false;
		}
		return bGranted;
	});
	TestFalse(TEXT("잘못된 스탯 아이템 구매 실패"), bBoughtBad);
	TestFalse(TEXT("실패 구매 품절 플래그 원복"), bBadSoldFlag);
	TestEqual(TEXT("실패 구매 골드 100% 환불(30 유지)"), ExpComp->GetCurrentGold(), 30);
	TestEqual(TEXT("실패 구매 후 공격력 불변"), Pet->GetStatComponent()->GetFinalStat(EPetStatType::AttackPower), InitialAtk + 25.f);
	TestEqual(TEXT("실패 구매 후 보유 아이템 수 불변"), Pet->GetItemComponent()->GetOwnedItems().Num(), InitialItems + 1);

	return true;
}

#endif
