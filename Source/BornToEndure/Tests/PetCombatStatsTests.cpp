/**
 * @file PetCombatStatsTests.cpp
 * @brief Pet 인스턴스(GUID)별 세부 피해 출처 분리, 킬 집계, 런 초기화 및 UI 포맷을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameplayTagContainer.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatDamageEvent.h"
#include "Data/CombatStatisticsTypes.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/WeaponEffectDataAsset.h"
#include "PlayerState/CombatPlayerState.h"
#include "UI/GameStatusRowWidget.h"

namespace
{
struct FCombatStatsTestWorld
{
	UGameInstance* GameInstance = nullptr;
	UWorld* World = nullptr;
	FWorldContext* WorldContext = nullptr;

	FCombatStatsTestWorld()
	{
		GameInstance = NewObject<UGameInstance>(GEngine);
		GameInstance->AddToRoot();
		GameInstance->InitializeStandalone();

		World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("PetCombatStatsTestWorld"));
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

	~FCombatStatsTestWorld()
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

	void AdvanceTime(float TotalSeconds, float StepSeconds = 0.05f) const
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(TotalSeconds / StepSeconds));
		uint64 TestFrame = GFrameCounter;
		for (int32 i = 0; i < Steps; ++i)
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
			World->Tick(LEVELTICK_All, StepSeconds);
		}
	}
};

ABaseEnemyCharacter* SpawnTestEnemy(UWorld& World, UPlayerExperienceComponent& ExpComp, const FVector& Loc, float MaxHP)
{
	ABaseEnemyCharacter* Enemy = World.SpawnActor<ABaseEnemyCharacter>(Loc, FRotator::ZeroRotator);
	if (!Enemy)
	{
		return nullptr;
	}
	FEnemyDataRow Row;
	Row.Health = MaxHP;
	Row.DefensePower = 0.f;
	Row.MovementSpeed = 0.f;
	Row.RewardExp = 10.f;
	Row.RewardGold = 5;
	if (!Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
	{
		return nullptr;
	}
	if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
	{
		Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
	}
	ExpComp.RegisterEnemyPayload(Enemy);
	return Enemy;
}

FCombatAttackSpec MakePetAttackSpec(
	const FGuid& PetGuid,
	FName PetRowName,
	const FText& PetDisplayName,
	ECombatDamageSourceCategory Category,
	FName SourceId,
	const FText& SourceDisplayName,
	ECombatAttackOrigin Origin,
	float Damage)
{
	FCombatAttackSpec Spec;
	Spec.RootAttackId = FGuid::NewGuid();
	Spec.AttackInstanceId = FGuid::NewGuid();
	Spec.ProcAttackScopeId = Spec.RootAttackId;
	Spec.CascadeId = FGuid::NewGuid();
	Spec.EffectOwnerId = FSoftObjectPath(TEXT("/Script/BornToEndure.PetFireWeaponItemDataAsset"));
	Spec.DamageBeforeTargetModifiers = Damage;
	Spec.DamageContext.SourcePetInstanceId = PetGuid;
	Spec.DamageContext.SourcePetRowName = PetRowName;
	Spec.DamageContext.SourcePetDisplayName = PetDisplayName;
	Spec.DamageContext.SourceSide = ECombatSide::PlayerSide;
	Spec.DamageContext.Origin = Origin;
	Spec.DamageContext.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	Spec.DamageContext.DamageSourceCategory = Category;
	Spec.DamageContext.DamageSourceId = SourceId;
	Spec.DamageContext.DamageSourceDisplayName = SourceDisplayName;
	return Spec;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetMultiInstanceCombatStatsTest, "BornToEndure.Stats.MultiPetInstanceSeparation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetMultiInstanceCombatStatsTest::RunTest(const FString& Parameters)
{
	FCombatStatsTestWorld Env;

	ACombatPlayerState* PS = Env.World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* ExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	if (!TestNotNull(TEXT("CombatPlayerState"), PS) || !TestNotNull(TEXT("PlayerExperienceComponent"), ExpComp))
	{
		return false;
	}

	// 동일 종(Pet_01)의 두 개별 Pet 인스턴스 GUID 생성 — 동일한 무기·스킬·폭발 효과·화상 상태이상을 공유
	const FGuid Pet1Guid = FGuid::NewGuid();
	const FGuid Pet2Guid = FGuid::NewGuid();
	const FName SharedPetRow(TEXT("Pet_01"));
	const FText SharedPetName = FText::FromString(TEXT("불꽃 슬라임"));

	const FName SharedWeaponId(TEXT("Weapon_Fire_01"));
	const FText SharedWeaponName = FText::FromString(TEXT("화염 기관총"));
	const FName SharedSkillId(TEXT("Skill_FlameNova"));
	const FText SharedSkillName = FText::FromString(TEXT("화염 폭발"));

	// 공유 폭발 무기 효과 DA + 공유 화상 상태이상 DA 구성
	UExplosionWeaponEffectDataAsset* SharedExplosion = NewObject<UExplosionWeaponEffectDataAsset>(GetTransientPackage(), TEXT("DA_WeaponEffect_SharedBlast"));
	SharedExplosion->RadiusCm = 500.f;
	SharedExplosion->DamageMultiplier = 0.5f;

	UCombatStatusEffectDataAsset* SharedBurnDA = NewObject<UCombatStatusEffectDataAsset>(GetTransientPackage(), TEXT("DA_Status_SharedBurn"));
	SharedBurnDA->DisplayName = FText::FromString(TEXT("화상"));
	SharedBurnDA->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	SharedBurnDA->EffectSpec.DurationSeconds = 1.0f;
	SharedBurnDA->EffectSpec.MaxStacks = 1;
	SharedBurnDA->EffectSpec.PeriodicDamage.bEnabled = true;
	SharedBurnDA->EffectSpec.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
	SharedBurnDA->EffectSpec.PeriodicDamage.Magnitude = 10.f;
	SharedBurnDA->EffectSpec.PeriodicDamage.IntervalSeconds = 0.25f;
	SharedBurnDA->EffectSpec.PeriodicDamage.bExecuteOnApply = true;
	SharedBurnDA->EffectSpec.PeriodicDamage.MaxExecutions = 1;
	SharedBurnDA->EffectSpec.PeriodicDamage.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));

	UStatusWeaponEffectDataAsset* SharedBurnApply = NewObject<UStatusWeaponEffectDataAsset>(GetTransientPackage(), TEXT("DA_WeaponEffect_ApplySharedBurn"));
	SharedBurnApply->StatusDefinition = SharedBurnDA;

	FWeaponEffectBinding ExplosionBinding;
	ExplosionBinding.BindingId = TEXT("Bind_Explosion");
	ExplosionBinding.EffectId = TEXT("Eff_Explosion");
	ExplosionBinding.Trigger = EWeaponEffectTrigger::OnDamageApplied;
	ExplosionBinding.ProcScope = EWeaponProcScope::PerAttack;
	ExplosionBinding.Chance = 1.f;
	ExplosionBinding.EffectDefinition = SharedExplosion;

	FWeaponEffectBinding BurnBinding;
	BurnBinding.BindingId = TEXT("Bind_Burn");
	BurnBinding.EffectId = TEXT("Eff_Burn");
	BurnBinding.Trigger = EWeaponEffectTrigger::OnDamageApplied;
	BurnBinding.ProcScope = EWeaponProcScope::PerHitTarget;
	BurnBinding.Chance = 1.f;
	BurnBinding.EffectDefinition = SharedBurnApply;

	// === 적 1 (HP 100): Pet #1이 무기(40) + 폭발(20) + 화상 DoT(10) + 스킬(30 -> 처치!) ===
	ABaseEnemyCharacter* Enemy1 = SpawnTestEnemy(*Env.World, *ExpComp, FVector(0.f, 0.f, 0.f), 100.f);
	if (!TestNotNull(TEXT("Enemy1"), Enemy1))
	{
		return false;
	}
	{
		FCombatAttackSpec WeaponSpec = MakePetAttackSpec(
			Pet1Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::Weapon, SharedWeaponId, SharedWeaponName,
			ECombatAttackOrigin::BasicAttack, 40.f);
		WeaponSpec.OnHitEffects.Add(ExplosionBinding);
		WeaponSpec.OnHitEffects.Add(BurnBinding);

		FRootAttackRuntimeState State(WeaponSpec.CascadeId, 1, FCombatCascadeLimits{});
		FCombatHitRequest Req = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy1), WeaponSpec.AttackInstanceId);
		Req.ImpactPoint = Enemy1->GetActorLocation();
		const FCombatHitResult Res = FCombatHitResolver::ResolveHit(Req, WeaponSpec, &State);
		TestTrue(TEXT("Pet1 무기 적중"), Res.bAcceptedHit && FMath::IsNearlyEqual(Res.AppliedDamage, 40.f));

		// 화상 DoT 1틱(10) 실행
		Env.AdvanceTime(0.15f);

		// Pet #1 스킬(30)로 마무리 처치 (남은 HP 30 -> 0)
		FCombatAttackSpec SkillSpec = MakePetAttackSpec(
			Pet1Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::ActiveSkill, SharedSkillId, SharedSkillName,
			ECombatAttackOrigin::Area, 30.f);
		FCombatHitRequest SkillReq = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy1), SkillSpec.AttackInstanceId);
		const FCombatHitResult SkillRes = FCombatHitResolver::ResolveHit(SkillReq, SkillSpec);
		TestTrue(TEXT("Pet1 스킬 처치 확정"), SkillRes.bKilled && FMath::IsNearlyEqual(SkillRes.AppliedDamage, 30.f));
	}

	// === 적 2 (HP 120): Pet #2가 동일한 무기(30) + 폭발(15) + 화상 DoT(10) + 스킬(65 -> 처치!) ===
	ABaseEnemyCharacter* Enemy2 = SpawnTestEnemy(*Env.World, *ExpComp, FVector(1000.f, 0.f, 0.f), 120.f);
	if (!TestNotNull(TEXT("Enemy2"), Enemy2))
	{
		return false;
	}
	{
		FCombatAttackSpec WeaponSpec = MakePetAttackSpec(
			Pet2Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::Weapon, SharedWeaponId, SharedWeaponName,
			ECombatAttackOrigin::BasicAttack, 30.f);
		WeaponSpec.OnHitEffects.Add(ExplosionBinding);
		WeaponSpec.OnHitEffects.Add(BurnBinding);

		FRootAttackRuntimeState State(WeaponSpec.CascadeId, 2, FCombatCascadeLimits{});
		FCombatHitRequest Req = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy2), WeaponSpec.AttackInstanceId);
		Req.ImpactPoint = Enemy2->GetActorLocation();
		const FCombatHitResult Res = FCombatHitResolver::ResolveHit(Req, WeaponSpec, &State);
		TestTrue(TEXT("Pet2 무기 적중"), Res.bAcceptedHit && FMath::IsNearlyEqual(Res.AppliedDamage, 30.f));

		Env.AdvanceTime(0.15f);

		FCombatAttackSpec SkillSpec = MakePetAttackSpec(
			Pet2Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::ActiveSkill, SharedSkillId, SharedSkillName,
			ECombatAttackOrigin::Area, 65.f);
		FCombatHitRequest SkillReq = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy2), SkillSpec.AttackInstanceId);
		const FCombatHitResult SkillRes = FCombatHitResolver::ResolveHit(SkillReq, SkillSpec);
		TestTrue(TEXT("Pet2 스킬 처치 확정"), SkillRes.bKilled && FMath::IsNearlyEqual(SkillRes.AppliedDamage, 65.f));
	}

	// === 적 3 (HP 50): Pet #1이 무기(20), Pet #2가 무기(30 -> 처치!) ===
	ABaseEnemyCharacter* Enemy3 = SpawnTestEnemy(*Env.World, *ExpComp, FVector(2000.f, 0.f, 0.f), 50.f);
	if (!TestNotNull(TEXT("Enemy3"), Enemy3))
	{
		return false;
	}
	{
		FCombatAttackSpec Pet1Hit = MakePetAttackSpec(
			Pet1Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::Weapon, SharedWeaponId, SharedWeaponName,
			ECombatAttackOrigin::BasicAttack, 20.f);
		FCombatHitResolver::ResolveHit(FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy3), Pet1Hit.AttackInstanceId), Pet1Hit);

		FCombatAttackSpec Pet2Kill = MakePetAttackSpec(
			Pet2Guid, SharedPetRow, SharedPetName,
			ECombatDamageSourceCategory::Weapon, SharedWeaponId, SharedWeaponName,
			ECombatAttackOrigin::BasicAttack, 30.f);
		const FCombatHitResult KillRes = FCombatHitResolver::ResolveHit(
			FCombatHitRequest::Issue(FCombatTargetRef::Capture(Enemy3), Pet2Kill.AttackInstanceId), Pet2Kill);
		TestTrue(TEXT("Enemy3 Pet2 처치 확정"), KillRes.bKilled);
	}

	// 검증 1: 동일 종 Pet_01이지만 GUID별로 2개의 독립 통계 유지
	TestEqual(TEXT("개별 Pet 인스턴스 2건 분리 집계"), PS->GetPetInstanceCombatStats().Num(), 2);
	const FPetInstanceCombatStats* Stats1 = PS->FindPetInstanceCombatStats(Pet1Guid);
	const FPetInstanceCombatStats* Stats2 = PS->FindPetInstanceCombatStats(Pet2Guid);
	if (!TestNotNull(TEXT("Pet1 통계 존재"), Stats1) || !TestNotNull(TEXT("Pet2 통계 존재"), Stats2))
	{
		return false;
	}

	// Pet #1: Weapon(40+20=60), WeaponEffect(20), StatusEffect(10), ActiveSkill(30) => Total=120, Kills=1
	TestEqual(TEXT("Pet1 순번 1"), Stats1->InstanceOrdinal, 1);
	TestEqual(TEXT("Pet1 처치 수 1"), Stats1->KillCount, 1);
	TestTrue(TEXT("Pet1 총 피해 120"), FMath::IsNearlyEqual(Stats1->TotalDamage, 120.f, 0.01f));
	TestTrue(TEXT("Pet1 무기 피해 60"), FMath::IsNearlyEqual(Stats1->GetDamageForSource(ECombatDamageSourceCategory::Weapon, SharedWeaponId), 60.f, 0.01f));
	TestTrue(TEXT("Pet1 스킬 피해 30"), FMath::IsNearlyEqual(Stats1->GetDamageForSource(ECombatDamageSourceCategory::ActiveSkill, SharedSkillId), 30.f, 0.01f));
	TestTrue(TEXT("Pet1 폭발 효과 피해 20"), FMath::IsNearlyEqual(Stats1->GetDamageForSource(ECombatDamageSourceCategory::WeaponEffect, SharedExplosion->GetFName()), 20.f, 0.01f));
	TestTrue(TEXT("Pet1 화상 DoT 피해 10"), FMath::IsNearlyEqual(Stats1->GetDamageForSource(ECombatDamageSourceCategory::StatusEffect, SharedBurnDA->GetFName()), 10.f, 0.01f));

	// Pet #2: Weapon(30+30=60), WeaponEffect(15), StatusEffect(10), ActiveSkill(65) => Total=150, Kills=2
	TestEqual(TEXT("Pet2 순번 2"), Stats2->InstanceOrdinal, 2);
	TestEqual(TEXT("Pet2 처치 수 2"), Stats2->KillCount, 2);
	TestTrue(TEXT("Pet2 총 피해 150"), FMath::IsNearlyEqual(Stats2->TotalDamage, 150.f, 0.01f));
	TestTrue(TEXT("Pet2 무기 피해 60"), FMath::IsNearlyEqual(Stats2->GetDamageForSource(ECombatDamageSourceCategory::Weapon, SharedWeaponId), 60.f, 0.01f));
	TestTrue(TEXT("Pet2 스킬 피해 65"), FMath::IsNearlyEqual(Stats2->GetDamageForSource(ECombatDamageSourceCategory::ActiveSkill, SharedSkillId), 65.f, 0.01f));
	TestTrue(TEXT("Pet2 폭발 효과 피해 15"), FMath::IsNearlyEqual(Stats2->GetDamageForSource(ECombatDamageSourceCategory::WeaponEffect, SharedExplosion->GetFName()), 15.f, 0.01f));
	TestTrue(TEXT("Pet2 화상 DoT 피해 10"), FMath::IsNearlyEqual(Stats2->GetDamageForSource(ECombatDamageSourceCategory::StatusEffect, SharedBurnDA->GetFName()), 10.f, 0.01f));

	// 검증 2: 전체 합산 및 정렬(총 피해 내림차순: Pet2 150 -> Pet1 120) + 레거시 맵 호환
	TestTrue(TEXT("전체 런 피해 270"), FMath::IsNearlyEqual(PS->GetTotalRunDamage(), 270.f, 0.01f));
	TestEqual(TEXT("전체 런 처치 3"), PS->GetTotalRunKills(), 3);
	TestTrue(TEXT("레거시 행별 피해 합계 270 보존"), FMath::IsNearlyEqual(PS->GetPetDamageStats().FindRef(SharedPetRow), 270.f, 0.01f));

	const TArray<FPetInstanceCombatStats> Sorted = PS->GetSortedPetInstanceCombatStats();
	TestEqual(TEXT("정렬 결과 2건"), Sorted.Num(), 2);
	if (Sorted.Num() == 2)
	{
		TestEqual(TEXT("1위 Pet2 (150)"), Sorted[0].PetInstanceId, Pet2Guid);
		TestEqual(TEXT("2위 Pet1 (120)"), Sorted[1].PetInstanceId, Pet1Guid);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCombatStatsResetAndUITest, "BornToEndure.Stats.ResetTeardownAndUIFormat",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetCombatStatsResetAndUITest::RunTest(const FString& Parameters)
{
	FCombatStatsTestWorld Env;

	ACombatPlayerState* PS = Env.World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* ExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	if (!TestNotNull(TEXT("CombatPlayerState"), PS) || !TestNotNull(TEXT("PlayerExperienceComponent"), ExpComp))
	{
		return false;
	}

	// 런 1 통계 기록
	const FGuid Run1 = FGuid::NewGuid();
	ExpComp->BeginEnemyRewardRun(Run1);

	const FGuid PetA = FGuid::NewGuid();
	FEnemyRewardPayload Payload;
	Payload.KillerPetId = TEXT("Pet_01");
	Payload.KillerPetInstanceId = PetA;
	Payload.KillerPetDisplayName = FText::FromString(TEXT("불꽃 슬라임"));
	Payload.RegisterDamage(TEXT("Pet_01"), 100.f);
	FPetInstanceCombatStats& Contrib = Payload.PetInstanceContributions.Add(PetA);
	Contrib.PetInstanceId = PetA;
	Contrib.PetRowName = TEXT("Pet_01");
	Contrib.PetDisplayName = FText::FromString(TEXT("불꽃 슬라임"));
	Contrib.AddDamage(ECombatDamageSourceCategory::Weapon, TEXT("Weapon_Fire_01"), FText::FromString(TEXT("화염 기관총")), 70.f);
	Contrib.AddDamage(ECombatDamageSourceCategory::StatusEffect, TEXT("DA_Status_Burning"), FText::FromString(TEXT("화상")), 30.f);

	PS->RecordEnemyRewardStats(Payload);
	TestEqual(TEXT("런 1 처치 수 1"), PS->GetTotalRunKills(), 1);
	TestTrue(TEXT("런 1 총 피해 100"), FMath::IsNearlyEqual(PS->GetTotalRunDamage(), 100.f, 0.01f));

	// UI 표시 포맷 검증 (단일 종 vs 복수 종 순번, 세부 내역 내림차순)
	const FPetInstanceCombatStats* Saved = PS->FindPetInstanceCombatStats(PetA);
	if (TestNotNull(TEXT("저장된 PetA 통계"), Saved))
	{
		TestEqual(TEXT("단일 종 제목은 순번 생략"),
			UGameStatusRowWidget::FormatPetDisplayTitle(*Saved, false).ToString(), FString(TEXT("불꽃 슬라임")));
		TestEqual(TEXT("복수 종 제목은 #1 포함"),
			UGameStatusRowWidget::FormatPetDisplayTitle(*Saved, true).ToString(), FString(TEXT("불꽃 슬라임 #1")));

		const FString BreakdownText = UGameStatusRowWidget::BuildBreakdownSummaryString(*Saved);
		TestTrue(TEXT("세부 문자열에 무기 포함"), BreakdownText.Contains(TEXT("[무기] 화염 기관총: 70")));
		TestTrue(TEXT("세부 문자열에 상태이상 포함"), BreakdownText.Contains(TEXT("[상태] 화상: 30")));
		TestTrue(TEXT("무기(70)가 상태이상(30)보다 앞에 정렬"),
			BreakdownText.Find(TEXT("화염 기관총")) < BreakdownText.Find(TEXT("화상")));
	}

	// 새 런(Run2) 시작 시 이전 런 통계 자동 초기화
	const FGuid Run2 = FGuid::NewGuid();
	ExpComp->BeginEnemyRewardRun(Run2);
	TestTrue(TEXT("새 런 전환 시 인스턴스 통계 초기화"), PS->GetPetInstanceCombatStats().IsEmpty());
	TestTrue(TEXT("새 런 전환 시 레거시 통계 초기화"), PS->GetPetDamageStats().IsEmpty());
	TestEqual(TEXT("새 런 전환 시 총 처치 0"), PS->GetTotalRunKills(), 0);
	TestEqual(TEXT("새 런 전환 시 총 피해 0"), PS->GetTotalRunDamage(), 0.f);

	// 새 런에서 재기록 후 EndPlay 파괴 시 안전 정리
	PS->RecordEnemyRewardStats(Payload);
	TestEqual(TEXT("새 런 재기록 후 순번 1 복구"), PS->FindPetInstanceCombatStats(PetA)->InstanceOrdinal, 1);
	PS->Destroy();
	TestTrue(TEXT("EndPlay 후 통계 정리"), PS->GetPetInstanceCombatStats().IsEmpty());

	return true;
}

#endif
