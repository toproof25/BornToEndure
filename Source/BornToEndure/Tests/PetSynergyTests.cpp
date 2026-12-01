/**
 * @file PetSynergyTests.cpp
 * @brief 격리 월드에서 Pet의 시너지 집계, 단계 전환 및 Source 정리를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Reverse.h"
#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Misc/ScopeExit.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetStatComponent.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetSynergyDataAsset.h"
#include "Engine/DamageEvents.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetSynergyTest, "BornToEndure.Pet.P06.Synergy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetSynergyTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> WaterWeaponFixture;

	// 원본을 저장하지 않는 게임 월드와 테스트 행 준비
	AddInfo(TEXT("[P06] 테스트 시작"));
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
	if (!TestTrue(TEXT("격리 GameMode 준비"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	UItemPoolSubsystem* Items = GameInstance->GetSubsystem<UItemPoolSubsystem>();
	const UDataTable* WeaponTable = LoadObject<UDataTable>(
		nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	const UPetBaseDataAsset* OriginalPet = LoadObject<UPetBaseDataAsset>(
		nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
	if (!TestNotNull(TEXT("아이템 서브시스템"), Items) || !TestNotNull(TEXT("무기 테이블"), WeaponTable)
		|| !TestNotNull(TEXT("Pet 기본 정의"), OriginalPet))
	{
		return false;
	}
	UDataTable* TestWeaponTable = DuplicateObject<UDataTable>(WeaponTable, GameInstance);
	FireWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), FireWeaponFixture.Get()))
	{
		return false;
	}
	WaterWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Water_01"));
	if (!TestNotNull(TEXT("동기 장착용 Water DA 사본"), WaterWeaponFixture.Get()))
	{
		return false;
	}
	Items->InitializeItemPoolSubsystem(TestWeaponTable, 1);

	const FGameplayTag Fire = FGameplayTag::RequestGameplayTag(TEXT("Item.Synergy.FireSet"));
	const FGameplayTag Ice = FGameplayTag::RequestGameplayTag(TEXT("Item.Synergy.IceSet"));
	const FGameplayTag Parent = FGameplayTag::RequestGameplayTag(TEXT("Item.Synergy"));
	UDataTable* StatTable = NewObject<UDataTable>(GameInstance);
	StatTable->RowStruct = FStatItemDataRow::StaticStruct();
	FStatItemDataRow FireStat;
	FireStat.ItemType = EItemType::Stat;
	FireStat.SynergyTags.AddTag(Fire);
	FireStat.SynergyTags.AddTag(Ice);
	FStatModifier ItemOverride;
	ItemOverride.StatType = EPetStatType::AttackPower;
	ItemOverride.ModType = EStatModifierType::Override;
	ItemOverride.Value = 17.f;
	FireStat.StatModifiers.Add(ItemOverride);
	const FName FireRow(TEXT("P06_Fire"));
	StatTable->AddRow(FireRow, FireStat);
	Items->InitializeItemPoolSubsystem(StatTable, 0);

	UPetBaseDataAsset* TestPet = DuplicateObject<UPetBaseDataAsset>(OriginalPet, GameInstance);
	TestPet->StartWeaponID = TEXT("Weapon_Fire_01");
	TestPet->BaseStats.BaseValues.Add(EPetStatType::Defense, 100.f);
	TestPet->BaseStats.BaseValues.Add(EPetStatType::MaxHealth, 100.f);
	TestPet->BaseStats.BaseValues.Add(EPetStatType::CurrentHealth, 160.f);
	APawn* Owner = World->SpawnActor<APawn>();
	APetCompanionCharacter* First = World->SpawnActor<APetCompanionCharacter>();
	APetCompanionCharacter* Second = World->SpawnActor<APetCompanionCharacter>();
	if (!TestNotNull(TEXT("Owner"), Owner) || !TestNotNull(TEXT("첫 번째 Pet"), First)
		|| !TestNotNull(TEXT("두 번째 Pet"), Second)
		|| !TestTrue(TEXT("첫 번째 시작 무기"), First->TryInitializePet(TEXT("Pet_01"), TestPet, Owner, FGuid::NewGuid()))
		|| !TestTrue(TEXT("두 번째 시작 무기"), Second->TryInitializePet(TEXT("Pet_01"), TestPet, Owner, FGuid::NewGuid())))
	{
		return false;
	}

	UPetItemComponent* Item = First->GetItemComponent();
	UPetItemComponent* OtherItem = Second->GetItemComponent();
	UPetStatComponent* Stats = First->GetStatComponent();
	UPetStatComponent* OtherStats = Second->GetStatComponent();
	for (UPetItemComponent* Inventory : {Item, OtherItem})
	{
		// 실제 로드는 PIE에서 확인하고 자동화는 완료 순서를 고정
		++Inventory->SynergyLoadRevision;
		if (Inventory->SynergyLoadHandle)
		{
			Inventory->SynergyLoadHandle->CancelHandle();
			Inventory->SynergyLoadHandle.Reset();
		}
		Inventory->AllSynergyData.Reset();
		Inventory->bSynergyDataReady = false;
	}

	const auto MakeDefinition = [&](FName Name, FGameplayTag Tag, int32 Count, FGameplayTag Group = {}, int32 Tier = 0)
	{
		UPetSynergyDataAsset* Definition = NewObject<UPetSynergyDataAsset>(GameInstance, Name);
		Definition->RequiredTagCounts.Add(Tag, Count);
		Definition->SynergyGroup = Group;
		Definition->TierThreshold = Tier;
		return Definition;
	};
	const auto AddBonus = [](UPetSynergyDataAsset* Definition, EPetStatType Type, float Value,
		EStatModifierType Operation = EStatModifierType::Additive)
	{
		FStatModifier& Modifier = Definition->StatBonuses.AddDefaulted_GetRef();
		Modifier.StatType = Type;
		Modifier.ModType = Operation;
		Modifier.Value = Value;
	};

	UPetSynergyDataAsset* Legacy = MakeDefinition(TEXT("P06_Legacy"), Fire, 1);
	Legacy->bCountEquippedWeapon = true;
	AddBonus(Legacy, EPetStatType::Defense, 999.f);
	UPetSynergyDataAsset* Tier5 = MakeDefinition(TEXT("P06_A_Tier5"), Fire, 5, Fire, 5);
	Tier5->RequiredTagCounts.Add(Ice, 5);
	Tier5->Priority = 10;
	AddBonus(Tier5, EPetStatType::MaxHealth, 80.f);
	AddBonus(Tier5, EPetStatType::AttackPower, 50.f, EStatModifierType::Override);
	UPetSynergyDataAsset* Tier5Tie = MakeDefinition(TEXT("P06_Z_Tier5"), Fire, 5, Fire, 5);
	Tier5Tie->Priority = 10;
	UPetSynergyDataAsset* Tier5LowPriority = MakeDefinition(TEXT("P06_0_Tier5"), Fire, 5, Fire, 5);
	UPetSynergyDataAsset* Tier10 = MakeDefinition(TEXT("P06_Tier10"), Fire, 10, Fire, 10);
	Tier10->Priority = 10;
	AddBonus(Tier10, EPetStatType::MaxHealth, 100.f);
	AddBonus(Tier10, EPetStatType::AttackPower, 100.f, EStatModifierType::Override);
	UPetSynergyDataAsset* IceBonus = MakeDefinition(TEXT("P06_Ice"), Ice, 4, Ice, 4);
	AddBonus(IceBonus, EPetStatType::Defense, 15.f);
	AddBonus(IceBonus, EPetStatType::AttackPower, 35.f, EStatModifierType::Override);
	UPetSynergyDataAsset* ParentOnly = MakeDefinition(TEXT("P06_Parent"), Parent, 1);
	UPetSynergyDataAsset* BadCount = MakeDefinition(TEXT("P06_BadCount"), Fire, 0);
	UPetSynergyDataAsset* Duplicate = MakeDefinition(TEXT("P06_Duplicate"), Fire, 1);
	TArray<UPetSynergyDataAsset*> Definitions{Tier5Tie, Legacy, Tier5, ParentOnly, BadCount,
		Tier5LowPriority, Tier10, IceBonus, Duplicate, Duplicate};

	const auto Active = [](const UPetItemComponent* Inventory, const UPetSynergyDataAsset* Definition)
	{
		return Inventory->ActiveSynergySources.Contains(Definition->GetPrimaryAssetId());
	};
	const auto SourceFor = [](const UPetItemComponent* Inventory, const UPetSynergyDataAsset* Definition)
	{
		return Inventory->ActiveSynergySources.FindRef(Definition->GetPrimaryAssetId());
	};
	TArray<FGuid> Granted;
	const auto GiveStat = [&]()
	{
		FGuid Id;
		const bool bAdded = Item->TryAddItem(FItemDataHandle(EItemType::Stat, FireRow), Id);
		TestTrue(TEXT("스탯 아이템 지급"), bAdded && Id.IsValid());
		if (bAdded)
		{
			Granted.Add(Id);
		}
	};
	const auto RemoveLast = [&]()
	{
		if (TestFalse(TEXT("제거 대상 존재"), Granted.IsEmpty()))
		{
			TestTrue(TEXT("스탯 아이템 제거"), Item->TryRemoveItem(Granted.Pop()));
		}
	};

	// 로드 전 변경 및 실제 보유 태그 우선순위
	const FGuid StarterId = Item->EquippedWeaponItem->InstanceId;
	TestTrue(TEXT("로드 전 시작 무기 제거"), Item->TryRemoveItem(StarterId));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		GiveStat();
	}
	TestEqual(TEXT("로드 전에는 보너스 없음"), Stats->GetFinalStat(EPetStatType::Defense), 100.f);
	Item->AcceptSynergyDefinitions(Item->SynergyLoadRevision - 1, Definitions);
	TestFalse(TEXT("이전 세대 완료 무시"), Item->bSynergyDataReady);
	Item->AcceptSynergyDefinitions(Item->SynergyLoadRevision, Definitions);
	Algo::Reverse(Definitions);
	OtherItem->AcceptSynergyDefinitions(OtherItem->SynergyLoadRevision, Definitions);
	TestTrue(TEXT("로드 시 현재 보유 인벤토리 적용"), Active(Item, Legacy) && Active(Item, IceBonus));
	TestFalse(TEXT("하위 태그는 부모 조건과 불일치"), Active(Item, ParentOnly));
	TestFalse(TEXT("0 수량은 비활성"), Active(Item, BadCount));
	TestFalse(TEXT("중복 Asset ID는 비활성"), Active(Item, Duplicate));
	TestFalse(TEXT("태그 4에서 5단계 비활성"), Active(Item, Tier5));
	TestEqual(TEXT("독립 그룹의 방어 합성"), Stats->GetFinalStat(EPetStatType::Defense), 1114.f);
	TestEqual(TEXT("다른 Pet 시작 무기의 태그 적용"), OtherStats->GetFinalStat(EPetStatType::Defense), 1099.f);
	TestTrue(TEXT("같은 정의를 쓴 두 Pet의 Source 분리"), SourceFor(Item, Legacy) != SourceFor(OtherItem, Legacy));

	TArray<FGuid> OtherGranted;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		FGuid Id;
		if (TestTrue(TEXT("두 번째 Pet에도 5단계 조건 지급"),
			OtherItem->TryAddItem(FItemDataHandle(EItemType::Stat, FireRow), Id)))
		{
			OtherGranted.Add(Id);
		}
	}
	TestTrue(TEXT("정의 순서를 뒤집어도 동률 승자 일치"),
		Active(OtherItem, Tier5) && !Active(OtherItem, Tier5Tie) && !Active(OtherItem, Tier5LowPriority));
	for (const FGuid& Id : OtherGranted)
	{
		TestTrue(TEXT("두 번째 Pet 테스트 지급 회수"), OtherItem->TryRemoveItem(Id));
	}

	// 단계 승강, 알림 순서 및 배치의 최종 HP
	TArray<FString> TierEvents;
	bool bEventsSeeFinalState = true;
	Item->OnSynergyChanged.AddLambda([&](const UPetSynergyDataAsset* Definition, bool bActivated)
	{
		bEventsSeeFinalState &= Active(Item, Definition) == bActivated;
		if (Definition == Tier5 || Definition == Tier10)
		{
			TierEvents.Add(FString::Printf(TEXT("%d:%d"), Definition->TierThreshold, bActivated));
		}
	});
	GiveStat();
	TestTrue(TEXT("태그 5에서 복수 태그 조건과 동률 승자"), Active(Item, Tier5)
		&& !Active(Item, Tier5Tie) && !Active(Item, Tier5LowPriority));
	TestEqual(TEXT("시너지 Override가 아이템 및 낮은 우선순위 시너지에 우선"),
		Stats->GetFinalStat(EPetStatType::AttackPower), 50.f);
	TestEqual(TEXT("최대 HP 증가가 현재 HP를 회복하지 않음"), Stats->GetCurrentHealth(), 100.f);
	Stats->ApplyHealthHealing(80.f);
	const FGuid OriginalTier5Source = SourceFor(Item, Tier5);
	const int32 BeforeRepeat = TierEvents.Num();
	Item->RetrySynergyRebuild(Item->SynergyLoadRevision);
	TestEqual(TEXT("동일 입력의 단계 통지 없음"), TierEvents.Num(), BeforeRepeat);
	TestTrue(TEXT("동일 입력의 Source 보존"), SourceFor(Item, Tier5) == OriginalTier5Source);

	int32 AttackChanges = 0;
	bool bStatListenerSawNewInventory = false;
	const FDelegateHandle StatHandle = Stats->OnStatChanged.AddLambda([&](EPetStatType Type, float Value)
	{
		if (Type == EPetStatType::AttackPower)
		{
			++AttackChanges;
			bStatListenerSawNewInventory = Active(Item, Tier10) && Item->GetOwnedItems().Num() == 10 && Value == 100.f;
		}
	});
	for (int32 Index = 5; Index < 10; ++Index)
	{
		GiveStat();
	}
	Stats->OnStatChanged.Remove(StatHandle);
	TestTrue(TEXT("태그 10에서 최고 단계 선택"), Active(Item, Tier10) && !Active(Item, Tier5));
	TestEqual(TEXT("단계 교체 동안 HP 중간값 적용 없음"), Stats->GetCurrentHealth(), 180.f);
	TestEqual(TEXT("최종 공격력 단일 통지"), AttackChanges, 1);
	TestTrue(TEXT("스탯 통지는 새 인벤토리 및 활성 목록을 조회"), bStatListenerSawNewInventory);
	TestFalse(TEXT("이전 단계의 전체 수정자 회수"), Stats->GetStatModifiers().ContainsByPredicate(
		[&](const FStatModifier& Modifier) { return Modifier.SourceId == OriginalTier5Source; }));
	TestTrue(TEXT("해제 뒤 활성 순서"), TierEvents == TArray<FString>{TEXT("5:1"), TEXT("5:0"), TEXT("10:1")});

	RemoveLast();
	TestTrue(TEXT("태그 9에서 하위 단계 복원"), Active(Item, Tier5) && !Active(Item, Tier10));
	TestTrue(TEXT("재활성에 새 Source 부여"), SourceFor(Item, Tier5) != OriginalTier5Source);
	for (int32 Index = 9; Index > 4; --Index)
	{
		RemoveLast();
	}
	TestFalse(TEXT("태그 4에서 단계 보너스 해제"), Active(Item, Tier5));
	TestTrue(TEXT("이벤트 시점에 일관된 활성 목록"), bEventsSeeFinalState);
	while (!Granted.IsEmpty())
	{
		RemoveLast();
	}
	TestEqual(TEXT("모든 Source 제거 후 방어력 원복"), Stats->GetFinalStat(EPetStatType::Defense), 100.f);

	// 반복 활성과 무기 교체 시 다른 Pet 격리
	for (int32 Repeat = 0; Repeat < 3; ++Repeat)
	{
		GiveStat();
		TestEqual(TEXT("재지급으로 보너스 1회"), Stats->GetFinalStat(EPetStatType::Defense), 1099.f);
		RemoveLast();
		TestEqual(TEXT("재제거로 보너스 완전 회수"), Stats->GetFinalStat(EPetStatType::Defense), 100.f);
	}
	FGuid FireWeaponId;
	FGuid WaterWeaponId;
	TestTrue(TEXT("Fire 무기 장착"), Item->TryAddItem({EItemType::Weapon, TEXT("Weapon_Fire_01")}, FireWeaponId));
	TestEqual(TEXT("Fire 무기 태그 적용"), Stats->GetFinalStat(EPetStatType::Defense), 1099.f);
	TestTrue(TEXT("Water 무기로 교체"), Item->TryAddItem({EItemType::Weapon, TEXT("Weapon_Water_01")}, WaterWeaponId));
	TestEqual(TEXT("교체로 Fire 보너스 회수"), Stats->GetFinalStat(EPetStatType::Defense), 100.f);
	TestEqual(TEXT("다른 Pet 무기 Source 보존"), OtherStats->GetFinalStat(EPetStatType::Defense), 1099.f);

	// 거부 시 상태 보존과 종료 정리
	const FPetStatSourceUpdate InvalidUpdate{};
	TMap<EPetStatType, float> Changed;
	TestFalse(TEXT("무효 Source 배치 거부"),
		Stats->ApplyModifierBatch(MakeArrayView(&InvalidUpdate, 1), {}, Changed));
	TestTrue(TEXT("무효 배치에 변경 없음"), Changed.IsEmpty());
	TestEqual(TEXT("무효 배치 후 장착 인스턴스 보존"), Item->GetOwnedItems().Last().InstanceId, WaterWeaponId);

	const ABaseWeapon* WaterWeapon = First->GetCombatComponent()->DefaultWeaponClassTest.Get();
	Legacy->StatBonuses[0].Value = std::numeric_limits<float>::quiet_NaN();
	FGuid RejectedWeaponId;
	TestFalse(TEXT("후보 준비 후 무효 시너지 배치 거부"),
		Item->TryAddItem({EItemType::Weapon, TEXT("Weapon_Fire_01")}, RejectedWeaponId));
	Legacy->StatBonuses[0].Value = 999.f;
	TestTrue(TEXT("후보 회수 후 기존 무기·인벤토리 보존"), !RejectedWeaponId.IsValid()
		&& First->GetCombatComponent()->DefaultWeaponClassTest.Get() == WaterWeapon
		&& Item->GetOwnedItems().Last().InstanceId == WaterWeaponId);
	TestTrue(TEXT("후보 회수 후 다음 무기 교체 성공"),
		Item->TryAddItem({EItemType::Weapon, TEXT("Weapon_Fire_01")}, FireWeaponId));

	const FGuid OtherSource = SourceFor(OtherItem, Legacy);
	Second->TakeDamage(100000.f, FDamageEvent(), nullptr, nullptr);
	TestTrue(TEXT("Downed에서 시너지 Source 유지"), !Second->IsPetAlive() && SourceFor(OtherItem, Legacy) == OtherSource);
	const uint32 OldRevision = OtherItem->SynergyLoadRevision;
	Second->Destroy();
	OtherItem->AcceptSynergyDefinitions(OldRevision, Definitions);
	TestTrue(TEXT("종료 후 활성 Source와 콜백 제거"), OtherItem->ActiveSynergySources.IsEmpty()
		&& !OtherItem->SynergyLoadHandle && !OtherItem->SynergyRebuildTimer.IsValid() && !OtherItem->bSynergyDataReady);
	TestFalse(TEXT("종료 시 스탯 Source 회수"), OtherStats->GetStatModifiers().ContainsByPredicate(
		[&](const FStatModifier& Modifier) { return Modifier.SourceId == OtherSource; }));
	AddInfo(TEXT("[P06] 태그 집계·단계 승강·Source 회수·통지·로드 수명 검사 실행"));
	return true;
}

#endif
