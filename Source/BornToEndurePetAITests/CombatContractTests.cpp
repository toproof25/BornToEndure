/**
 * @file CombatContractTests.cpp
 * @brief 피해 수신자, 세대별 재전송과 주기 피해 계약을 격리 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "CombatContractTestProbe.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Combat/CombatDamageMath.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatTypes.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"

#include <limits>

struct FCombatContractTestAccess
{
	static float Health(const ABaseEnemyCharacter& Enemy) { return Enemy.CurrentHealth; }
	static void SetRole(ABaseEnemyCharacter& Enemy, ENetRole Role) { Enemy.SetRole(Role); }
	static void TryContact(ABaseEnemyCharacter& Enemy) { Enemy.TryAttackNearestTarget(); }
	static bool IsContactReady(const ABaseEnemyCharacter& Enemy) { return Enemy.bCanAttack; }

	static void BindCues(ABaseEnemyCharacter& Enemy, TFunction<void()> OnSound, TFunction<void()> OnNiagara)
	{
		Enemy.HitEnemySoundId = FPrimaryAssetId(FPrimaryAssetType(TEXT("SoundDataAsset")), TEXT("P01Probe"));
		Enemy.HitEnemyNiagaraId = FPrimaryAssetId(FPrimaryAssetType(TEXT("NiagaraDataAsset")), TEXT("P01Probe"));
		Enemy.OnEnemyHitSound.BindLambda([OnSound = MoveTemp(OnSound)](FName, FVector)
		{
			if (OnSound)
			{
				OnSound();
			}
		});
		Enemy.OnEnemyHitNiagara.BindLambda([OnNiagara = MoveTemp(OnNiagara)](FName, FVector)
		{
			if (OnNiagara)
			{
				OnNiagara();
			}
		});
	}
};

namespace
{
	constexpr auto ReceiverId = TEXT("BornToEndure.Combat.Receiver");
	constexpr auto PeriodicId = TEXT("BornToEndure.Combat.Periodic");

	struct FCombatTestWorld
	{
		TStrongObjectPtr<UGameInstance> GameInstance;
		UWorld* World = nullptr;
		TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeapon;
		uint64 Frame = GFrameCounter;

		bool Initialize()
		{
			GameInstance.Reset(NewObject<UGameInstance>(GEngine));
			GameInstance->InitializeStandalone();
			World = GameInstance->GetWorld();
			const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
			if (!World || !World->SetGameMode(URL))
			{
				return false;
			}
			World->CreateAISystem();
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();
			return true;
		}

		bool Cleanup()
		{
			if (!World)
			{
				return false;
			}
			UWorld* ReleasedWorld = World;
			World = nullptr;
			ReleasedWorld->EndPlay(EEndPlayReason::EndPlayInEditor);
			GameInstance->Shutdown();
			GEngine->DestroyWorldContext(ReleasedWorld);
			ReleasedWorld->DestroyWorld(false);
			FireWeapon.Reset();
			GameInstance.Reset();
			return GEngine->GetWorldContextFromWorld(ReleasedWorld) == nullptr;
		}

		~FCombatTestWorld()
		{
			if (World)
			{
				Cleanup();
			}
		}

		void Tick(float Seconds)
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++Frame);
			World->Tick(LEVELTICK_All, Seconds);
		}

		APetCompanionCharacter* SpawnPet(TSubclassOf<APetCompanionCharacter> PetClass = APetCompanionCharacter::StaticClass())
		{
			UDataTable* Source = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
			UPetBaseDataAsset* PetSource = LoadObject<UPetBaseDataAsset>(nullptr,
				TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
			if (!Source || !PetSource)
			{
				return nullptr;
			}
			UDataTable* Weapons = DuplicateObject<UDataTable>(Source, GameInstance.Get());
			FireWeapon = InstallEffectlessWeaponFixture(*Weapons, TEXT("Weapon_Fire_01"));
			if (!FireWeapon)
			{
				return nullptr;
			}
			GameInstance->GetSubsystem<UItemPoolSubsystem>()->InitializeItemPoolSubsystem(Weapons, 1);
			UPetBaseDataAsset* Data = DuplicateObject<UPetBaseDataAsset>(PetSource, GameInstance.Get());
			Data->BaseStats.BaseValues.Add(EPetStatType::MaxHealth, 100.f);
			Data->BaseStats.BaseValues.Add(EPetStatType::CurrentHealth, 80.f);
			Data->BaseStats.BaseValues.Add(EPetStatType::Defense, 50.f);
			Data->ElementResistances.Reset();
			Data->ElementResistances.Add(FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Water")), 1.f);
			APawn* Owner = World->SpawnActor<APawn>();
			APetCompanionCharacter* Pet = World->SpawnActor<APetCompanionCharacter>(PetClass);
			return Pet && Owner && Pet->TryInitializePet(TEXT("Pet_02"), Data, Owner, FGuid::NewGuid()) ? Pet : nullptr;
		}
	};

	FEnemyDataRow MakeEnemyRow(float Health)
	{
		FEnemyDataRow Row {};
		Row.Health = Health;
		Row.MovementSpeed = 300.f;
		Row.RewardExp = 10.f;
		Row.RewardGold = 20;
		return Row;
	}

	ABaseEnemyCharacter* PrepareEnemy(ABaseEnemyCharacter* Enemy, const FEnemyDataRow& Row)
	{
		return Enemy && Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues{}) && Enemy->MarkEnemyCombatReady() ? Enemy : nullptr;
	}

	FCombatAttackSpec MakeSpec(float Amount)
	{
		FCombatAttackSpec Spec;
		Spec.RootAttackId = FGuid::NewGuid();
		Spec.AttackInstanceId = FGuid::NewGuid();
		Spec.ProcAttackScopeId = Spec.RootAttackId;
		Spec.CascadeId = Spec.RootAttackId;
		Spec.DamageContext.Origin = ECombatAttackOrigin::Direct;
		Spec.DamageBeforeTargetModifiers = Amount;
		return Spec;
	}

	FCombatHitResult Submit(AActor* Target, const FCombatAttackSpec& Spec, FRootAttackRuntimeState* State = nullptr)
	{
		return FCombatHitResolver::ResolveHit(FCombatHitRequest::Issue(FCombatTargetRef::Capture(Target), Spec.AttackInstanceId), Spec, State);
	}

	bool FinishTest(FAutomationTestBase& Test, FCombatTestWorld& Fixture, const TCHAR* TestId, const FGuid& Attempt)
	{
		const bool bCleanup = Test.TestTrue(TEXT("격리 월드 컨텍스트 정리"), Fixture.Cleanup());
		const bool bPassed = !Test.HasAnyErrors();
		Test.AddInfo(FString::Printf(TEXT("TestId=%s AttemptId=%s Assertions=%s Cleanup=%s Outcome=%s"),
			TestId, *Attempt.ToString(), bPassed ? TEXT("Passed") : TEXT("Failed"),
			bCleanup ? TEXT("Passed") : TEXT("Failed"), bPassed ? TEXT("Passed") : TEXT("Failed")));
		return bPassed;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTECombatReceiverTest, "BornToEndure.Combat.Receiver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTECombatReceiverTest::RunTest(const FString& Parameters)
{
	const FGuid Attempt = FGuid::NewGuid();
	FCombatTestWorld Fixture;
	if (!TestTrue(TEXT("수신자 격리 월드"), Fixture.Initialize()))
	{
		return FinishTest(*this, Fixture, ReceiverId, Attempt);
	}

	// C01 · 완화 공식과 이력 포화 이후의 재전송
	const FGameplayTag Wind = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Wind"));
	const FGameplayTag Lightning = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Lightning"));
	TestEqual(TEXT("C01 피해 100, 저항 25%, 방어 50, HP 80"), BTECombatDamage::Calculate(100.f, 0.25f, 50.0, 80.f), 50.f);
	FEnemyDataRow Mitigated = MakeEnemyRow(80.f);
	Mitigated.DefensePower = 50.f;
	FEnemyElementResistanceEntry& WindResistance = Mitigated.ElementResistances.AddDefaulted_GetRef();
	WindResistance.ElementTag = Wind;
	WindResistance.ResistanceValue = 0.25f;
	ABaseEnemyCharacter* MathEnemy = PrepareEnemy(Fixture.World->SpawnActor<ABaseEnemyCharacter>(), Mitigated);
	ABaseEnemyCharacter* ReplayEnemy = PrepareEnemy(Fixture.World->SpawnActor<ABaseEnemyCharacter>(), MakeEnemyRow(16384.f));
	auto* Pet = Cast<ACombatContractForwardingPet>(Fixture.SpawnPet(ACombatContractForwardingPet::StaticClass()));
	if (!TestNotNull(TEXT("공식 Enemy"), MathEnemy) || !TestNotNull(TEXT("이력 Enemy"), ReplayEnemy)
		|| !TestNotNull(TEXT("Pet 수신자"), Pet))
	{
		return FinishTest(*this, Fixture, ReceiverId, Attempt);
	}
	FCombatAttackSpec WindHit = MakeSpec(100.f);
	WindHit.DamageContext.Element = Wind;
	TestEqual(TEXT("C01 Wind와 Enemy 방어 실제 적용"), Submit(MathEnemy, WindHit).AppliedDamage, 50.f);
	TestEqual(TEXT("C01 잔여 HP"), FCombatContractTestAccess::Health(*MathEnemy), 30.f);
	FCombatAttackSpec Tap = MakeSpec(1.f);
	const FCombatTargetRef ReplayLife = FCombatTargetRef::Capture(ReplayEnemy);
	const FCombatHitRequest First = FCombatHitRequest::Issue(ReplayLife, Tap.AttackInstanceId);
	const FCombatHitRequest FirstCopy = First;
	TestTrue(TEXT("C01 최초 발급 수락"), FCombatHitResolver::ResolveHit(First, Tap).bAcceptedHit);
	FCombatDamageContext Legacy;
	Legacy.Target = ReplayLife;
	Legacy.AttackId = FGuid::NewGuid();
	const FCombatDamageEvent LegacyFirst(Legacy);
	TestEqual(TEXT("C01 최초 레거시 수락"), ReplayEnemy->TakeDamage(1.f, LegacyFirst, nullptr, nullptr), 1.f);
	int32 LegacyAccepted = 1;
	for (int32 Index = 1; Index <= ICombatReceiver::MaxLegacyCombatHits; ++Index)
	{
		Legacy.AttackId = FGuid::NewGuid();
		LegacyAccepted += ReplayEnemy->TakeDamage(1.f, FCombatDamageEvent(Legacy), nullptr, nullptr) > 0.f;
	}
	TestEqual(TEXT("C01 레거시 포화 시 추가 ID 거부"), LegacyAccepted, ICombatReceiver::MaxLegacyCombatHits);
	int32 NativeAccepted = 0;
	for (int32 Index = 0; Index <= ICombatReceiver::MaxLegacyCombatHits; ++Index)
	{
		NativeAccepted += Submit(ReplayEnemy, Tap).bAcceptedHit;
	}
	TestEqual(TEXT("C01 포화 뒤에도 새 발급 요청 수락"), NativeAccepted, ICombatReceiver::MaxLegacyCombatHits + 1);
	const float BeforeReplay = FCombatContractTestAccess::Health(*ReplayEnemy);
	TestFalse(TEXT("C01 이력 경계 이후 최초 발급 사본 거부"), FCombatHitResolver::ResolveHit(FirstCopy, Tap).bAcceptedHit);
	TestEqual(TEXT("C01 이력 경계 이후 최초 레거시 거부"), ReplayEnemy->TakeDamage(1.f, LegacyFirst, nullptr, nullptr), 0.f);
	Legacy.AttackId = First.AttackId;
	TestEqual(TEXT("C01 발급 ID의 레거시 우회 거부"), ReplayEnemy->TakeDamage(1.f, FCombatDamageEvent(Legacy), nullptr, nullptr), 0.f);
	TestEqual(TEXT("C01 재전송 후 HP 불변"), FCombatContractTestAccess::Health(*ReplayEnemy), BeforeReplay);

	ABaseEnemyCharacter* ContactEnemy = Fixture.World->SpawnActor<ABaseEnemyCharacter>();
	if (!TestNotNull(TEXT("C03 접촉 Enemy"), ContactEnemy))
	{
		return FinishTest(*this, Fixture, ReceiverId, Attempt);
	}
	Pet->SetActorLocation(FVector(20100.f, 0.f, 5000.f));
	ContactEnemy->SetActorLocation(FVector(20000.f, 0.f, 5000.f));
	UCapsuleComponent* PetCapsule = Pet->GetCapsuleComponent();
	PetCapsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PetCapsule->SetCollisionResponseToAllChannels(ECR_Overlap);
	PetCapsule->SetGenerateOverlapEvents(true);
	UBoxComponent* ContactRange = ContactEnemy->FindComponentByClass<UBoxComponent>();
	ContactRange->SetBoxExtent(FVector(400.f));
	ContactRange->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ContactRange->SetCollisionResponseToAllChannels(ECR_Overlap);
	TestNotNull(TEXT("C03 접촉 Enemy 준비"), PrepareEnemy(ContactEnemy, MakeEnemyRow(100.f)));
	TestTrue(TEXT("C03 실제 접촉 후보"), ContactRange->IsOverlappingActor(Pet));

	// C03 · 스탯 쓰기 차단은 확률·쿨다운·보장 발동 앞에서 판정
	UPetStatComponent* Stats = Pet->GetStatComponent();
	FCombatAttackSpec BlockedSpec = MakeSpec(10.f);
	BlockedSpec.bGuaranteeEligibleHitEffects = true;
	TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier(NewObject<UWeaponDamageModifierEffectDataAsset>());
	Modifier->DamageMultiplier = 2.f;
	BlockedSpec.EffectOwnerId = FSoftObjectPath(Modifier.Get());
	FWeaponEffectBinding& RandomBinding = BlockedSpec.BeforeDamageEffects.AddDefaulted_GetRef();
	RandomBinding.BindingId = TEXT("WritesBlockedRandom");
	RandomBinding.Trigger = EWeaponEffectTrigger::BeforeDamage;
	RandomBinding.Chance = 0.5f;
	RandomBinding.EffectDefinition = Modifier.Get();
	FWeaponEffectBinding CooldownBinding = RandomBinding;
	CooldownBinding.BindingId = TEXT("WritesBlockedCooldown");
	CooldownBinding.ProcScope = EWeaponProcScope::PerWeaponCooldown;
	CooldownBinding.Chance = 1.f;
	CooldownBinding.CooldownSeconds = 10.f;
	BlockedSpec.BeforeDamageEffects.Add(CooldownBinding);
	TStrongObjectPtr<UExplosionWeaponEffectDataAsset> Explosion(NewObject<UExplosionWeaponEffectDataAsset>());
	FWeaponEffectBinding& Guaranteed = BlockedSpec.OnHitEffects.AddDefaulted_GetRef();
	Guaranteed.BindingId = TEXT("WritesBlockedGuaranteed");
	Guaranteed.Trigger = EWeaponEffectTrigger::OnHitConfirmed;
	Guaranteed.ProcScope = EWeaponProcScope::PerAttack;
	Guaranteed.Chance = 0.5f;
	Guaranteed.EffectDefinition = Explosion.Get();
	FRootAttackRuntimeState State(BlockedSpec.CascadeId, 11, FCombatCascadeLimits{});
	State.BindWeaponCooldownState(MakeShared<FWeaponCooldownState>(), Fixture.World);
	FCombatHitRequest Locked = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Pet), BlockedSpec.AttackInstanceId);
	Locked.ImpactPoint = Pet->GetActorLocation();
	int32 BlockedCalls = 0;
	int32 PetHealthCalls = 0;
	const FDelegateHandle HealthHandle = Pet->OnPetHealthChanged.AddLambda(
		[&PetHealthCalls](APetCompanionCharacter*, float, float) { ++PetHealthCalls; });
	const FDelegateHandle StatHandle = Stats->OnStatChanged.AddLambda([&](EPetStatType, float)
	{
		++BlockedCalls;
		TestFalse(TEXT("C03 스탯 콜백 중 HP 쓰기 불가"), Stats->CanWriteHealth());
		FCombatContractTestAccess::TryContact(*ContactEnemy);
		TestTrue(TEXT("C03 거부 시 접촉 쿨다운 미소비"), FCombatContractTestAccess::IsContactReady(*ContactEnemy));
		TestFalse(TEXT("C03 거부 결과"), FCombatHitResolver::ResolveHit(Locked, BlockedSpec, &State).bAcceptedHit);
	});
	const float PetBefore = Stats->GetCurrentHealth();
	FStatModifier StatChange;
	StatChange.StatType = EPetStatType::Defense;
	StatChange.ModType = EStatModifierType::Override;
	StatChange.Value = 60.f;
	Stats->ReplaceModifiersForSource(FGuid::NewGuid(), MakeArrayView(&StatChange, 1));
	Stats->OnStatChanged.Remove(StatHandle);
	TestEqual(TEXT("C03 스탯 통지 확인"), BlockedCalls, 1);
	TestEqual(TEXT("C03 HP 무변경"), Stats->GetCurrentHealth(), PetBefore);
	TestEqual(TEXT("C03 체력 이벤트 없음"), PetHealthCalls, 0);
	TestEqual(TEXT("C03 난수 미소비"), State.GetRngDrawCount(), 0);
	const FWeaponProcKey GuaranteedKey{ BlockedSpec.ProcAttackScopeId, BlockedSpec.EffectOwnerId, Guaranteed.BindingId };
	TestTrue(TEXT("C03 거부 시 보장 효과 실행 기록 없음"), State.TryMarkEffectExecuted(GuaranteedKey));
	Pet->bRejectForwardedDamage = true;
	FCombatContractTestAccess::TryContact(*ContactEnemy);
	TestTrue(TEXT("C03 가상 전달 거부 시 접촉 쿨다운 반환"), FCombatContractTestAccess::IsContactReady(*ContactEnemy));
	TestEqual(TEXT("C03 가상 전달 거부 후 HP 유지"), Stats->GetCurrentHealth(), PetBefore);
	Pet->bRejectForwardedDamage = false;
	FCombatContractTestAccess::TryContact(*ContactEnemy);
	TestFalse(TEXT("C03 입장 후 접촉 쿨다운 예약"), FCombatContractTestAccess::IsContactReady(*ContactEnemy));
	TestEqual(TEXT("C05 실제 접촉 원시 피해에 Pet 방어 적용"), Stats->GetCurrentHealth(), PetBefore - 6.25f);
	ContactEnemy->Destroy();
	BlockedSpec.OnHitEffects.Reset();
	const FWeaponProcKey CooldownKey{ BlockedSpec.ProcAttackScopeId, BlockedSpec.EffectOwnerId, CooldownBinding.BindingId };
	TestTrue(TEXT("C03 쿨다운 미소비"), State.TryRoll(CooldownKey, EWeaponProcScope::PerWeaponCooldown, 1.f, 10.f));
	TestTrue(TEXT("C03 차단 해제 후 같은 요청 수락"), FCombatHitResolver::ResolveHit(Locked, BlockedSpec, &State).bAcceptedHit);

	FCombatAttackSpec Invalid = MakeSpec(std::numeric_limits<float>::quiet_NaN());
	TestFalse(TEXT("C03 NaN 거부"), Submit(Pet, Invalid).bAcceptedHit);
	Invalid.DamageBeforeTargetModifiers = 0.f;
	TestFalse(TEXT("C03 0 거부"), Submit(Pet, Invalid).bAcceptedHit);
	Invalid.DamageBeforeTargetModifiers = 10.f;
	Invalid.DamageContext.SourceActor = Pet;
	TestFalse(TEXT("C03 아군 거부"), Submit(Pet, Invalid).bAcceptedHit);
	FCombatTestWorld Other;
	if (TestTrue(TEXT("C03 대조 월드 생성"), Other.Initialize()))
	{
		Invalid.DamageContext.SourceActor = Other.World->SpawnActor<AActor>();
		TestFalse(TEXT("C03 다른 월드의 출처 거부"), Submit(Pet, Invalid).bAcceptedHit);
		TestTrue(TEXT("C03 대조 월드 정리"), Other.Cleanup());
	}
	FCombatContractTestAccess::SetRole(*ReplayEnemy, ROLE_SimulatedProxy);
	TestFalse(TEXT("C03 비권한 수신 거부"), Submit(ReplayEnemy, Tap).bAcceptedHit);
	FCombatContractTestAccess::SetRole(*ReplayEnemy, ROLE_Authority);

	// C03 · 동기 가상 호출을 거치면서 수신 상태가 바뀌면 예약을 취소
	for (const bool bDestroy : { false, true })
	{
		ACombatContractForwardingEnemy* Forwarding = Fixture.World->SpawnActor<ACombatContractForwardingEnemy>();
		if (!TestNotNull(TEXT("가상 피해 전달 대조"), PrepareEnemy(Forwarding, MakeEnemyRow(80.f))))
		{
			continue;
		}
		Forwarding->OnForwarding = [Forwarding, bDestroy]()
		{
			if (bDestroy)
			{
				Forwarding->Destroy();
			}
			else
			{
				Forwarding->SetCanBeDamaged(false);
			}
		};
		FRootAttackRuntimeState ForwardState(BlockedSpec.CascadeId, 11, FCombatCascadeLimits{});
		ForwardState.BindWeaponCooldownState(MakeShared<FWeaponCooldownState>(), Fixture.World);
		Forwarding->bSaveForwardedEvent = true;
		FCombatHitRequest Request;
		Request.Target = FCombatTargetRef::Capture(Forwarding);
		Request.AttackId = FGuid::NewGuid();
		TestFalse(TEXT("C03 가상 전달 중 상태 무효화 거부"), FCombatHitResolver::ResolveHit(Request, BlockedSpec, &ForwardState).bAcceptedHit);
		TestEqual(TEXT("C03 전달 거부 후 난수 미소비"), ForwardState.GetRngDrawCount(), 0);
		TestTrue(TEXT("C03 전달 거부 후 쿨다운 미소비"),
			ForwardState.TryRoll(CooldownKey, EWeaponProcScope::PerWeaponCooldown, 1.f, 10.f));
		if (!bDestroy)
		{
			TestEqual(TEXT("C03 전달 거부 후 HP 유지"), FCombatContractTestAccess::Health(*Forwarding), 80.f);
			Forwarding->OnForwarding = nullptr;
			Forwarding->SetCanBeDamaged(true);
			Forwarding->bSaveForwardedEvent = false;
			if (TestTrue(TEXT("C03 복사된 내부 이벤트 확보"), Forwarding->SavedForwardedEvent.IsSet()))
			{
				TestEqual(TEXT("C03 만료한 내부 이벤트 사본 거부"),
					Forwarding->TakeDamage(10.f, Forwarding->SavedForwardedEvent.GetValue(), nullptr, nullptr), 0.f);
			}
			Forwarding->bPassZeroToSuper = true;
			TestEqual(TEXT("C03 내부 전달은 예약했던 피해를 사용"), Submit(Forwarding, MakeSpec(10.f)).AppliedDamage, 10.f);
		}
	}

	// C04 · 완전 저항, 무적, 치명상과 Pet Downed
	FCombatAttackSpec Resisted = MakeSpec(100.f);
	Resisted.DamageContext.Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Water"));
	const FCombatHitResult ImmuneHit = Submit(Pet, Resisted);
	TestTrue(TEXT("C04 완전 저항은 수락"), ImmuneHit.bAcceptedHit);
	TestEqual(TEXT("C04 완전 저항은 실제 감소 0"), ImmuneHit.AppliedDamage, 0.f);
	TestTrue(TEXT("C04 완전 저항 Confirmed 자격"), FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger::OnHitConfirmed, ImmuneHit));
	TestFalse(TEXT("C04 완전 저항 DamageApplied 제외"), FWeaponEffectExecutor::MatchesHitTrigger(EWeaponEffectTrigger::OnDamageApplied, ImmuneHit));

	APlayerCharacter* Player = Fixture.World->SpawnActor<APlayerCharacter>(FVector(0, 0, 5000), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player 수신자"), Player))
	{
		Pet->OnPetHealthChanged.Remove(HealthHandle);
		return FinishTest(*this, Fixture, ReceiverId, Attempt);
	}
	UPlayerHealthComponent* PlayerHP = Player->GetPlayerHealthComp();
	PlayerHP->SetInvincible(true);
	TestFalse(TEXT("C04 Player 무적 거부"), Submit(Player, Tap).bAcceptedHit);
	PlayerHP->SetInvincible(false);
	int32 PlayerDeathCount = 0;
	const FCombatTargetRef PlayerLife = FCombatTargetRef::Capture(Player);
	PlayerHP->OnPlayerDeath.AddLambda([&]()
	{
		++PlayerDeathCount;
		TestTrue(TEXT("C02 Player 사망 콜백에서 같은 생명의 사망 확인"),
			Player->WasCombatGenerationKilled(PlayerLife.ActivationGeneration));
		TestEqual(TEXT("C02 Player 사망 콜백 재진입 거부"),
			PlayerHP->HealthTakeDamage(1.f, FDamageEvent(), nullptr, nullptr), 0.f);
	});
	PlayerHP->OnPlayerHealthUpdate.AddLambda([&](float HP, float)
	{
		TestEqual(TEXT("C02 Player 콜백 HP 0"), HP, 0.f);
		TestTrue(TEXT("C02 Player 콜백 전 사망 확정"), Player->WasCombatGenerationKilled(PlayerLife.ActivationGeneration));
		TestEqual(TEXT("C02 Player 직접 HP 재진입 거부"), PlayerHP->HealthTakeDamage(1.f, FDamageEvent(), nullptr, nullptr), 0.f);
		Player->Destroy();
	});
	const FCombatHitResult PlayerDeath = Submit(Player, MakeSpec(1000.f));
	TestTrue(TEXT("C02 Player 파괴 후 결과 유지"), PlayerDeath.bKilled && PlayerDeath.AppliedDamage == 100.f);
	TestEqual(TEXT("C02 Player 사망 통지 1회"), PlayerDeathCount, 1);
	Pet->OnPetHealthChanged.Remove(HealthHandle);

	const TCHAR* PetCallbackNames[] = { TEXT("Downed"), TEXT("Health"), TEXT("StatusCleanup") };
	for (int32 Stage = 0; Stage < UE_ARRAY_COUNT(PetCallbackNames); ++Stage)
	{
		APetCompanionCharacter* DownedPet = Stage == 0 ? Pet : Fixture.SpawnPet();
		const FString Label = FString::Printf(TEXT("C02 Pet %s Destroy"), PetCallbackNames[Stage]);
		if (!TestNotNull(Label + TEXT(" 준비"), DownedPet))
		{
			continue;
		}
		const float LethalHP = DownedPet->GetStatComponent()->GetCurrentHealth();
		const FCombatTargetRef OldPetLife = FCombatTargetRef::Capture(DownedPet);
		int32 DestructionCallbacks = 0;
		const auto DestroyFromCallback = [&]()
		{
			++DestructionCallbacks;
			TestFalse(Label + TEXT(" 콜백 전 Downed"), DownedPet->IsPetAlive());
			TestEqual(Label + TEXT(" 콜백 HP"), DownedPet->GetStatComponent()->GetCurrentHealth(), 0.f);
			TestEqual(Label + TEXT(" 재진입 거부"), DownedPet->TakeDamage(1.f, FDamageEvent(), nullptr, nullptr), 0.f);
			TestTrue(Label + TEXT(" 콜백에서 실제 파괴"), DownedPet->Destroy());
		};
		int32 DownedCount = 0;
		const FDelegateHandle DownedHandle = DownedPet->OnPetLifeStateChanged.AddLambda(
			[&](APetCompanionCharacter*, EPetLifeState Life)
		{
			++DownedCount;
			TestEqual(Label + TEXT(" Downed 통지 상태"), Life, EPetLifeState::Downed);
			if (Stage == 0)
			{
				DestroyFromCallback();
			}
		});
		int32 LethalHealthNotifications = 0;
		const FDelegateHandle PetHPHandle = DownedPet->OnPetHealthChanged.AddLambda(
			[&](APetCompanionCharacter*, float HP, float)
		{
			++LethalHealthNotifications;
			TestEqual(Label + TEXT(" 치명 HP 통지값"), HP, 0.f);
			if (Stage == 1)
			{
				DestroyFromCallback();
			}
		});
		UCombatStatusEffectComponent* PetStatus = DownedPet->FindComponentByClass<UCombatStatusEffectComponent>();
		FDelegateHandle PetStatusHandle;
		if (Stage == 2)
		{
			FCombatStatusEffectSpec Slow;
			Slow.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
			Slow.DurationSeconds = 10.f;
			Slow.MoveSpeed.bEnabled = true;
			Slow.MoveSpeed.Reduction = 0.1f;
			FCombatDamageContext EffectContext;
			EffectContext.AttackId = FGuid::NewGuid();
			EffectContext.Target = OldPetLife;
			TestTrue(Label + TEXT(" 정리 대상 등록"), PetStatus->TryApplyStatus(Slow, EffectContext, 100.f));
			PetStatusHandle = PetStatus->OnStatusChanged.AddLambda([&](FGameplayTag, int32 Stack)
			{
				if (Stack == 0)
				{
					DestroyFromCallback();
				}
			});
		}
		const FCombatHitResult Downed = Submit(DownedPet, MakeSpec(10000.f));
		TestTrue(Label + TEXT(" Downed와 처치 분리"), Downed.bAcceptedHit && Downed.bDowned && !Downed.bKilled);
		TestEqual(Label + TEXT(" 실제 감소"), Downed.AppliedDamage, LethalHP);
		TestFalse(Label + TEXT(" 이전 생명 무효"), OldPetLife.IsCurrent());
		TestEqual(Label + TEXT(" 선택한 파괴 콜백 1회"), DestructionCallbacks, 1);
		TestEqual(Label + TEXT(" 유효 Downed 통지"), DownedCount, Stage == 2 ? 0 : 1);
		TestEqual(Label + TEXT(" 유효 HP 통지"), LethalHealthNotifications, Stage == 1 ? 1 : 0);
		if (IsValid(DownedPet))
		{
			DownedPet->OnPetLifeStateChanged.Remove(DownedHandle);
			DownedPet->OnPetHealthChanged.Remove(PetHPHandle);
			PetStatus->OnStatusChanged.Remove(PetStatusHandle);
		}
	}

	// C05 · General, Point, Radial은 같은 HP 권한에서 한 번만 통지
	TStrongObjectPtr<UCombatContractTestProbe> Probe(NewObject<UCombatContractTestProbe>());
	ReplayEnemy->OnTakeAnyDamage.AddDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveAny);
	ReplayEnemy->OnTakePointDamage.AddDynamic(Probe.Get(), &UCombatContractTestProbe::ReceivePoint);
	ReplayEnemy->OnTakeRadialDamage.AddDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveRadial);
	TestEqual(TEXT("C05 일반 UE 피해"), UGameplayStatics::ApplyDamage(ReplayEnemy, 10.f, nullptr, nullptr, nullptr), 10.f);
	FHitResult Point(ReplayEnemy, ReplayEnemy->GetCapsuleComponent(), FVector(10.f, 20.f, 30.f), FVector::UpVector);
	Point.ImpactPoint = FVector(10.f, 20.f, 30.f);
	Point.BoneName = TEXT("ContractProbe");
	TestEqual(TEXT("C05 Point 실제 피해"), UGameplayStatics::ApplyPointDamage(ReplayEnemy,
		10.f, FVector::ForwardVector, Point, nullptr, nullptr, nullptr), 10.f);
	TestEqual(TEXT("C05 Point 통지값"), Probe->PointDamage, 10.f);
	FHitResult ForeignPoint(MathEnemy, MathEnemy->GetCapsuleComponent(), FVector::ZeroVector, FVector::UpVector);
	TestEqual(TEXT("C05 다른 수신자의 컴포넌트로 향한 Point 거부"),
		UGameplayStatics::ApplyPointDamage(ReplayEnemy, 10.f, FVector::ForwardVector, ForeignPoint, nullptr, nullptr, nullptr), 0.f);
	TestTrue(TEXT("C05 Point 원본 정보"), Probe->Location == Point.ImpactPoint && Probe->HitBone == Point.BoneName
		&& Probe->Direction == FVector::ForwardVector && Probe->Component.Get() == ReplayEnemy->GetCapsuleComponent());
	FRadialDamageEvent Radial;
	Radial.Origin = FVector(40.f, 20.f, 10.f);
	Radial.Params = FRadialDamageParams(100.f, 20.f, 10.f, 110.f, 1.f);
	FHitResult& RadialHit = Radial.ComponentHits.Add_GetRef(Point);
	RadialHit.ImpactPoint = Radial.Origin + FVector(60.f, 0.f, 0.f);
	TestEqual(TEXT("C05 Radial 중간 감쇠 1회"), ReplayEnemy->TakeDamage(100.f, Radial, nullptr, nullptr), 60.f);
	TestEqual(TEXT("C05 Radial 중간 통지 값"), Probe->RadialDamage, 60.f);
	Radial.ComponentHits[0].ImpactPoint = Radial.Origin + FVector(110.f, 0.f, 0.f);
	TestEqual(TEXT("C05 Radial 최소 피해"), ReplayEnemy->TakeDamage(100.f, Radial, nullptr, nullptr), 20.f);
	TestTrue(TEXT("C05 Radial 원본 위치와 통지"), Probe->Location == Radial.Origin && Probe->RadialDamage == 20.f);
	TestEqual(TEXT("C05 Point 1회"), Probe->PointCount, 1);
	TestEqual(TEXT("C05 Radial 2회"), Probe->RadialCount, 2);
	TestEqual(TEXT("C05 UE Any는 유효 경로당 1회"), Probe->AnyCount, 4);

	// C02 · 매 콜백을 독립적으로 중단시키고 사망·지급·세대를 관찰
	UObjectPoolSubsystem* Pool = Fixture.World->GetSubsystem<UObjectPoolSubsystem>();
	Pool->InitializePoolForClass(ABaseEnemyCharacter::StaticClass(), 1);
	AActor* ProgressionOwner = Fixture.World->SpawnActor<AActor>();
	UPlayerExperienceComponent* Experience = NewObject<UPlayerExperienceComponent>(ProgressionOwner);
	ProgressionOwner->AddInstanceComponent(Experience);
	Experience->RegisterComponent();

	const TCHAR* CallbackNames[] = { TEXT("Any"), TEXT("Point"), TEXT("Radial"), TEXT("Sound"),
		TEXT("Niagara"), TEXT("Collision"), TEXT("DeathConfirmed"), TEXT("Reward"), TEXT("PoolCleanup") };
	for (int32 Stage = 0; Stage < UE_ARRAY_COUNT(CallbackNames); ++Stage)
	{
		for (const bool bDestroy : { false, true })
		{
			const FString Label = FString::Printf(TEXT("C02 %s %s"), CallbackNames[Stage], bDestroy ? TEXT("Destroy") : TEXT("Return"));
			ABaseEnemyCharacter* Enemy = PrepareEnemy(Cast<ABaseEnemyCharacter>(
				Pool->RequestPoolActor(ABaseEnemyCharacter::StaticClass())), MakeEnemyRow(15.f));
			if (!TestNotNull(Label + TEXT(" 초기화"), Enemy))
			{
				continue;
			}
			Enemy->SetActorLocation(FVector(10000.f, 0.f, 5000.f));
			const FCombatTargetRef OldLife = FCombatTargetRef::Capture(Enemy);
			const int32 GoldBefore = Experience->GetCurrentGold();
			const float ExpBefore = Experience->GetCurrentEXP();
			Experience->RegisterEnemyPayload(Enemy);
			TStrongObjectPtr<UCombatContractTestProbe> CallbackProbe(NewObject<UCombatContractTestProbe>());
			ABaseEnemyCharacter* ReentrantLoan = nullptr;
			int32 Injected = 0;
			const auto Inject = [&]()
			{
				++Injected;
				TestTrue(Label + TEXT(" 콜백 전 처치 확정"), Enemy->WasGenerationKilled(OldLife.ActivationGeneration));
				TestEqual(Label + TEXT(" 콜백 HP 0"), FCombatContractTestAccess::Health(*Enemy), 0.f);
				TestEqual(Label + TEXT(" 재진입 0"), Enemy->TakeDamage(5.f, FDamageEvent(), nullptr, nullptr), 0.f);
				if (bDestroy)
				{
					Enemy->Destroy();
				}
				else
				{
					Pool->ReturnPoolActor(Enemy);
					IPoolable::Execute_DeactivateActor(Enemy);
					ReentrantLoan = Cast<ABaseEnemyCharacter>(Pool->RequestPoolActor(ABaseEnemyCharacter::StaticClass()));
					TestTrue(Label + TEXT(" 콜백 중 동일 Actor 대여 금지"), ReentrantLoan != Enemy);
				}
			};

			int32 ConfirmedCount = 0;
			const FDelegateHandle Confirmed = Enemy->OnEnemyDeathConfirmed.AddLambda([&](ABaseEnemyCharacter* Actor, uint32 Generation)
			{
				++ConfirmedCount;
				TestTrue(Label + TEXT(" 이전 세대 통지"), Actor == Enemy && Generation == OldLife.ActivationGeneration);
				if (Stage == 6)
				{
					Inject();
				}
			});

			Enemy->OnTakeAnyDamage.AddDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveAny);
			Enemy->OnTakePointDamage.AddDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceivePoint);
			Enemy->OnTakeRadialDamage.AddDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveRadial);
			Enemy->OnEnemyKilled.AddDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveReward);
			if (Stage == 0) { CallbackProbe->OnAny = Inject; }
			if (Stage == 1) { CallbackProbe->OnPoint = Inject; }
			if (Stage == 2) { CallbackProbe->OnRadial = Inject; }
			FCombatContractTestAccess::BindCues(*Enemy, Stage == 3 ? TFunction<void()>(Inject) : TFunction<void()>{},
				Stage == 4 ? TFunction<void()>(Inject) : TFunction<void()>{});
			if (Stage == 7) { CallbackProbe->OnReward = Inject; }

			APlayerCharacter* OverlapActor = nullptr;
			if (Stage == 5)
			{
				FActorSpawnParameters Spawn;
				Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				OverlapActor = Fixture.World->SpawnActor<APlayerCharacter>(Enemy->GetActorLocation(), FRotator::ZeroRotator, Spawn);
				if (TestNotNull(Label + TEXT(" 겹침 상대"), OverlapActor))
				{
					for (UCapsuleComponent* Capsule : { Enemy->GetCapsuleComponent(), OverlapActor->GetCapsuleComponent() })
					{
						Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
						Capsule->SetCollisionResponseToAllChannels(ECR_Overlap);
						Capsule->SetGenerateOverlapEvents(true);
						Capsule->UpdateOverlaps();
					}
					TestTrue(Label + TEXT(" 실제 겹침 형성"), Enemy->IsOverlappingActor(OverlapActor));
					CallbackProbe->OnOverlapEnded = Inject;
					Enemy->OnActorEndOverlap.AddDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveOverlapEnd);
				}
			}

			UCombatStatusEffectComponent* Status = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
			FDelegateHandle CleanupCallback;
			if (Stage == 8)
			{
				FCombatStatusEffectSpec Slow;
				Slow.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
				Slow.DurationSeconds = 2.f;
				Slow.MoveSpeed.bEnabled = true;
				Slow.MoveSpeed.Reduction = 0.1f;
				FCombatDamageContext EffectContext;
				EffectContext.AttackId = FGuid::NewGuid();
				EffectContext.Target = OldLife;
				TestTrue(Label + TEXT(" 정리 대상 상태 등록"), Status->TryApplyStatus(Slow, EffectContext, 15.f));
				CleanupCallback = Status->OnStatusChanged.AddLambda([&](FGameplayTag, int32 Stack)
				{
					if (Stack == 0)
					{
						Inject();
					}
				});
			}

			FCombatDamageContext Credit;
			Credit.Target = OldLife;
			Credit.AttackId = FGuid::NewGuid();
			Credit.SourcePetInstanceId = FGuid::NewGuid();
			Credit.SourcePetRowName = TEXT("Pet_Contract");
			float Applied = 0.f;
			if (Stage == 1 || Stage == 2)
			{
				// 일반 UE 이벤트에도 사망 확정은 동일하며 기존 보상 자격은 Pet 문맥이 있어야 합니다.
				FHitResult Impact(Enemy, Enemy->GetCapsuleComponent(), Enemy->GetActorLocation(), FVector::UpVector);
				Impact.ImpactPoint = Enemy->GetActorLocation();
				if (Stage == 1)
				{
					Applied = Enemy->TakeDamage(200.f, FPointDamageEvent(200.f, Impact, FVector::ForwardVector, nullptr), nullptr, nullptr);
				}
				else
				{
					FRadialDamageEvent Splash;
					Splash.Origin = Enemy->GetActorLocation();
					Splash.Params = FRadialDamageParams(200.f, 200.f, 10.f, 100.f, 1.f);
					Splash.ComponentHits.Add(Impact);
					Applied = Enemy->TakeDamage(200.f, Splash, nullptr, nullptr);
				}
			}
			else
			{
				FCombatAttackSpec Kill = MakeSpec(200.f);
				Kill.DamageContext = Credit;
				const FCombatHitResult Hit = Submit(Enemy, Kill);
				TestTrue(Label + TEXT(" 반환된 결과 처치 유지"), Hit.bKilled && Hit.bAcceptedHit && !Hit.bDowned);
				Applied = Hit.AppliedDamage;
			}
			TestEqual(Label + TEXT(" 초과 피해"), Applied, 15.f);
			TestEqual(Label + TEXT(" 독립 콜백 1회"), Injected, 1);
			TestEqual(Label + TEXT(" 사망 통지 1회"), ConfirmedCount, 1);
			const bool bEligible = Stage != 1 && Stage != 2;
			TestEqual(Label + TEXT(" Gold 지급"), Experience->GetCurrentGold(), GoldBefore + (bEligible ? 20 : 0));
			TestEqual(Label + TEXT(" XP 지급"), Experience->GetCurrentEXP(), ExpBefore + (bEligible ? 10.f : 0.f));
			if (IsValid(Enemy) && !Enemy->IsActorBeingDestroyed())
			{
				Enemy->OnEnemyDeathConfirmed.Remove(Confirmed);
				Status->OnStatusChanged.Remove(CleanupCallback);
				Enemy->OnActorEndOverlap.RemoveDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveOverlapEnd);
				Enemy->OnEnemyKilled.RemoveDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveReward);
				Enemy->OnTakeAnyDamage.RemoveDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveAny);
				Enemy->OnTakePointDamage.RemoveDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceivePoint);
				Enemy->OnTakeRadialDamage.RemoveDynamic(CallbackProbe.Get(), &UCombatContractTestProbe::ReceiveRadial);
				FCombatContractTestAccess::BindCues(*Enemy, {}, {});
				TestTrue(Label + TEXT(" 통지 이후 풀 반환"), Enemy->IsHidden());
				IPoolable::Execute_ActivateActor(Enemy);
				TestNotNull(Label + TEXT(" 새 세대 준비"), PrepareEnemy(Enemy, MakeEnemyRow(75.f)));
				TestFalse(Label + TEXT(" 이전 세대 무효"), OldLife.IsCurrent());
				TestEqual(Label + TEXT(" 이전 피해 재전송"), Enemy->TakeDamage(100.f, FCombatDamageEvent(Credit), nullptr, nullptr), 0.f);
				TestEqual(Label + TEXT(" 새 세대 HP 보존"), FCombatContractTestAccess::Health(*Enemy), 75.f);
				Pool->ReturnPoolActor(Enemy);
			}
			if (IsValid(ReentrantLoan))
			{
				Pool->ReturnPoolActor(ReentrantLoan);
			}
			if (IsValid(OverlapActor))
			{
				OverlapActor->Destroy();
			}
		}
	}
	return FinishTest(*this, Fixture, ReceiverId, Attempt);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTECombatPeriodicTest, "BornToEndure.Combat.Periodic",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTECombatPeriodicTest::RunTest(const FString& Parameters)
{
	const FGuid Attempt = FGuid::NewGuid();
	FCombatTestWorld Fixture;
	if (!TestTrue(TEXT("주기 피해 격리 월드"), Fixture.Initialize()))
	{
		return FinishTest(*this, Fixture, PeriodicId, Attempt);
	}
	const FGameplayTag Burning = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Burning"));
	const FGameplayTag Fire = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Fire"));
	FEnemyDataRow Row = MakeEnemyRow(100.f);
	Row.DefensePower = 100.f;
	ABaseEnemyCharacter* Enemy = PrepareEnemy(Fixture.World->SpawnActor<ABaseEnemyCharacter>(), Row);
	if (!TestNotNull(TEXT("주기 피해 Enemy"), Enemy))
	{
		return FinishTest(*this, Fixture, PeriodicId, Attempt);
	}
	UCombatStatusEffectComponent* Status = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();

	// C06 · 갱신은 예정 시각을 유지하고 이후 실피해만 새 출처에 귀속
	FCombatStatusEffectSpec Spec;
	Spec.StatusTag = Burning;
	Spec.DurationSeconds = 1.f;
	Spec.StackPolicy = ECombatStatusStackPolicy::Refresh;
	Spec.MaxStacks = 1;
	Spec.PeriodicDamage.bEnabled = true;
	Spec.PeriodicDamage.Element = Fire;
	Spec.PeriodicDamage.Magnitude = 10.f;
	Spec.PeriodicDamage.IntervalSeconds = 0.5f;
	FCombatDamageContext Credit;
	Credit.Target = FCombatTargetRef::Capture(Enemy);
	Credit.AttackId = FGuid::NewGuid();
	Credit.SourcePetInstanceId = FGuid::NewGuid();
	Credit.SourcePetRowName = TEXT("Pet_First");
	TestTrue(TEXT("C06 Burning 최초"), Status->TryApplyStatus(Spec, Credit, Row.Health));
	double Expires = 0.0;
	double OriginalTick = 0.0;
	TestTrue(TEXT("C06 최초 틱 예약 조회"), Status->GetActiveStatusTiming(Burning, Expires, OriginalTick));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Fixture.Tick(0.125f);
	}
	Credit.AttackId = FGuid::NewGuid();
	Credit.SourcePetInstanceId = FGuid::NewGuid();
	Credit.SourcePetRowName = TEXT("Pet_Refresh");
	TestTrue(TEXT("C06 다른 Pet의 갱신"), Status->TryApplyStatus(Spec, Credit, Row.Health));
	double RefreshTick = 0.0;
	TestTrue(TEXT("C06 갱신 틱 예약 조회"), Status->GetActiveStatusTiming(Burning, Expires, RefreshTick));
	TestEqual(TEXT("C06 기존 틱 위상 보존"), RefreshTick, OriginalTick);
	TestEqual(TEXT("C06 예약 경계 전 HP 유지"), FCombatContractTestAccess::Health(*Enemy), 100.f);
	// UE TimerManager는 프레임이 예약 시각을 지난 뒤 만료 콜백을 실행합니다.
	Fixture.Tick(0.125f);
	Fixture.Tick(0.125f);
	Fixture.Tick(0.125f);
	TestEqual(TEXT("C06 새 출처만 주기 피해 5"), Enemy->EnemyRewardPayload.PetDamageMap.FindRef(Credit.SourcePetRowName), 5.f);
	TestEqual(TEXT("C06 이전 출처 틱 없음"), Enemy->EnemyRewardPayload.PetDamageMap.FindRef(TEXT("Pet_First")), 0.f);
	TestEqual(TEXT("C06 정확한 단일 틱 HP"), FCombatContractTestAccess::Health(*Enemy), 95.f);

	// C07 · 만료 동률에서 피해가 발생하지 않으며 이전 예약을 재생하지 않음
	Status->ClearAllEffects();
	Spec.DurationSeconds = 0.5f;
	int32 Expirations = 0;
	const FDelegateHandle ExpirationHandle = Status->OnStatusChanged.AddLambda([&](FGameplayTag Tag, int32 Stacks)
	{
		if (Tag == Burning && Stacks == 0)
		{
			++Expirations;
		}
	});
	TestTrue(TEXT("C07 동시 만료 등록"), Status->TryApplyStatus(Spec, Credit, Row.Health));
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Fixture.Tick(0.125f);
	}
	Status->OnStatusChanged.Remove(ExpirationHandle);
	TestEqual(TEXT("C07 만료 콜백 1회"), Expirations, 1);
	TestFalse(TEXT("C07 동시 만료 제거"), Status->HasStatus(Burning));
	TestEqual(TEXT("C07 동시 만료 실피해 없음"), FCombatContractTestAccess::Health(*Enemy), 95.f);

	// C07 · 치명 틱의 UE 통지에서 반환을 요청해도 보상과 정리는 같은 세대에 한 번
	Spec.DurationSeconds = 2.f;
	Spec.PeriodicDamage.Magnitude = 300.f;
	Spec.PeriodicDamage.IntervalSeconds = 0.25f;
	const FCombatTargetRef OldLife = Credit.Target;
	AActor* Owner = Fixture.World->SpawnActor<AActor>();
	UPlayerExperienceComponent* Progression = NewObject<UPlayerExperienceComponent>(Owner);
	Owner->AddInstanceComponent(Progression);
	Progression->RegisterComponent();
	Progression->RegisterEnemyPayload(Enemy);
	TStrongObjectPtr<UCombatContractTestProbe> Probe(NewObject<UCombatContractTestProbe>());
	Enemy->OnTakeAnyDamage.AddDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveAny);
	Probe->OnAny = [&]()
	{
		Fixture.World->GetSubsystem<UObjectPoolSubsystem>()->ReturnPoolActor(Enemy);
		TestTrue(TEXT("C07 틱 통지 중 확정 사망"), Enemy->WasGenerationKilled(OldLife.ActivationGeneration));
		TestFalse(TEXT("C07 틱 통지 중 숨김 반환 금지"), Enemy->IsHidden());
	};
	TestTrue(TEXT("C07 풀 반환을 일으킬 틱 등록"), Status->TryApplyStatus(Spec, Credit, Row.Health));
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Fixture.Tick(0.125f);
	}
	TestEqual(TEXT("C07 DoT 피해 UE 통지 단일"), Probe->AnyCount, 1);
	TestEqual(TEXT("C07 기존 Pet 보상 Gold"), Progression->GetCurrentGold(), 20);
	TestEqual(TEXT("C07 기존 Pet 보상 XP"), Progression->GetCurrentEXP(), 10.f);
	TestTrue(TEXT("C07 DoT 이후 반환"), Enemy->IsHidden());
	TestFalse(TEXT("C07 반환 후 타이머 대상 없음"), Status->HasStatus(Burning));
	Enemy->OnTakeAnyDamage.RemoveDynamic(Probe.Get(), &UCombatContractTestProbe::ReceiveAny);
	IPoolable::Execute_ActivateActor(Enemy);
	TestNotNull(TEXT("C07 새 세대 준비"), PrepareEnemy(Enemy, Row));
	TestFalse(TEXT("C07 이전 세대 참조 무효"), OldLife.IsCurrent());
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Fixture.Tick(0.125f);
	}
	TestEqual(TEXT("C07 새 세대의 HP 무변경"), FCombatContractTestAccess::Health(*Enemy), 100.f);
	TestEqual(TEXT("C07 재지급 없음"), Progression->GetCurrentGold(), 20);
	TestFalse(TEXT("C07 새 세대에 잔여 주기 없음"), Status->GetActiveStatusTiming(Burning, Expires, RefreshTick));

	FCombatAttackSpec Terminal = MakeSpec(10.f);
	Terminal.DamageContext.Origin = ECombatAttackOrigin::DamageOverTime;
	Terminal.DamageContext.SourcePetRowName = Credit.SourcePetRowName;
	Terminal.DamageContext.SourcePetInstanceId = Credit.SourcePetInstanceId;
	TStrongObjectPtr<UWeaponDamageModifierEffectDataAsset> Modifier(NewObject<UWeaponDamageModifierEffectDataAsset>());
	Modifier->DamageMultiplier = 10.f;
	FWeaponEffectBinding& Binding = Terminal.BeforeDamageEffects.AddDefaulted_GetRef();
	Binding.Trigger = EWeaponEffectTrigger::BeforeDamage;
	Binding.EffectDefinition = Modifier.Get();
	Binding.Chance = 1.f;
	FRootAttackRuntimeState State(Terminal.CascadeId, 17, FCombatCascadeLimits{});
	TestEqual(TEXT("C07 의도치 않은 DoT 효과 재진입 차단"), Submit(Enemy, Terminal, &State).AppliedDamage, 5.f);
	return FinishTest(*this, Fixture, PeriodicId, Attempt);
}

#endif
