/**
 * @file PetDamageTests.cpp
 * @brief 속성 피해와 대상 세대 및 진행 중 발사체의 풀 수명을 격리 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/DataTable.h"
#include "TimerManager.h"
#include "Components/PrimitiveComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/ElementCombatComponent.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatDamageEvent.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatElementTest, "BornToEndure.Pet.P03.Element",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatElementTest::RunTest(const FString& Parameters)
{
	UElementCombatComponent* Elements = NewObject<UElementCombatComponent>();
	const FGameplayTag Fire = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	const FGameplayTag Water = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Water"));
	FEnemyElementResistanceEntry FireEntry {};
	FireEntry.ElementTag = Fire;
	FireEntry.ResistanceValue = 0.1f;
	FEnemyElementResistanceEntry WaterEntry {};
	WaterEntry.ElementTag = Water;
	WaterEntry.ResistanceValue = 0.9f;
	Elements->InitializeElementResistance({ FireEntry, WaterEntry });
	TestEqual(TEXT("Fire100 저항10퍼센트"), Elements->CalculateDamageWithElementResistance(100.f, Fire), 90.f);
	TestTrue(TEXT("Water100 저항90퍼센트"), FMath::IsNearlyEqual(Elements->CalculateDamageWithElementResistance(100.f, Water), 10.f, 0.001f));
	for (const FName Name : { FName(TEXT("Combat.Element.Normal")), FName(TEXT("Combat.Element.Poison")), FName(TEXT("Combat.Element.Bleed")) })
	{
		TestEqual(TEXT("저항 없는 속성"), Elements->CalculateDamageWithElementResistance(100.f, FGameplayTag::RequestGameplayTag(Name)), 100.f);
	}
	TestEqual(TEXT("빈 속성 Normal"), Elements->CalculateDamageWithElementResistance(100.f, FGameplayTag()), 100.f);
	TestEqual(TEXT("비유한 피해 거부"), Elements->CalculateDamageWithElementResistance(std::numeric_limits<float>::infinity(), Fire), 0.f);
	TestEqual(TEXT("음수 피해 거부"), Elements->CalculateDamageWithElementResistance(-1.f, Fire), 0.f);
	FireEntry.ResistanceValue = 2.f;
	Elements->InitializeElementResistance({ FireEntry });
	TestEqual(TEXT("과대 저항 1 제한"), Elements->CalculateDamageWithElementResistance(100.f, Fire), 0.f);
	FireEntry.ResistanceValue = -1.f;
	Elements->InitializeElementResistance({ FireEntry });
	TestEqual(TEXT("음수 저항 0 제한"), Elements->CalculateDamageWithElementResistance(100.f, Fire), 100.f);
	FireEntry.ResistanceValue = std::numeric_limits<float>::quiet_NaN();
	Elements->InitializeElementResistance({ FireEntry });
	TestEqual(TEXT("비유한 저항 미등록"), Elements->CalculateDamageWithElementResistance(100.f, Fire), 100.f);
	Elements->InitializeElementResistance({});
	TestEqual(TEXT("저항 재초기화 잔류 없음"), Elements->CalculateDamageWithElementResistance(100.f, Water), 100.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetDamageLifecycleTest, "BornToEndure.Pet.P03.DamageLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetDamageLifecycleTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->AddToRoot();
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::EndPlayInEditor);
		GI->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GI->RemoveFromRoot();
	};
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!World->SetGameMode(URL))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
	AActor* RewardOwner = World->SpawnActor<AActor>();
	UPlayerExperienceComponent* XP = NewObject<UPlayerExperienceComponent>(RewardOwner);
	XP->RegisterEnemyPayload(Enemy);
	FEnemyDataRow Row {};
	Row.Health = 1000.f;
	Row.MovementSpeed = 0.f;
	Row.RewardExp = 10.f;
	Row.RewardGold = 20;
	FEnemyElementResistanceEntry Resistance {};
	Resistance.ElementTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Resistance.ResistanceValue = 0.1f;
	Row.ElementResistances.Add(Resistance);
	FDamageEvent Generic;
	TestFalse(TEXT("초기 피격 준비 대기"), Enemy->IsCombatReady());
	TestEqual(TEXT("준비 전 피해 거부"), Enemy->TakeDamage(100.f, Generic, nullptr, nullptr), 0.f);
	TestTrue(TEXT("데이터 초기화"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()));
	TestFalse(TEXT("초기화만으로 전투 금지"), Enemy->IsCombatReady());
	TestTrue(TEXT("명시적 준비 완료"), Enemy->MarkEnemyCombatReady());
	FCombatDamageContext Context;
	Context.AttackId = FGuid::NewGuid();
	Context.SourcePetRowName = TEXT("Pet_P03");
	Context.SourcePetInstanceId = FGuid::NewGuid();
	Context.Element = Resistance.ElementTag;
	Context.Origin = ECombatAttackOrigin::Direct;
	Context.Target = FCombatTargetRef::Capture(Enemy);
	const FCombatDamageEvent Event(Context);
	TestEqual(TEXT("피해 이벤트 타입"), Event.GetTypeID(), FCombatDamageEvent::ClassID);
	TestTrue(TEXT("기본 이벤트 타입 호환"), Event.IsOfType(FDamageEvent::ClassID));
	TestEqual(TEXT("직접 피해 Fire90"), Enemy->TakeDamage(100.f, Event, nullptr, nullptr), 90.f);
	TestEqual(TEXT("동일 공격 ID 중복 거부"), Enemy->TakeDamage(100.f, Event, nullptr, nullptr), 0.f);
	TestEqual(TEXT("Pet 행별 실제 피해"), Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_P03")), 90.f);
	TestEqual(TEXT("비치명타 보상 없음"), XP->GetCurrentGold(), 0);
	IPoolable::Execute_DeactivateActor(Enemy);
	IPoolable::Execute_ActivateActor(Enemy);
	TestTrue(TEXT("재사용 초기화"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()));
	TestTrue(TEXT("재사용 준비"), Enemy->MarkEnemyCombatReady());
	TestFalse(TEXT("이전 세대 대상 무효"), Context.Target.IsCurrent());
	TestEqual(TEXT("이전 세대 피해 거부"), Enemy->TakeDamage(100.f, Event, nullptr, nullptr), 0.f);
	Context.Target = FCombatTargetRef::Capture(Enemy);
	Context.AttackId = FGuid::NewGuid();
	TestEqual(TEXT("NaN 피해 거부"), Enemy->TakeDamage(std::numeric_limits<float>::quiet_NaN(), FCombatDamageEvent(Context), nullptr, nullptr), 0.f);
	TestEqual(TEXT("음수 피해 거부"), Enemy->TakeDamage(-1.f, FCombatDamageEvent(Context), nullptr, nullptr), 0.f);
	TestEqual(TEXT("초과 피해는 남은 HP만"), Enemy->TakeDamage(10000.f, FCombatDamageEvent(Context), nullptr, nullptr), 1000.f);
	TestEqual(TEXT("Pet 처치 Gold1회"), XP->GetCurrentGold(), 20);
	TestEqual(TEXT("Pet 처치 EXP1회"), XP->GetCurrentEXP(), 10.f);
	TestFalse(TEXT("사망 후 비활성"), Enemy->IsCombatReady());
	TestTrue(TEXT("풀 미등록 배치 적도 비활성화"), Enemy->IsHidden());
	TestEqual(TEXT("사망 중복 피해 거부"), Enemy->TakeDamage(10000.f, FCombatDamageEvent(Context), nullptr, nullptr), 0.f);
	TestEqual(TEXT("사망 중복 보상 없음"), XP->GetCurrentGold(), 20);
	IPoolable::Execute_ActivateActor(Enemy);
	Row.ElementResistances.Reset();
	TestTrue(TEXT("빈 저항 재사용 초기화"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()));
	Enemy->MarkEnemyCombatReady();
	Context.Target = FCombatTargetRef::Capture(Enemy);
	Context.AttackId = FGuid::NewGuid();
	TestEqual(TEXT("이전 Fire 저항 잔류 없음"), Enemy->TakeDamage(100.f, FCombatDamageEvent(Context), nullptr, nullptr), 100.f);
	TestEqual(TEXT("환경 피해 사망"), Enemy->TakeDamage(10000.f, Generic, nullptr, nullptr), 900.f);
	TestEqual(TEXT("비Pet 처치 Gold 없음"), XP->GetCurrentGold(), 20);
	TestEqual(TEXT("비Pet 처치 EXP 없음"), XP->GetCurrentEXP(), 10.f);
	TestTrue(TEXT("비Pet 처치도 적 제거"), Enemy->IsHidden());
	IPoolable::Execute_ActivateActor(Enemy);
	Row.Health = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("불량 적 데이터 거부"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()));
	TestFalse(TEXT("실패 후 준비 완료 거부"), Enemy->MarkEnemyCombatReady());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetProjectilePoolTest, "BornToEndure.Pet.P03.ProjectilePool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetProjectilePoolTest::RunTest(const FString& Parameters)
{
	UGameInstance* GI = NewObject<UGameInstance>(GEngine);
	GI->AddToRoot();
	GI->InitializeStandalone();
	UWorld* World = GI->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::EndPlayInEditor);
		GI->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GI->RemoveFromRoot();
	};
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!World->SetGameMode(URL))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	World->GetTimerManager().Tick(0.f);
	UItemPoolSubsystem* Items = GI->GetSubsystem<UItemPoolSubsystem>();
	UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
	UDataTable* WeaponTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	UPetBaseDataAsset* PetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr, TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	if (!TestNotNull(TEXT("Item subsystem"), Items) || !TestNotNull(TEXT("Pool"), Pool) || !TestNotNull(TEXT("Weapon DT"), WeaponTable)
		|| !TestNotNull(TEXT("Pet DA"), PetData) || !TestNotNull(TEXT("Pet class"), PetClass)) { return false; }
	Items->InitializeItemPoolSubsystem(DuplicateObject<UDataTable>(WeaponTable, GI), 1);
	APawn* OwnerPawn = World->SpawnActor<APawn>();
	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;
	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_02"), PetData);
	if (!TestNotNull(TEXT("Pet"), Pet))
	{
		return false;
	}
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	UPetStatComponent* Stats = Pet->GetStatComponent();
	const FWeaponItemDataRow* FireRow = Items->GetWeaponItemDataRowByID(TEXT("Weapon_Fire_01"));
	UPetFireWeaponItemDataAsset* FireData = FireRow ? Cast<UPetFireWeaponItemDataAsset>(FireRow->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
	if (!TestNotNull(TEXT("Fire data"), FireData))
	{
		return false;
	}
	const TSubclassOf<ABaseProjectile> Bullet = FireData->ProjectileClass;
	FStatModifier Crit;
	Crit.StatType = EPetStatType::CriticalRate;
	Crit.ModType = EStatModifierType::Override;
	Crit.Value = 0.f;
	Stats->ReplaceModifiersForSource(FGuid::NewGuid(), MakeArrayView(&Crit, 1));
	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
	FEnemyDataRow Row {};
	Row.Health = 10000.f;
	Row.MovementSpeed = 0.f;
	Row.RewardExp = 0.f;
	Row.RewardGold = 0;
	FEnemyElementResistanceEntry Resistance {};
	Resistance.ElementTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Resistance.ResistanceValue = 0.1f;
	Row.ElementResistances.Add(Resistance);
	FEnemyElementResistanceEntry WaterResistance {};
	WaterResistance.ElementTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Water"));
	WaterResistance.ResistanceValue = 0.9f;
	Row.ElementResistances.Add(WaterResistance);
	Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues());
	Enemy->SetActorLocation(Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
	Enemy->MarkEnemyCombatReady();
	ABaseProjectile* Candidate = Cast<ABaseProjectile>(Pool->RequestPoolActor(Bullet));
	if (!TestNotNull(TEXT("준비 후보"), Candidate))
	{
		return false;
	}
	TestFalse(TEXT("후보는 충돌 비활성"), Candidate->GetActorEnableCollision());
	Candidate->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("준비 전 명중 피해 없음"), Enemy->EnemyRewardPayload.PetDamageMap.IsEmpty());
	Pool->ReturnPoolActor(Candidate);
	const auto FireShot = [&]() -> ABaseProjectile*
	{
		Combat->SetAttackTarget(Enemy);
		Combat->StopAttack();
		Combat->OnAttack(Enemy->GetActorLocation());
		if (const TArray<AActor*>* Actors = Pool->GetActorPools().Find(Bullet))
		{
			for (AActor* Actor : *Actors)
			{
				if (IsValid(Actor) && !Actor->IsHidden())
				{
					return Cast<ABaseProjectile>(Actor);
				}
			}
		}
		return nullptr;
	};
	ABaseProjectile* Shot = FireShot();
	if (!TestNotNull(TEXT("실제 Combat 발사"), Shot))
	{
		return false;
	}
	const FPetAttackInfo Snapshot = Shot->GetCurrentAttackInfo();
	TestEqual(TEXT("Fire 속성 적용"), Snapshot.ElementTag, Resistance.ElementTag);
	TestTrue(TEXT("Fire10퍼센트 보너스"), FMath::IsNearlyEqual(Snapshot.FinalDamage, Stats->GetFinalStat(EPetStatType::AttackPower) * 1.1f, 0.001f));
	TestTrue(TEXT("초기 보너스 비율"), FMath::IsNearlyEqual(Stats->GetFinalStat(EPetStatType::FireDamageBonus), 0.1f));
	FStatModifier Attack;
	Attack.Value = 100.f;
	Stats->ReplaceModifiersForSource(FGuid::NewGuid(), MakeArrayView(&Attack, 1));
	TestEqual(TEXT("발사 후 Stat 변경 영향 없음"), Shot->GetCurrentAttackInfo().FinalDamage, Snapshot.FinalDamage);
	TestTrue(TEXT("발사 중 Water 교체"), Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("Weapon_Water_01") }));
	TestEqual(TEXT("구 Bullet 임대0"), Pool->GetPoolUseCount(Bullet), 0);
	TestTrue(TEXT("진행 중 탄 유지"), IsValid(Shot) && !Shot->IsActorBeingDestroyed() && !Shot->IsHidden());
	TestNull(TEXT("반환 대기 풀 신규 요청 거부"), Pool->RequestPoolActor(Bullet));
	Shot->OnProjectileHit(nullptr, Pet, Cast<UPrimitiveComponent>(Pet->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestFalse(TEXT("아군 명중 무시 후 탄 유지"), Shot->IsHidden());
	Shot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("구 무기 탄 피해·저항 보존"), FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_02")), Snapshot.FinalDamage * 0.9f, 0.001f));
	const float BeforeDuplicate = Enemy->EnemyRewardPayload.TotalDamageReceiced;
	Shot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestEqual(TEXT("동일 명중 중복 없음"), Enemy->EnemyRewardPayload.TotalDamageReceiced, BeforeDuplicate);
	TestFalse(TEXT("마지막 탄 반환 후 풀 제거"), Pool->GetActorPools().Contains(Bullet));
	FStatModifier WaterBonus;
	WaterBonus.StatType = EPetStatType::WaterDamageBonus;
	WaterBonus.Value = 0.25f;
	Stats->ReplaceModifiersForSource(FGuid::NewGuid(), MakeArrayView(&WaterBonus, 1));
	for (const FName WeaponId : { FName(TEXT("Weapon_Water_01")), FName(TEXT("Weapon_Ice_01")) })
	{
		TestTrue(TEXT("Arrow 무기 지급"), Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, WeaponId }));
		const FWeaponItemDataRow* ArrowRow = Items->GetWeaponItemDataRowByID(WeaponId);
		UPetFireWeaponItemDataAsset* ArrowData = ArrowRow ? Cast<UPetFireWeaponItemDataAsset>(ArrowRow->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
		if (!TestNotNull(TEXT("Arrow DA"), ArrowData))
		{
			return false;
		}
		Combat->SetAttackTarget(Enemy);
		Combat->StopAttack();
		Combat->OnAttack(Enemy->GetActorLocation());
		ABaseProjectile* Arrow = nullptr;
		if (const TArray<AActor*>* Actors = Pool->GetActorPools().Find(ArrowData->ProjectileClass))
		{
			for (AActor* Actor : *Actors)
			{
				if (IsValid(Actor) && !Actor->IsHidden())
				{
					Arrow = Cast<ABaseProjectile>(Actor);
					break;
				}
			}
		}
		if (!TestNotNull(TEXT("실제 Arrow 발사"), Arrow))
		{
			return false;
		}
		const bool bWater = WeaponId == TEXT("Weapon_Water_01");
		TestEqual(TEXT("Arrow 공격 속성"), Arrow->GetCurrentAttackInfo().ElementTag, FGameplayTag::RequestGameplayTag(bWater ? FName(TEXT("Combat.Element.Water")) : FName(TEXT("Combat.Element.Ice"))));
		const float ExpectedRaw = Stats->GetFinalStat(EPetStatType::AttackPower) * (bWater ? 1.25f : 1.2f);
		TestTrue(TEXT("Water 신규 스탯·Ice 보너스"), FMath::IsNearlyEqual(Arrow->GetCurrentAttackInfo().FinalDamage, ExpectedRaw, 0.001f));
		const float BeforeArrow = Enemy->EnemyRewardPayload.TotalDamageReceiced;
		Arrow->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
		const float ExpectedApplied = ExpectedRaw * (bWater ? 0.1f : 1.f);
		TestTrue(TEXT("Arrow 저항 적용·공통 명중"), FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.TotalDamageReceiced - BeforeArrow, ExpectedApplied, 0.001f));
		TestTrue(TEXT("Arrow 명중 후 반환"), Arrow->IsHidden());
	}
	Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("Weapon_Fire_01") });
	Shot = FireShot();
	if (!TestNotNull(TEXT("재등록 후 발사"), Shot))
	{
		return false;
	}
	const FTimerDelegate OldTimer = Shot->TimerDelegate;
	Pool->ReturnPoolActor(Shot);
	ABaseProjectile* Reused = FireShot();
	if (!TestNotNull(TEXT("재사용 발사"), Reused))
	{
		return false;
	}
	TestEqual(TEXT("동일 객체 재사용"), Reused, Shot);
	OldTimer.ExecuteIfBound();
	TestFalse(TEXT("이전 세대 타이머 거부"), Reused->IsHidden());
	const FGuid WeaponId = Pet->GetItemComponent()->GetOwnedItems().Last().InstanceId;
	Manager->TryRemoveItemFromPet(Pet, WeaponId);
	TestTrue(TEXT("활성 탄만 남은 풀"), Pool->GetActorPools().Contains(Bullet));
	Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("Weapon_Fire_01") });
	Pool->ReturnPoolActor(Reused);
	TestTrue(TEXT("같은 클래스 재등록 시 반환 탄 보관"), IsValid(Reused) && !Reused->IsActorBeingDestroyed() && Reused->IsHidden());
	TestEqual(TEXT("재등록 임대1"), Pool->GetPoolUseCount(Bullet), 1);
	Shot = FireShot();
	if (!TestNotNull(TEXT("수명 만료용 발사"), Shot))
	{
		return false;
	}
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
		World->GetTimerManager().Tick(4.f);
	}
	TestTrue(TEXT("수명 종료 후 반환"), Shot->IsHidden());
	APetCompanionCharacter* Other = Manager->SpawnAndAddPet(TEXT("Pet_02"), PetData);
	if (!TestNotNull(TEXT("공유 Pet"), Other))
	{
		return false;
	}
	TestEqual(TEXT("두 Pet 임대2"), Pool->GetPoolUseCount(Bullet), 2);
	Shot = FireShot();
	if (!TestNotNull(TEXT("Pet 제거 후 유지할 탄"), Shot))
	{
		return false;
	}
	const FPetAttackInfo LastSnapshot = Shot->GetCurrentAttackInfo();
	Manager->RemovePet(Other);
	TestEqual(TEXT("다른 사용자 공유 유지"), Pool->GetPoolUseCount(Bullet), 1);
	Manager->RemovePet(Pet);
	TestTrue(TEXT("Pet 제거 후 진행 중 탄 유지"), IsValid(Shot) && !Shot->IsActorBeingDestroyed());
	const float BeforeOrphan = Enemy->EnemyRewardPayload.TotalDamageReceiced;
	Shot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("원본 Pet 제거 후 snapshot 귀속"), FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.TotalDamageReceiced - BeforeOrphan, LastSnapshot.FinalDamage * 0.9f, 0.001f));
	TestFalse(TEXT("최종 탄 처리 후 풀 제거"), Pool->GetActorPools().Contains(Bullet));
	return true;
}
#endif
