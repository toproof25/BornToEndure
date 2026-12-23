/**
 * @file PetDamageTests.cpp
 * @brief 속성 피해와 대상 세대 및 진행 중 발사체의 풀 수명을 격리 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/DataTable.h"
#include "GameFramework/CharacterMovementComponent.h"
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
#include "Combat/CombatHitResolver.h"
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
	FEnemyElementResistanceEntry WindEntry {};
	WindEntry.ElementTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Wind"));
	WindEntry.ResistanceValue = 0.25f;
	FEnemyElementResistanceEntry LightningEntry {};
	LightningEntry.ElementTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Lightning"));
	LightningEntry.ResistanceValue = 0.5f;
	Elements->InitializeElementResistance({ FireEntry, WaterEntry, WindEntry, LightningEntry });
	TestEqual(TEXT("Wind100 정확한 태그 저항"), Elements->CalculateDamageWithElementResistance(100.f, WindEntry.ElementTag), 75.f);
	TestEqual(TEXT("Lightning100 정확한 태그 저항"), Elements->CalculateDamageWithElementResistance(100.f, LightningEntry.ElementTag), 50.f);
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

#if WITH_EDITOR
	// 수동 디버그 표적도 동일한 세대 검증과 피해 적용 경로 사용
	ABaseEnemyCharacter* DebugTarget = ABaseEnemyCharacter::SpawnManualDebugTarget(*World, FVector(2000., 0., 0.));
	if (!TestNotNull(TEXT("수동 테스트 적 생성"), DebugTarget))
	{
		return false;
	}
	TestEqual(TEXT("수동 테스트 적 시작 HP"), DebugTarget->GetManualDebugTargetHealth(), 99999.f);
	TestNull(TEXT("수동 테스트 적 AI 미소유"), DebugTarget->GetController());
	TestEqual(TEXT("수동 테스트 적 이동 중지"), static_cast<EMovementMode>(DebugTarget->GetCharacterMovement()->MovementMode),
		MOVE_None);
	XP->RegisterEnemyPayload(DebugTarget);
	Context.Target = FCombatTargetRef::Capture(DebugTarget);
	TestEqual(TEXT("수동 테스트 적 일반 공격 대상 적격"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(Context.Target, World), EPetTargetEligibility::Eligible);
	const FVector AimPoint = DebugTarget->GetActorLocation();
	FHitResult AimHit;
	TestTrue(TEXT("수동 테스트 적 조준 스윕 감지"),
		World->SweepSingleByChannel(AimHit, AimPoint - FVector(300., 0., 0.), AimPoint, FQuat::Identity,
			ECC_GameTraceChannel3, FCollisionShape::MakeSphere(20.f)) && AimHit.GetActor() == DebugTarget);
	Context.AttackId = FGuid::NewGuid();
	const FCombatDamageEvent DebugHit(Context);
	TestEqual(TEXT("수동 테스트 적 유효타"), DebugTarget->TakeDamage(5.f, DebugHit, nullptr, nullptr), 5.f);
	TestEqual(TEXT("수동 테스트 적 중복 유효타 거부"), DebugTarget->TakeDamage(5.f, DebugHit, nullptr, nullptr), 0.f);
	Context.AttackId = FGuid::NewGuid();
	TestEqual(TEXT("수동 테스트 적 두 번째 유효타"),
		DebugTarget->TakeDamage(5.f, FCombatDamageEvent(Context), nullptr, nullptr), 5.f);
	TestEqual(TEXT("수동 테스트 적 피격 횟수"), DebugTarget->GetManualDebugTargetHitCount(), 2u);
	TestEqual(TEXT("수동 테스트 적 피격 후 HP"), DebugTarget->GetManualDebugTargetHealth(), 99989.f);
	TestTrue(TEXT("반복 피격 후 수동 테스트 적 대상 유지"), Context.Target.IsCurrent());
	TestTrue(TEXT("반복 피격 후 수동 테스트 적 제자리"), DebugTarget->GetActorLocation().Equals(AimPoint));
	// 일반 Pet 유효타로 처치해도 수동 표적은 진행도 지급 대상에서 제외
	const int32 GoldBeforeManualKill = XP->GetCurrentGold();
	const float ExpBeforeManualKill = XP->GetCurrentEXP();
	Context.AttackId = FGuid::NewGuid();
	TestEqual(TEXT("수동 테스트 적 치명타"),
		DebugTarget->TakeDamage(100000.f, FCombatDamageEvent(Context), nullptr, nullptr), 99989.f);
	TestFalse(TEXT("처치 후 수동 테스트 적 대상 무효"), Context.Target.IsCurrent());
	TestEqual(TEXT("수동 테스트 적 처치 골드 유지"), XP->GetCurrentGold(), GoldBeforeManualKill);
	TestEqual(TEXT("수동 테스트 적 처치 경험치 유지"), XP->GetCurrentEXP(), ExpBeforeManualKill);
	if (IsValid(DebugTarget) && !DebugTarget->IsActorBeingDestroyed())
	{
		TestTrue(TEXT("수동 테스트 적 제거"), DebugTarget->Destroy());
	}
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCombatHitResultTest, "BornToEndure.Pet.P07.HitResult",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetCombatHitResultTest::RunTest(const FString& Parameters)
{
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
	if (!TestTrue(TEXT("[P07][M01] 격리 게임 모드 설정"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	// 테스트 대상과 두 가지 저항 설정
	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
	AActor* RewardOwner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("[P07][M01] 적 생성"), Enemy)
		|| !TestNotNull(TEXT("[P07][M01] 보상 소유자 생성"), RewardOwner))
	{
		return false;
	}
	UPlayerExperienceComponent* Experience = NewObject<UPlayerExperienceComponent>(RewardOwner);
	Experience->RegisterEnemyPayload(Enemy);

	FCombatAttackSpec AttackSpec;
	AttackSpec.RootAttackId = FGuid::NewGuid();
	AttackSpec.AttackInstanceId = FGuid::NewGuid();
	AttackSpec.ProcAttackScopeId = AttackSpec.RootAttackId;
	AttackSpec.CascadeId = FGuid::NewGuid();
	AttackSpec.DamageBeforeTargetModifiers = 20.f;

	FCombatDamageContext& Context = AttackSpec.DamageContext;
	Context.SourcePetRowName = TEXT("Pet_P07");
	Context.SourcePetInstanceId = FGuid::NewGuid();
	Context.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Context.Origin = ECombatAttackOrigin::Direct;

	FEnemyDataRow Row {};
	Row.Health = 100.f;
	Row.RewardGold = 20;
	Row.RewardExp = 10.f;
	FEnemyElementResistanceEntry Resistance {};
	Resistance.ElementTag = Context.Element;
	Resistance.ResistanceValue = 1.f;
	Row.ElementResistances.Add(Resistance);
	if (!TestTrue(TEXT("[P07][M01] 저항 대상 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues())
		&& Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}

	// 0 피해 명중과 중복·이전 세대 거부
	FCombatHitRequest Request;
	Request.Target = FCombatTargetRef::Capture(Enemy);
	Request.AttackId = FGuid::NewGuid();
	const FCombatHitResult Resisted = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestTrue(TEXT("[P07][M01] 실피해 0도 유효 명중"), Resisted.bAcceptedHit);
	TestEqual(TEXT("[P07][M01] 100% 저항의 실피해"), Resisted.AppliedDamage, 0.f);
	TestFalse(TEXT("[P07][M01] 저항한 타격의 처치 없음"), Resisted.bKilled);

	const FCombatHitResult Duplicate = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestFalse(TEXT("[P07][M01] 같은 공격 ID 재처리 거부"), Duplicate.bAcceptedHit);
	TestEqual(TEXT("[P07][M01] 중복 타격 피해 없음"), Duplicate.AppliedDamage, 0.f);

	IPoolable::Execute_DeactivateActor(Enemy);
	IPoolable::Execute_ActivateActor(Enemy);
	Row.ElementResistances.Reset();
	if (!TestTrue(TEXT("[P07][M01] 다음 활성화 세대 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues())
		&& Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}
	const FCombatHitResult Stale = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestFalse(TEXT("[P07][M01] 이전 세대의 타격 거부"), Stale.bAcceptedHit);
	TestEqual(TEXT("[P07][M01] 이전 세대의 피해 없음"), Stale.AppliedDamage, 0.f);

	// 비치명타, 처치 확정 및 다음 세대 재사용
	Request.Target = FCombatTargetRef::Capture(Enemy);
	Request.AttackId = FGuid::NewGuid();
	AttackSpec.DamageBeforeTargetModifiers = 25.f;
	const FCombatHitResult Nonlethal = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestTrue(TEXT("[P07][M01] 비치명타 명중"), Nonlethal.bAcceptedHit);
	TestEqual(TEXT("[P07][M01] 비치명타의 실피해"), Nonlethal.AppliedDamage, 25.f);
	TestFalse(TEXT("[P07][M01] 비치명타 처치 없음"), Nonlethal.bKilled);
	TestEqual(TEXT("[P07][M01] 비치명타 보상 없음"), Experience->GetCurrentGold(), 0);

	Request.AttackId = FGuid::NewGuid();
	AttackSpec.DamageBeforeTargetModifiers = 1000.f;
	const FCombatHitResult Lethal = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestTrue(TEXT("[P07][M01] 치명타 명중"), Lethal.bAcceptedHit);
	TestTrue(TEXT("[P07][M01] 같은 세대의 처치 확정"), Lethal.bKilled);
	TestEqual(TEXT("[P07][M01] 치명타는 남은 HP만 반영"), Lethal.AppliedDamage, 75.f);
	TestEqual(TEXT("[P07][M01] 처치 결과는 요청의 타격 ID 사용"), Lethal.AttackId, Request.AttackId);
	TestFalse(TEXT("[P07][M01] 수신용 타격 ID는 공통 스펙을 변경하지 않음"), AttackSpec.DamageContext.AttackId.IsValid());
	TestEqual(TEXT("[P07][M01] 골드 보상 1회"), Experience->GetCurrentGold(), 20);
	TestEqual(TEXT("[P07][M01] 경험치 보상 1회"), Experience->GetCurrentEXP(), 10.f);
	TestTrue(TEXT("[P07][M01] 적 반환 완료"), Enemy->IsHidden());

	IPoolable::Execute_ActivateActor(Enemy);
	if (!TestTrue(TEXT("[P07][M01] 처치된 적 재사용 준비"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues())
		&& Enemy->MarkEnemyCombatReady()))
	{
		return false;
	}
	TestEqual(TEXT("[P07][M01] 반환 후 기존 결과의 세대 보존"), Lethal.Target.ActivationGeneration, Request.Target.ActivationGeneration);
	TestFalse(TEXT("[P07][M01] 기존 결과는 재활성 대상과 다른 세대"), Lethal.Target.IsCurrent());
	const FCombatHitResult Replayed = FCombatHitResolver::ResolveHit(Request, AttackSpec);
	TestFalse(TEXT("[P07][M01] 반환 전 치명타 재실행 거부"), Replayed.bAcceptedHit);
	TestFalse(TEXT("[P07][M01] 반환 전 치명타 재처치 없음"), Replayed.bKilled);
	TestEqual(TEXT("[P07][M01] 반환 전 치명타 재보상 없음"), Experience->GetCurrentGold(), 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetProjectilePoolTest, "BornToEndure.Pet.P03.ProjectilePool",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetProjectilePoolTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> WaterWeaponFixture;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> IceWeaponFixture;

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
	UDataTable* TestWeaponTable = DuplicateObject<UDataTable>(WeaponTable, GI);
	FireWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), FireWeaponFixture.Get()))
	{
		return false;
	}
	WaterWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Water_01"));
	IceWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Ice_01"));
	if (!TestNotNull(TEXT("동기 장착용 Water DA 사본"), WaterWeaponFixture.Get())
		|| !TestNotNull(TEXT("동기 장착용 Ice DA 사본"), IceWeaponFixture.Get()))
	{
		return false;
	}
	Items->InitializeItemPoolSubsystem(TestWeaponTable, 1);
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
		TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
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

	// 같은 기본 공격의 두 발사체에서 계보와 인스턴스 구분
	ABaseProjectile* SecondShot = Cast<ABaseProjectile>(Pool->RequestPoolActor(Bullet));
	if (!TestNotNull(TEXT("[P07][M01] 같은 기본 공격의 두 번째 탄 확보"), SecondShot))
	{
		return false;
	}
	SecondShot->SetActorLocation(Shot->GetActorLocation() + FVector(0.f, 50.f, 0.f));
	const FVector SecondDirection = (Enemy->GetActorLocation() - SecondShot->GetActorLocation()).GetSafeNormal();
	if (!TestTrue(TEXT("[P07][M01] 같은 스펙으로 두 번째 탄 발사"),
		SecondShot->TryFireProjectile(FireData->ProjectileData, Snapshot, SecondDirection)))
	{
		return false;
	}
	const FCombatAttackSpec& SecondSpec = SecondShot->GetCurrentAttackInfo().AttackSpec;
	TestTrue(TEXT("[P07][M01] 첫 탄의 루트·발동·파생 식별자 설정"),
		Snapshot.AttackSpec.RootAttackId.IsValid() && Snapshot.AttackSpec.ProcAttackScopeId.IsValid()
		&& Snapshot.AttackSpec.CascadeId.IsValid());
	TestEqual(TEXT("[P07][M01] 기본 공격의 루트와 발동 범위 일치"), Snapshot.AttackSpec.RootAttackId, Snapshot.AttackSpec.ProcAttackScopeId);
	TestEqual(TEXT("[P07][M01] 두 탄의 루트 공유"), SecondSpec.RootAttackId, Snapshot.AttackSpec.RootAttackId);
	TestEqual(TEXT("[P07][M01] 두 탄의 발동 범위 공유"), SecondSpec.ProcAttackScopeId, Snapshot.AttackSpec.ProcAttackScopeId);
	TestEqual(TEXT("[P07][M01] 두 탄의 파생 범위 공유"), SecondSpec.CascadeId, Snapshot.AttackSpec.CascadeId);
	TestTrue(TEXT("[P07][M01] 두 탄의 인스턴스 ID는 각각 유효"),
		Snapshot.AttackSpec.AttackInstanceId.IsValid() && SecondSpec.AttackInstanceId.IsValid());
	TestTrue(TEXT("[P07][M01] 두 탄은 서로 다른 인스턴스"),
		Snapshot.AttackSpec.AttackInstanceId != SecondSpec.AttackInstanceId);

	TestEqual(TEXT("Fire 속성 적용"), Snapshot.ElementTag, Resistance.ElementTag);
	TestTrue(TEXT("Fire10퍼센트 보너스"), FMath::IsNearlyEqual(Snapshot.AttackSpec.DamageBeforeTargetModifiers, Stats->GetFinalStat(EPetStatType::AttackPower) * 1.1f, 0.001f));
	TestTrue(TEXT("초기 보너스 비율"), FMath::IsNearlyEqual(Stats->GetFinalStat(EPetStatType::FireDamageBonus), 0.1f));
	FStatModifier Attack;
	Attack.Value = 100.f;
	Stats->ReplaceModifiersForSource(FGuid::NewGuid(), MakeArrayView(&Attack, 1));
	TestEqual(TEXT("발사 후 Stat 변경 영향 없음"), Shot->GetCurrentAttackInfo().AttackSpec.DamageBeforeTargetModifiers, Snapshot.AttackSpec.DamageBeforeTargetModifiers);
	TestTrue(TEXT("발사 중 Water 교체"), Manager->TryGiveItemToPet(Pet, { EItemType::Weapon, TEXT("Weapon_Water_01") }));
	TestEqual(TEXT("구 Bullet 임대0"), Pool->GetPoolUseCount(Bullet), 0);
	TestTrue(TEXT("진행 중 탄 유지"), IsValid(Shot) && !Shot->IsActorBeingDestroyed() && !Shot->IsHidden());
	TestNull(TEXT("반환 대기 풀 신규 요청 거부"), Pool->RequestPoolActor(Bullet));
	Shot->OnProjectileHit(nullptr, Pet, Cast<UPrimitiveComponent>(Pet->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestFalse(TEXT("아군 명중 무시 후 탄 유지"), Shot->IsHidden());
	Shot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("구 무기 탄 피해·저항 보존"), FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_02")), Snapshot.AttackSpec.DamageBeforeTargetModifiers * 0.9f, 0.001f));
	const float BeforeDuplicate = Enemy->EnemyRewardPayload.TotalDamageReceiced;
	Shot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestEqual(TEXT("동일 명중 중복 없음"), Enemy->EnemyRewardPayload.TotalDamageReceiced, BeforeDuplicate);
	TestTrue(TEXT("[P07][M01] 첫 탄 반환 후 같은 공격의 두 번째 탄 유지"),
		IsValid(SecondShot) && !SecondShot->IsActorBeingDestroyed() && !SecondShot->IsHidden());
	SecondShot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("[P07][M01] 같은 적에 두 번째 탄의 개별 피해 적용"),
		FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.TotalDamageReceiced - BeforeDuplicate,
			Snapshot.AttackSpec.DamageBeforeTargetModifiers * 0.9f, 0.001f));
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
		TestTrue(TEXT("시험 발사 권한"), Combat->GrantNormalAttackAuthority(FCombatTargetRef::Capture(Enemy), 1));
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
		TestTrue(TEXT("Water 신규 스탯·Ice 보너스"), FMath::IsNearlyEqual(Arrow->GetCurrentAttackInfo().AttackSpec.DamageBeforeTargetModifiers, ExpectedRaw, 0.001f));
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
	const FGuid PreviousInstanceId = Shot->GetCurrentAttackInfo().AttackSpec.AttackInstanceId;
	Pool->ReturnPoolActor(Shot);
	const FCombatAttackSpec& ReturnedSpec = Shot->GetCurrentAttackInfo().AttackSpec;
	TestFalse(TEXT("[P07][M01] 풀 반환 시 공격 식별자 초기화"),
		ReturnedSpec.RootAttackId.IsValid() || ReturnedSpec.AttackInstanceId.IsValid()
		|| ReturnedSpec.ProcAttackScopeId.IsValid() || ReturnedSpec.CascadeId.IsValid()
		|| ReturnedSpec.DamageContext.AttackId.IsValid());
	TestFalse(TEXT("[P07][M01] 풀 반환 시 이전 대상 해제"), ReturnedSpec.DamageContext.Target.Actor.IsValid());
	TestEqual(TEXT("[P07][M01] 풀 반환 시 스펙 피해 초기화"), ReturnedSpec.DamageBeforeTargetModifiers, 0.f);

	ABaseProjectile* Reused = FireShot();
	if (!TestNotNull(TEXT("재사용 발사"), Reused))
	{
		return false;
	}
	TestEqual(TEXT("동일 객체 재사용"), Reused, Shot);
	const FGuid ReusedInstanceId = Reused->GetCurrentAttackInfo().AttackSpec.AttackInstanceId;
	TestTrue(TEXT("[P07][M01] 재사용한 탄의 인스턴스는 새 값"),
		ReusedInstanceId.IsValid() && ReusedInstanceId != PreviousInstanceId);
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
	TestTrue(TEXT("원본 Pet 제거 후 snapshot 귀속"), FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.TotalDamageReceiced - BeforeOrphan, LastSnapshot.AttackSpec.DamageBeforeTargetModifiers * 0.9f, 0.001f));
	TestFalse(TEXT("최종 탄 처리 후 풀 제거"), Pool->GetActorPools().Contains(Bullet));
	return true;
}
#endif
