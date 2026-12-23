/**
 * @file CombatExtensionTests.cpp
 * @brief 독립 수신자, 명시적 파생 연쇄와 지연 생성 한도를 격리 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "CombatExtensionFixture.h"

#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponAreaActor.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "CombatContractTestProbe.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PetCombatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/CombatTypes.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Projectile/BulletProjectile.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/WeaponAreaSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

namespace
{
constexpr const TCHAR* ExtensionId = TEXT("BornToEndure.Combat.Extension");
constexpr const TCHAR* LimitsId = TEXT("BornToEndure.Combat.DerivedLimits");

struct FExtensionWorld
{
	TStrongObjectPtr<UGameInstance> Instance;
	UWorld* World = nullptr;
	uint64 Frame = GFrameCounter;

	bool Start()
	{
		Instance.Reset(NewObject<UGameInstance>(GEngine));
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World || !World->SetGameMode(URL))
		{
			return false;
		}
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();
		return true;
	}

	bool Finish(FAutomationTestBase& Test, const TCHAR* Id, const FGuid& Attempt)
	{
		bool bClean = false;
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			bClean = GEngine->GetWorldContextFromWorld(World) == nullptr;
			World = nullptr;
		}
		Instance.Reset();
		Test.TestTrue(TEXT("격리 월드 정리"), bClean);
		const bool bPassed = !Test.HasAnyErrors();
		Test.AddInfo(FString::Printf(TEXT("TestId=%s AttemptId=%s Assertions=%s Cleanup=%s Outcome=%s"),
			Id, *Attempt.ToString(), bPassed ? TEXT("Passed") : TEXT("Failed"),
			bClean ? TEXT("Passed") : TEXT("Failed"), bPassed ? TEXT("Passed") : TEXT("Failed")));
		return bPassed;
	}

	void Advance(float Seconds)
	{
		// 월드 프레임 상한보다 짧게 진행하여 예약 경계에 도달
		while (Seconds > UE_SMALL_NUMBER)
		{
			const float Step = FMath::Min(Seconds, 0.05f);
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++Frame);
			World->Tick(LEVELTICK_All, Step);
			Seconds -= Step;
		}
	}
};

FWeaponEffectBinding Bind(UWeaponEffectDataAsset& Definition, FName Id)
{
	FWeaponEffectBinding Binding;
	Binding.BindingId = Id;
	Binding.EffectId = Id;
	Binding.Trigger = EWeaponEffectTrigger::OnDamageApplied;
	Binding.ProcScope = EWeaponProcScope::PerAttack;
	Binding.EffectDefinition = &Definition;
	return Binding;
}

FCombatAttackSpec MakeAttack(FGuid Source, float Damage = 10.f)
{
	FCombatAttackSpec Attack;
	Attack.RootAttackId = FGuid::NewGuid();
	Attack.AttackInstanceId = FGuid::NewGuid();
	Attack.ProcAttackScopeId = Attack.RootAttackId;
	Attack.CascadeId = FGuid::NewGuid();
	Attack.DamageBeforeTargetModifiers = Damage;
	Attack.DamageContext.SourceSide = ECombatSide::PlayerSide;
	Attack.DamageContext.SourceInstanceId = Source;
	return Attack;
}

FCombatHitResult Hit(ACombatExtensionReceiver& Actor, const FCombatAttackSpec& Attack, FRootAttackRuntimeState& State)
{
	FCombatHitRequest Request = FCombatHitRequest::Issue(FCombatTargetRef::Capture(&Actor), Attack.AttackInstanceId);
	Request.ImpactPoint = Actor.GetActorLocation();
	return FCombatHitResolver::ResolveHit(Request, Attack, &State);
}

FCombatHitResult Hit(ACombatExtensionReceiver& Actor, const FCombatAttackSpec& Attack)
{
	FRootAttackRuntimeState State(Attack.CascadeId, 9, FCombatCascadeLimits{});
	return Hit(Actor, Attack, State);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTECombatExtensionTest, "BornToEndure.Combat.Extension",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTECombatExtensionTest::RunTest(const FString&)
{
	const FGuid Attempt = FGuid::NewGuid();
	FExtensionWorld Fixture;
	if (!TestTrue(TEXT("확장 시험 월드"), Fixture.Start()))
	{
		return Fixture.Finish(*this, ExtensionId, Attempt);
	}
	UWorld& World = *Fixture.World;
	ACombatExtensionReceiver* Root = World.SpawnActor<ACombatExtensionReceiver>(FVector(0, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("독립 수신자"), Root))
	{
		return Fixture.Finish(*this, ExtensionId, Attempt);
	}
	TestTrue(TEXT("Pet 공격 적격성에 Enemy 상속 불필요"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(FCombatTargetRef::Capture(Root), &World) == EPetTargetEligibility::Eligible);

	// 직격 10, 폭발 10, 4회 화상 5 피해의 명시적 연쇄
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Owner(NewObject<UPetFireWeaponItemDataAsset>());
	TStrongObjectPtr<UExplosionWeaponEffectDataAsset> Explosion(NewObject<UExplosionWeaponEffectDataAsset>());
	TStrongObjectPtr<UStatusWeaponEffectDataAsset> StatusEffect(NewObject<UStatusWeaponEffectDataAsset>());
	TStrongObjectPtr<UCombatStatusEffectDataAsset> Burning(NewObject<UCombatStatusEffectDataAsset>());
	Burning->EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	Burning->EffectSpec.DurationSeconds = 5.f;
	Burning->EffectSpec.PeriodicDamage.bEnabled = true;
	Burning->EffectSpec.PeriodicDamage.Magnitude = 5.f;
	Burning->EffectSpec.PeriodicDamage.IntervalSeconds = 1.f;
	Burning->EffectSpec.PeriodicDamage.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	StatusEffect->StatusDefinition = Burning.Get();
	Explosion->RadiusCm = 100.f;
	Explosion->OnHitEffects.Add(Bind(*StatusEffect, TEXT("Burn")));

	const FGuid Source = FGuid::NewGuid();
	FCombatAttackSpec ExplosiveAttack = MakeAttack(Source);
	ExplosiveAttack.EffectOwnerId = FSoftObjectPath(Owner.Get());
	ExplosiveAttack.OnHitEffects.Add(Bind(*Explosion, TEXT("Explode")));
	TArray<FString> Errors;
	TestTrue(TEXT("폭발과 화상의 유한 그래프"), UWeaponEffectDataAsset::ValidateLoadedBindings(*Owner, ExplosiveAttack.OnHitEffects, {}, Errors));
	TestEqual(TEXT("기본 피해 10"), Hit(*Root, ExplosiveAttack).AppliedDamage, 10.f);
	TestEqual(TEXT("폭발 이후 HP 80"), Root->GetHealth(), 80.f);
	TestEqual(TEXT("폭발 귀속"), Root->GetLastSource().SourceInstanceId, Source);
	Fixture.Advance(0.02f);
	// 첫 틱에서 시작한 타이머가 만료 시각을 지난 뒤 확인
	for (int32 Tick = 0; Tick < 4; ++Tick)
	{
		Fixture.Advance(1.025f);
		TestEqual(TEXT("약속된 화상 틱 HP"), Root->GetHealth(), 80.f - 5.f * (Tick + 1));
	}
	Fixture.Advance(1.025f);
	TestEqual(TEXT("만료 우선 및 루트 재발동 차단"), Root->GetHealth(), 60.f);
	TestFalse(TEXT("화상 정리"), Root->GetStatus()->HasStatus(Burning->EffectSpec.StatusTag));
	TestEqual(TEXT("터미널 주기 피해 출처"), Root->GetLastSource().SourceInstanceId, Source);

	// 신규 정의는 이미 맞은 수신자를 건너뛰고 가까운 한 대상만 선택
	TStrongObjectPtr<UCombatExtensionSingleHopEffect> Hop(NewObject<UCombatExtensionSingleHopEffect>());
	ACombatExtensionReceiver* Near = World.SpawnActor<ACombatExtensionReceiver>(FVector(120, 0, 100), FRotator::ZeroRotator);
	ACombatExtensionReceiver* Far = World.SpawnActor<ACombatExtensionReceiver>(FVector(240, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("가까운 후보"), Near) || !TestNotNull(TEXT("먼 후보"), Far))
	{
		return Fixture.Finish(*this, ExtensionId, Attempt);
	}
	FCombatAttackSpec Attack = MakeAttack(Source);
	Attack.EffectOwnerId = FSoftObjectPath(Owner.Get());
	Attack.OnHitEffects.Add(Bind(*Hop, TEXT("Hop")));
	Errors.Reset();
	TestTrue(TEXT("신규 정의의 등록 없는 유효성 검증"), UWeaponEffectDataAsset::ValidateLoadedBindings(*Owner, Attack.OnHitEffects, {}, Errors));
	TestEqual(TEXT("신규 효과 기본 피해"), Hit(*Root, Attack).AppliedDamage, 10.f);
	TestEqual(TEXT("신규 효과가 가까운 후보 한 번 피격"), Near->GetHealth(), 90.f);
	TestEqual(TEXT("신규 효과 원본 귀속"), Near->GetLastSource().SourceInstanceId, Source);
	TestEqual(TEXT("먼 후보 피격 없음"), Far->GetHealth(), 100.f);
	Near->bBlockEffectChild = true;
	const FCombatTargetRef NearLife = FCombatTargetRef::Capture(Near);
	TestTrue(TEXT("가까운 수신자는 일반 타격에 적격"),
		FCombatHitResolver::CanReceiveHit(FCombatHitRequest::Issue(NearLife, Attack.AttackInstanceId), Attack));
	TestEqual(TEXT("HP 쓰기 금지 수신자 뒤의 허용 대상 선택"), Hit(*Root, Attack).AppliedDamage, 10.f);
	TestEqual(TEXT("쓰기 금지 수신자 피해 없음"), Near->GetHealth(), 90.f);
	TestEqual(TEXT("다음 적격자 한 번 피격"), Far->GetHealth(), 90.f);
	Far->bBlockHealthWrite = true;
	TestEqual(TEXT("대체 대상이 없어도 기본 피해 유지"), Hit(*Root, Attack).AppliedDamage, 10.f);
	TestEqual(TEXT("기존 피해 대상 재선택 없음"), Root->GetHealth(), 30.f);
	Near->bBlockEffectChild = false;
	Far->bBlockHealthWrite = false;

	// 확률 게이트 전에 정의가 시도한 타격은 피해와 예산을 모두 보존
	Attack.OnHitEffects[0].Chance = 0.f;
	Hop->bProbeUnauthorizedPreparation = true;
	FCombatCascadeLimits PreparationLimits;
	PreparationLimits.MaxDerivedAttackSpecsPerCascade = 1;
	FRootAttackRuntimeState PreparationState(Attack.CascadeId, 9, PreparationLimits);
	TestEqual(TEXT("0% 준비 시도 중 기본 피해 유지"), Hit(*Root, Attack, PreparationState).AppliedDamage, 10.f);
	TestEqual(TEXT("준비 중 가까운 후보 HP 유지"), Near->GetHealth(), 90.f);
	TestEqual(TEXT("준비 중 먼 후보 HP 유지"), Far->GetHealth(), 90.f);
	TestTrue(TEXT("준비 중 파생 예산 미소비"), PreparationState.CascadeBudget.CanBeginDerivedSpec(1));
	TestEqual(TEXT("0% 확률 난수 미소비"), PreparationState.GetRngDrawCount(), 0);

	// 같은 조준 Actor의 새 세대는 거부하고 별도 가로채기 수신자는 수락
	UObjectPoolSubsystem* Pool = World.GetSubsystem<UObjectPoolSubsystem>();
	Pool->InitializePoolForClass(ABulletProjectile::StaticClass(), 1);
	FPetAttackInfo Shot;
	Shot.AttackSpec = MakeAttack(Source);
	Shot.AttackSpec.DamageContext.Target = FCombatTargetRef::Capture(Near);
	const auto FireAndImpact = [&](ACombatExtensionReceiver& Victim, bool bReuseAimedLife)
	{
		ABaseProjectile* Bullet = Cast<ABaseProjectile>(Pool->RequestPoolActor(ABulletProjectile::StaticClass()));
		if (!TestNotNull(TEXT("공통 풀 발사체"), Bullet))
		{
			return;
		}
		Bullet->ProjectileLifespan = 2.f;
		Bullet->SetActorLocation(FVector(-500, 0, 100));
		if (TestTrue(TEXT("독립 수신자에 발사"), Bullet->TryFireProjectile(FProjectileData{}, Shot, FVector::ForwardVector)))
		{
			if (bReuseAimedLife)
			{
				Near->ReuseLife();
			}
			Bullet->OnProjectileHit(nullptr, &Victim, Victim.GetSphere(), FVector::ZeroVector, FHitResult());
		}
		else
		{
			Pool->ReturnPoolActor(Bullet);
		}
		TestTrue(TEXT("공통 발사체 반환"), Bullet->IsHidden());
	};
	FireAndImpact(*Near, true);
	TestEqual(TEXT("조준 Actor의 새 세대에 피해 없음"), Near->GetHealth(), 100.f);
	Far->ReuseLife();
	Shot.AttackSpec.DamageContext.Target = FCombatTargetRef::Capture(Near);
	FireAndImpact(*Far, false);
	TestEqual(TEXT("독립 가로채기 적 실제 피해"), Far->GetHealth(), 90.f);
	const FCombatTargetRef LethalTarget = FCombatTargetRef::Capture(Far);
	TestTrue(TEXT("독립 수신자 치명 결과"), Hit(*Far, MakeAttack(Source, 100.f)).bKilled);
	Far->ReuseLife();
	TestTrue(TEXT("사망 세대와 현재 생명 구분"), LethalTarget.WasKilled() && !LethalTarget.IsCurrent());

	// 피격 중 회수된 발사체의 이전 연쇄는 새 활성화에 전달되지 않음
	ABaseProjectile* RetiredBullet = Cast<ABaseProjectile>(Pool->RequestPoolActor(ABulletProjectile::StaticClass()));
	if (TestNotNull(TEXT("콜백 회수용 발사체"), RetiredBullet))
	{
		ABaseProjectile* ReusedBullet = nullptr;
		Near->OnCommitted = [&]()
		{
			Pool->ReturnPoolActor(RetiredBullet);
			ReusedBullet = Cast<ABaseProjectile>(Pool->RequestPoolActor(ABulletProjectile::StaticClass()));
		};
		Shot.AttackSpec = ExplosiveAttack;
		Shot.AttackSpec.DamageContext.Target = FCombatTargetRef::Capture(Near);
		Shot.RuntimeState = MakeShared<FRootAttackRuntimeState>(ExplosiveAttack.CascadeId, 9, FCombatCascadeLimits{});
		RetiredBullet->ProjectileLifespan = 2.f;
		RetiredBullet->SetActorLocation(FVector(-500.f, 0.f, 100.f));
		if (TestTrue(TEXT("회수 검증 발사"), RetiredBullet->TryFireProjectile(FProjectileData{}, Shot, FVector::ForwardVector)))
		{
			FHitResult Impact;
			Impact.bBlockingHit = true;
			Impact.ImpactPoint = Near->GetActorLocation();
			RetiredBullet->OnProjectileHit(nullptr, Near, Near->GetSphere(), FVector::ZeroVector, Impact);
			TestEqual(TEXT("회수 중에도 직격 한 번 확정"), Near->GetHealth(), 90.f);
			TestFalse(TEXT("이전 발사체가 화상을 적용하지 않음"), Near->GetStatus()->HasStatus(Burning->EffectSpec.StatusTag));
			TestTrue(TEXT("같은 발사체 새 대여 유지"), ReusedBullet == RetiredBullet && !RetiredBullet->IsHidden());
		}
		Near->OnCommitted = {};
		Pool->ReturnPoolActor(ReusedBullet ? ReusedBullet : RetiredBullet);
	}
	Pool->RemovePoolActor(ABulletProjectile::StaticClass());
	return Fixture.Finish(*this, ExtensionId, Attempt);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTECombatDerivedLimitsTest, "BornToEndure.Combat.DerivedLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTECombatDerivedLimitsTest::RunTest(const FString&)
{
	const FGuid Attempt = FGuid::NewGuid();
	FExtensionWorld Fixture;
	if (!TestTrue(TEXT("파생 한도 시험 월드"), Fixture.Start()))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	UWorld& World = *Fixture.World;
	FCombatCascadeBudget Immediate(FGuid::NewGuid(), FCombatCascadeLimits{});
	TestFalse(TEXT("깊이 5 거부"), Immediate.TryBeginDerivedSpec(5));
	for (int32 I = 0; I < 32; ++I)
	{
		TestTrue(TEXT("파생 스펙 한도 내 허용"), Immediate.TryBeginDerivedSpec(4));
	}
	TestFalse(TEXT("33번째 파생 거부"), Immediate.TryBeginDerivedSpec(1));
	for (int32 I = 0; I < 128; ++I)
	{
		TestTrue(TEXT("연쇄 요청 한도 내 허용"), Immediate.TryConsumeHitRequest(true));
	}
	TestFalse(TEXT("129번째 파생 요청 거부"), Immediate.TryConsumeHitRequest(true));
	TestTrue(TEXT("초과 뒤 루트 요청 보호"), Immediate.TryConsumeHitRequest(false));

	FRootAttackRuntimeState Runtime(FGuid::NewGuid(), 0, FCombatCascadeLimits{});
	Runtime.BindWeaponCooldownState(MakeShared<FWeaponCooldownState>(), &World);
	const FWeaponProcKey Key{FGuid::NewGuid(), FSoftObjectPath(TEXT("/Game/Tests/EnemyCue.EnemyCue")), TEXT("Cooldown")};
	TestTrue(TEXT("장착 쿨다운 최초 발동"), Runtime.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f, 10.f));
	auto Continuation = Runtime.ReserveDelayedEmitter(World);
	FRootAttackRuntimeState TickRuntime(FGuid::NewGuid(), 1, FCombatCascadeLimits{});
	TestTrue(TEXT("지연 틱에서 루트 상태 복원"), TickRuntime.RestoreContinuation(Continuation, World));
	TestFalse(TEXT("지연 틱에서 같은 장착 쿨다운 유지"), TickRuntime.TryRoll(Key, EWeaponProcScope::PerWeaponCooldown, 1.f, 10.f));
	for (int32 I = 1; I < 32; ++I)
	{
		TestTrue(TEXT("루트와 틱의 공통 지연 예산"), TickRuntime.ReserveDelayedEmitter(World) == Continuation);
	}
	TestFalse(TEXT("독립 즉시 연쇄가 루트 예산을 초기화하지 않음"), Runtime.CanReserveDelayedEmitter(World));
	TestFalse(TEXT("33번째 지연 전달체 거부"), TickRuntime.ReserveDelayedEmitter(World).IsValid());

	// 공유 경로의 더 깊은 호출, 지연 타입 순환과 256틱 경계 검증
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Owner(NewObject<UPetFireWeaponItemDataAsset>());
	TArray<TStrongObjectPtr<UAreaWeaponEffectDataAsset>> Areas;
	for (int32 I = 0; I < 5; ++I)
	{
		auto& Area = Areas.Emplace_GetRef(NewObject<UAreaWeaponEffectDataAsset>());
		Area->RadiusCm = 100.f;
		Area->DurationSeconds = I == 4 ? 256.f : 1.f;
		if (I > 0)
		{
			Areas[I - 1]->OnHitEffects.Add(Bind(*Area, TEXT("Child")));
		}
	}
	TestTrue(TEXT("256틱 허용"), Areas.Last()->HasValidParameters());
	Areas.Last()->DurationSeconds = 257.f;
	TestFalse(TEXT("257틱 거부"), Areas.Last()->HasValidParameters());
	Areas.Last()->DurationSeconds = 256.f;
	TArray<FWeaponEffectBinding> Roots{Bind(*Areas.Last(), TEXT("Shared")), Bind(*Areas[1], TEXT("Deep"))};
	TArray<FString> Errors;
	TestTrue(TEXT("공유 장판 깊이 4 허용"), UWeaponEffectDataAsset::ValidateLoadedBindings(*Owner, Roots, {}, Errors));
	Roots[1] = Bind(*Areas[0], TEXT("Deep"));
	Errors.Reset();
	TestFalse(TEXT("공유 장판의 깊은 경로도 거부"), UWeaponEffectDataAsset::ValidateLoadedBindings(*Owner, Roots, {}, Errors));
	Areas.Last()->OnHitEffects.Add(Bind(*Areas.Last(), TEXT("Cycle")));
	Roots.SetNum(1);
	Errors.Reset();
	TestFalse(TEXT("지연 장판 순환 거부"), UWeaponEffectDataAsset::ValidateLoadedBindings(*Owner, Roots, {}, Errors));
	Areas.Last()->OnHitEffects.Reset();

	// 선택 에셋 참조가 해소되지 않아도 장판의 슬롯과 피해는 유지
	Areas[0]->OnHitEffects.Reset();
	Areas[0]->AreaNiagara = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/Tests/Enemies/MissingCue.MissingCue")));
	UWeaponAreaSubsystem* Subsystem = World.GetSubsystem<UWeaponAreaSubsystem>();
	ACombatExtensionReceiver* Target = World.SpawnActor<ACombatExtensionReceiver>(FVector(0, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("장판 피해 대상"), Target))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	FCombatAttackSpec AreaAttack = MakeAttack(FGuid::NewGuid());
	const TSharedPtr<const FWeaponEffectAssetLease> Lease = MakeShared<FWeaponEffectAssetLease>();
	TestTrue(TEXT("Pet GUID와 Niagara 없이 장판 가동"),
		Subsystem->TryActivateArea(Target->GetActorLocation(), *Areas[0], AreaAttack, Lease));
	Fixture.Advance(0.02f);
	Fixture.Advance(1.05f);
	TestEqual(TEXT("선택 Niagara 없이 스냅샷 피해 적용"), Target->GetHealth(), 90.f);
	TArray<TWeakObjectPtr<AWeaponAreaActor>> Active;
	Subsystem->GetActiveAreas(Active);
	TestTrue(TEXT("장판 종료 후 슬롯 정리"), Active.IsEmpty());

	// 폭발 도중 장판을 회수하면 이후 대상과 넉백을 처리하지 않음
	TStrongObjectPtr<UExplosionWeaponEffectDataAsset> Explosion(NewObject<UExplosionWeaponEffectDataAsset>());
	Explosion->RadiusCm = 320.f;
	Explosion->KnockbackSpeedCmPerSecond = 300.f;
	const bool bCheckRenderedCue = FApp::CanEverRender();
	TStrongObjectPtr<UObject> Cue;
	const UClass* CueComponentClass = nullptr;
	const FObjectPropertyBase* CueAssetProperty = nullptr;
	if (bCheckRenderedCue)
	{
		const FSoftObjectPath CuePath(TEXT("/Game/FX/Combat/Explosion/Wind/NS_ExplosionMidAirSmall.NS_ExplosionMidAirSmall"));
		Cue.Reset(CuePath.TryLoad());
		CueComponentClass = FindObject<UClass>(nullptr, TEXT("/Script/Niagara.NiagaraComponent"));
		CueAssetProperty = CueComponentClass ? FindFProperty<FObjectPropertyBase>(CueComponentClass, TEXT("Asset")) : nullptr;
		if (!TestNotNull(TEXT("폭발 연출 대조 애셋"), Cue.Get())
			|| !TestNotNull(TEXT("폭발 연출 컴포넌트 관측 필드"), CueAssetProperty))
		{
			return Fixture.Finish(*this, LimitsId, Attempt);
		}
		Explosion->ExplosionNiagara = TSoftObjectPtr<UNiagaraSystem>(CuePath);
	}
	const auto CountCues = [&World, &Cue, CueComponentClass, CueAssetProperty]()
	{
		int32 Count = 0;
		for (TObjectIterator<UActorComponent> It; It; ++It)
		{
			if (It->IsA(CueComponentClass) && It->GetWorld() == &World
				&& CueAssetProperty->GetObjectPropertyValue_InContainer(*It) == Cue.Get())
			{
				++Count;
			}
		}
		return Count;
	};
	Areas[0]->RadiusCm = 60.f;
	Areas[0]->MaxActivePerSourceAndEffect = 1;
	Areas[0]->OnHitEffects.Add(Bind(*Explosion, TEXT("RetireDuringChild")));
	const FVector Center = Target->GetActorLocation();
	ABaseEnemyCharacter* RetiringHitTarget = World.SpawnActor<ABaseEnemyCharacter>(
		Center + FVector(160.f, 0.f, 0.f), FRotator::ZeroRotator);
	ACombatExtensionReceiver* LaterTarget = World.SpawnActor<ACombatExtensionReceiver>(
		Center + FVector(260.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("장판 회수 콜백 대상"), RetiringHitTarget) || !TestNotNull(TEXT("후순위 폭발 대상"), LaterTarget))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	FEnemyDataRow Row{};
	Row.Health = 100.f;
	RetiringHitTarget->ActivateActor_Implementation();
	if (!TestTrue(TEXT("장판 회수 콜백 대상 준비"),
		RetiringHitTarget->TryInitializeEnemy(Row, FWaveDifficultyValues{}) && RetiringHitTarget->MarkEnemyCombatReady()))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	RetiringHitTarget->GetCapsuleComponent()->SetCollisionObjectType(ECC_GameTraceChannel3);
	RetiringHitTarget->GetCharacterMovement()->SetComponentTickEnabled(false);
	TStrongObjectPtr<UCombatContractTestProbe> Probe(NewObject<UCombatContractTestProbe>());
	RetiringHitTarget->OnTakeAnyDamage.AddDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveAny);
	if (!TestTrue(TEXT("회수 콜백용 장판 가동"), Subsystem->TryActivateArea(Center, *Areas[0], AreaAttack, Lease)))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	Subsystem->GetActiveAreas(Active);
	if (!TestTrue(TEXT("회수 가능한 장판 하나"), Active.Num() == 1 && Active[0].IsValid()))
	{
		return Fixture.Finish(*this, LimitsId, Attempt);
	}
	const TWeakObjectPtr<AWeaponAreaActor> OldArea = Active[0];
	Probe->OnAny = [&World, OldArea]()
	{
		if (AWeaponAreaActor* Actor = OldArea.Get())
		{
			World.GetSubsystem<UObjectPoolSubsystem>()->ReturnPoolActor(Actor);
		}
	};
	Fixture.Advance(1.10f);
	TestEqual(TEXT("폭발 자식 피격 중 회수"), Probe->AnyCount, 1);
	TestEqual(TEXT("회수 시점 자식 실피해"), Probe->AnyDamage, 10.f);
	TestTrue(TEXT("회수 뒤 자식 넉백 없음"), RetiringHitTarget->GetCharacterMovement()->PendingLaunchVelocity.IsZero());
	TestEqual(TEXT("회수 뒤 후순위 대상 HP 유지"), LaterTarget->GetHealth(), 100.f);
	Subsystem->GetActiveAreas(Active);
	TestTrue(TEXT("회수된 장판 슬롯 없음"), Active.IsEmpty());
	RetiringHitTarget->OnTakeAnyDamage.RemoveDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveAny);
	Probe->OnAny = {};
	if (bCheckRenderedCue)
	{
		TestEqual(TEXT("회수 뒤 폭발 연출 생성 없음"), CountCues(), 0);
	}
	if (TestTrue(TEXT("회수 없는 다음 장판 가동"), Subsystem->TryActivateArea(Center, *Areas[0], AreaAttack, Lease)))
	{
		Fixture.Advance(1.10f);
		TestEqual(TEXT("다음 장판의 후순위 대상 피해"), LaterTarget->GetHealth(), 90.f);
		TestTrue(TEXT("회수 없는 폭발 넉백"), RetiringHitTarget->GetCharacterMovement()->PendingLaunchVelocity.X > 0.f);
		if (bCheckRenderedCue)
		{
			TestTrue(TEXT("회수 없는 폭발 연출 생성"), CountCues() > 0);
		}
	}
	return Fixture.Finish(*this, LimitsId, Attempt);
}

#endif
