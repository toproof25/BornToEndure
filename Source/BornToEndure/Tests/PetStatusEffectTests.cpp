/**
 * @file PetStatusEffectTests.cpp
 * @brief 공용 상태이상 데이터, 주기 피해, 이동 보정과 풀 수명 계약을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/WeaponEquipTestFixture.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/ScopeExit.h"
#include "Subsystem/ItemPoolSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetStatusEffectTest, "BornToEndure.Pet.StatusEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetStatusEffectTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> FireWeaponFixture;

	// 실제 타이머와 월드 시간이 함께 진행되는 격리 월드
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
	if (!TestTrue(TEXT("격리 게임 모드"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();

	uint64 TestFrame = GFrameCounter;
	const auto TickWorld = [World, &TestFrame](int32 Frames, float DeltaTime = 0.125f)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, ++TestFrame);
			World->Tick(LEVELTICK_All, DeltaTime);
		}
	};

	const FGameplayTag Plague = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Plague"));
	const FGameplayTag Normal = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	const FName SourceRow(TEXT("Pet_P05"));
	UCombatStatusEffectDataAsset* Definition = NewObject<UCombatStatusEffectDataAsset>(GameInstance);
	FCombatStatusEffectSpec& Guaranteed = Definition->EffectSpec;
	Guaranteed.StatusTag = Plague;
	Guaranteed.DurationSeconds = 30.f;
	Guaranteed.PeriodicDamage.bEnabled = true;
	Guaranteed.PeriodicDamage.Mode = ECombatPeriodicDamageMode::FractionOfMaxHealth;
	Guaranteed.PeriodicDamage.Magnitude = 0.01f;
	Guaranteed.PeriodicDamage.MaxExecutions = 30;
	Guaranteed.MoveSpeed.bEnabled = true;
	Guaranteed.MoveSpeed.Mode = ECombatMoveSpeedReductionMode::Fraction;
	Guaranteed.MoveSpeed.Reduction = 0.1f;
	TestTrue(TEXT("공용 역병 정의 유효"), Definition->IsEffectSpecValid());

	const TStrongObjectPtr<UCombatStatusEffectDataAsset> HitDefinition(NewObject<UCombatStatusEffectDataAsset>(GameInstance));
	const TStrongObjectPtr<UStatusWeaponEffectDataAsset> HitEffect(NewObject<UStatusWeaponEffectDataAsset>(GameInstance));
	HitEffect->StatusDefinition = HitDefinition.Get();

	ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>();
	UCombatStatusEffectComponent* Status = Enemy->FindComponentByClass<UCombatStatusEffectComponent>();
	if (!TestNotNull(TEXT("적 상태 컴포넌트"), Status))
	{
		return false;
	}
	FEnemyDataRow Row {};
	Row.Health = 1000.f;
	Row.MovementSpeed = 300.f;
	Row.RewardGold = 20;
	const auto PrepareEnemy = [Enemy, &Row]()
	{
		IPoolable::Execute_DeactivateActor(Enemy);
		IPoolable::Execute_ActivateActor(Enemy);
		return Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady();
	};
	const auto Hit = [Normal, &HitDefinition, &HitEffect](ABaseEnemyCharacter* Target,
		const FCombatStatusEffectSpec& EffectSpec, float Amount, FName Source, float Chance = 1.f)
	{
		// 실제 적중 경로에서 피해 확정 후 상태이상 발동 평가
		HitDefinition->EffectSpec = EffectSpec;
		FCombatAttackSpec Attack;
		Attack.DamageBeforeTargetModifiers = Amount;
		Attack.RootAttackId = FGuid::NewGuid();
		Attack.AttackInstanceId = Attack.RootAttackId;
		Attack.ProcAttackScopeId = Attack.RootAttackId;
		Attack.CascadeId = Attack.RootAttackId;
		Attack.EffectOwnerId = FSoftObjectPath(HitEffect.Get());
		Attack.DamageContext.Element = Normal;
		Attack.DamageContext.SourcePetRowName = Source;
		Attack.DamageContext.SourcePetInstanceId = Source.IsNone() ? FGuid() : FGuid::NewGuid();

		FWeaponEffectBinding& Binding = Attack.OnHitEffects.AddDefaulted_GetRef();
		Binding.EffectId = TEXT("StatusEffectTest");
		Binding.BindingId = Binding.EffectId;
		Binding.Chance = Chance;
		Binding.EffectDefinition = HitEffect.Get();

		FCombatHitRequest Request;
		Request.Target = FCombatTargetRef::Capture(Target);
		Request.AttackId = FGuid::NewGuid();
		FRootAttackRuntimeState Runtime(Attack.CascadeId, 42, FCombatCascadeLimits());
		return FCombatHitResolver::ResolveHit(Request, Attack, &Runtime).AppliedDamage;
	};
	const auto ExpectDamage = [this, Enemy, SourceRow](const TCHAR* Label, float Expected)
	{
		TestTrue(Label, FMath::IsNearlyEqual(Enemy->EnemyRewardPayload.PetDamageMap.FindRef(SourceRow), Expected, 0.001f));
	};

	// 공용 정의, 0% 확률, 만료와 주기 피해 경계
	if (!TestTrue(TEXT("적 준비"), PrepareEnemy()))
	{
		return false;
	}
	Hit(Enemy, Guaranteed, 1.f, NAME_None, 0.f);
	TestFalse(TEXT("0% 확률 부착 없음"), Status->HasStatus(Plague));
	Hit(Enemy, Guaranteed, 1.f, SourceRow);
	TestTrue(TEXT("역병 부착"), Status->HasStatus(Plague));
	TestEqual(TEXT("역병 10% 둔화"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 270.f);
	TickWorld(242);
	ExpectDamage(TEXT("만료와 동시에 피해 없음: 1 + 29 × 10"), 291.f);
	TestFalse(TEXT("30초 후 역병 만료"), Status->HasStatus(Plague));
	TestEqual(TEXT("만료 후 속도 복원"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);

	TestTrue(TEXT("즉시 피해 검증 준비"), PrepareEnemy());
	FCombatStatusEffectSpec Immediate = Guaranteed;
	Immediate.PeriodicDamage.bExecuteOnApply = true;
	Hit(Enemy, Immediate, 1.f, SourceRow);
	TickWorld(242);
	ExpectDamage(TEXT("즉시 피해 포함 30회: 1 + 30 × 10"), 301.f);

	// 고정 수치와 스택 충돌, 프레임 지연 시 따라잡기 제한
	TestTrue(TEXT("고정 수치 검증 준비"), PrepareEnemy());
	FCombatStatusEffectSpec Fixed = Guaranteed;
	Fixed.DurationSeconds = 2.f;
	Fixed.MaxStacks = 2;
	Fixed.StackPolicy = ECombatStatusStackPolicy::AddUpToCap;
	Fixed.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
	Fixed.PeriodicDamage.Magnitude = 4.f;
	Fixed.PeriodicDamage.IntervalSeconds = 0.015625f;
	Fixed.MoveSpeed.Mode = ECombatMoveSpeedReductionMode::Fixed;
	Fixed.MoveSpeed.Reduction = 50.f;
	Hit(Enemy, Fixed, 1.f, SourceRow);
	Hit(Enemy, Fixed, 1.f, SourceRow);
	FCombatStatusEffectSpec Conflict = Fixed;
	Conflict.MoveSpeed.Reduction = 70.f;
	Hit(Enemy, Conflict, 1.f, SourceRow);
	TestEqual(TEXT("고정 둔화 2스택 및 정의 충돌 거부"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 200.f);
	TickWorld(2);
	ExpectDamage(TEXT("여러 주기가 지연되어도 해당 효과는 1회"), 11.f);

	// 면역 및 치명타격에 대한 상태 부착 차단
	FEnemyElementResistanceEntry Resistance {};
	Resistance.ElementTag = Normal;
	Resistance.ResistanceValue = 1.f;
	Row.ElementResistances.Add(Resistance);
	TestTrue(TEXT("면역 적 준비"), PrepareEnemy());
	TestEqual(TEXT("100% 저항 피해 없음"), Hit(Enemy, Guaranteed, 50.f, SourceRow), 0.f);
	TestFalse(TEXT("0 피해 상태 부착 없음"), Status->HasStatus(Plague));
	Row.ElementResistances.Reset();
	TestTrue(TEXT("치명타격 검증 준비"), PrepareEnemy());
	Hit(Enemy, Guaranteed, 1000.f, SourceRow);
	TestFalse(TEXT("치명타격 후 부착 없음"), Status->HasStatus(Plague));

	// DoT 처치와 같은 Actor의 다음 활성 세대
	TestTrue(TEXT("DoT 처치 준비"), PrepareEnemy());
	AActor* RewardOwner = World->SpawnActor<AActor>();
	UPlayerExperienceComponent* Reward = NewObject<UPlayerExperienceComponent>(RewardOwner);
	Reward->RegisterEnemyPayload(Enemy);
	Hit(Enemy, Guaranteed, 999.f, SourceRow);
	TickWorld(10);
	TestEqual(TEXT("원래 Pet의 DoT 보상 1회"), Reward->GetCurrentGold(), 20);
	TestFalse(TEXT("죽은 적 역병 정리"), Status->HasStatus(Plague));
	TestTrue(TEXT("동일 Actor 다음 세대 준비"), PrepareEnemy());
	TickWorld(16);
	TestFalse(TEXT("다음 세대 역병 없음"), Status->HasStatus(Plague));
	TestEqual(TEXT("다음 세대 속도 복원"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);
	ExpectDamage(TEXT("다음 세대 피해 없음"), 0.f);
	TestEqual(TEXT("정리 후 추가 보상 없음"), Reward->GetCurrentGold(), 20);

	// 표식 갱신과 비주기 효과의 만료
	TestTrue(TEXT("표식 검증 준비"), PrepareEnemy());
	FCombatStatusEffectSpec Wet;
	Wet.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
	Wet.DurationSeconds = 0.5f;
	Wet.StackPolicy = ECombatStatusStackPolicy::Refresh;
	Hit(Enemy, Wet, 1.f, SourceRow);
	TickWorld(2);
	Hit(Enemy, Wet, 1.f, SourceRow);
	TickWorld(2);
	TestTrue(TEXT("Wet 갱신 후 최초 만료 시점에도 유지"), Status->HasStatus(Wet.StatusTag));
	TickWorld(4);
	TestFalse(TEXT("갱신한 Wet도 만료"), Status->HasStatus(Wet.StatusTag));
	ExpectDamage(TEXT("표식에 의한 추가 피해 없음"), 2.f);

	// 배열 항목의 독립 주기, 스탯 합성과 갱신 후 만료
	TestTrue(TEXT("복합 상태 검증 준비"), PrepareEnemy());
	FCombatStatusEffectSpec Combined = Guaranteed;
	Combined.DurationSeconds = 1.f;
	Combined.StackPolicy = ECombatStatusStackPolicy::Refresh;
	FCombatPeriodicDamageEntry FastDamage;
	FastDamage.Damage.bEnabled = true;
	FastDamage.Damage.Magnitude = 2.f;
	FastDamage.Damage.IntervalSeconds = 0.25f;
	FastDamage.Damage.MaxExecutions = 2;
	Combined.Effects.Add(FInstancedStruct::Make(FastDamage));
	FCombatPeriodicDamageEntry SlowDamage;
	SlowDamage.Damage.bEnabled = true;
	SlowDamage.Damage.Mode = ECombatPeriodicDamageMode::FractionOfMaxHealth;
	SlowDamage.Damage.Magnitude = 0.01f;
	SlowDamage.Damage.IntervalSeconds = 0.5f;
	Combined.Effects.Add(FInstancedStruct::Make(SlowDamage));

	FCombatStatModifierEntry FlatSpeed;
	FlatSpeed.Magnitude = 50.f;
	Combined.Effects.Add(FInstancedStruct::Make(FlatSpeed));
	FCombatStatModifierEntry FractionSpeed;
	FractionSpeed.Mode = ECombatStatModifierMode::Fraction;
	FractionSpeed.Magnitude = -0.2f;
	Combined.Effects.Add(FInstancedStruct::Make(FractionSpeed));
	FCombatStatModifierEntry AttackPower;
	AttackPower.Stat = ECombatStatusStat::AttackPower;
	AttackPower.Magnitude = -3.f;
	Combined.Effects.Add(FInstancedStruct::Make(AttackPower));

	Hit(Enemy, Combined, 1.f, SourceRow);
	TestTrue(TEXT("고정 증가 후 비율 감소 적용"), FMath::IsNearlyEqual(Enemy->GetCharacterMovement()->MaxWalkSpeed, 280.f));
	float FlatDelta = 0.f;
	float Multiplier = 0.f;
	TestTrue(TEXT("공격력 보정 항목 확인"), Status->GetStatAdjustment(ECombatStatusStat::AttackPower, FlatDelta, Multiplier));
	TestEqual(TEXT("공격력 고정 감소 계산"), FlatDelta, -3.f);
	TestEqual(TEXT("공격력 비율 보정 없음"), Multiplier, 1.f);
	// 타이머 실행 경계 사이에서 실제 피해와 갱신 전후 예약 시각 확인
	constexpr float CombinedTick = 0.03125f;
	TickWorld(12, CombinedTick);
	ExpectDamage(TEXT("0.375초에 빠른 피해만 1회"), 3.f);
	double ExpiresBefore = 0.0;
	double NextDamageBefore = 0.0;
	TestTrue(TEXT("갱신 전 피해 예약 조회"), Status->GetActiveStatusTiming(Plague, ExpiresBefore, NextDamageBefore));
	Hit(Enemy, Combined, 1.f, SourceRow);
	double ExpiresAfter = 0.0;
	double NextDamageAfter = 0.0;
	TestTrue(TEXT("갱신 후 피해 예약 조회"), Status->GetActiveStatusTiming(Plague, ExpiresAfter, NextDamageAfter));
	TestTrue(TEXT("갱신 시 만료만 연장하고 다음 피해 예약 유지"),
		ExpiresAfter > ExpiresBefore && NextDamageAfter == NextDamageBefore);
	TickWorld(8, CombinedTick);
	ExpectDamage(TEXT("갱신 후 기존 0.5초 예약의 두 항목 처리"), 16.f);
	TickWorld(16, CombinedTick);
	ExpectDamage(TEXT("빠른 항목 실행 상한 유지, 느린 항목 2회"), 26.f);
	TickWorld(12, CombinedTick);
	TestFalse(TEXT("공통 만료 후 복합 상태 없음"), Status->HasStatus(Plague));
	TestEqual(TEXT("복합 상태 만료 후 이동속도 복원"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);

	// 무효 배열의 부분 적용 방지와 풀 재사용 검증
	FCombatDamageContext ApplyContext;
	ApplyContext.Target = FCombatTargetRef::Capture(Enemy);
	ApplyContext.AttackId = FGuid::NewGuid();
	FCombatStatusEffectSpec Invalid = Combined;
	Invalid.Effects.AddDefaulted();
	TestFalse(TEXT("잘못된 배열 항목으로 상태 적용 거부"), Enemy->TryApplyStatusEffects(Invalid, ApplyContext));
	TestFalse(TEXT("잘못된 정의의 효과가 부분 적용되지 않음"), Status->HasStatus(Plague));
	TestEqual(TEXT("실패 후 속도 유지"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);
	Hit(Enemy, Combined, 1.f, SourceRow);
	TestTrue(TEXT("복합 상태 도중 풀 재사용"), PrepareEnemy());
	TickWorld(10);
	TestFalse(TEXT("풀 재사용 후 복합 상태 없음"), Status->HasStatus(Plague));
	TestEqual(TEXT("풀 재사용 후 이동속도 복원"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);
	ExpectDamage(TEXT("풀 재사용 후 이전 세대 피해 없음"), 0.f);

	// 다수 대상의 동시 예약과 분산 예약에서 프레임당 DoT 횟수 비교
	constexpr int32 NumTargets = 8;
	const auto CountPeakDamage = [&](bool bStaggered)
	{
		TArray<ABaseEnemyCharacter*, TInlineAllocator<NumTargets>> Targets;
		FCombatStatusEffectSpec Timed = Guaranteed;
		Timed.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
		Timed.PeriodicDamage.Magnitude = 1.f;
		Timed.PeriodicDamage.MaxExecutions = 1;
		for (int32 Index = 0; Index < NumTargets; ++Index)
		{
			ABaseEnemyCharacter* Target = World->SpawnActor<ABaseEnemyCharacter>(
				FVector(Index * 500.f, 5000.f, 100.f), FRotator::ZeroRotator);
			if (!Target || !Target->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Target->MarkEnemyCombatReady())
			{
				AddError(TEXT("동시 효과 대상 준비 실패"));
				break;
			}
			Targets.Add(Target);
		}
		int32 Peak = 0;
		int32 Previous = 0;
		for (int32 Frame = 0; Frame < 24; ++Frame)
		{
			for (int32 Index = 0; Index < Targets.Num(); ++Index)
			{
				if (Frame == (bStaggered ? Index : 0))
				{
					// 이 프레임에 추가한 최초 타격은 DoT 증가분에서 제외
					Previous += FMath::RoundToInt(Hit(Targets[Index], Timed, 1.f, SourceRow));
				}
			}
			TickWorld(1);
			int32 Current = 0;
			for (const ABaseEnemyCharacter* Target : Targets)
			{
				Current += FMath::RoundToInt(Target->EnemyRewardPayload.PetDamageMap.FindRef(SourceRow));
			}
			Peak = FMath::Max(Peak, Current - Previous);
			Previous = Current;
		}
		for (ABaseEnemyCharacter* Target : Targets)
		{
			Target->Destroy();
		}
		TestEqual(TEXT("모든 대상에서 주기 피해 한 번"), Previous - Targets.Num(), NumTargets);
		return Peak;
	};
	TestEqual(TEXT("동시 예약 최대 프레임 피해 횟수"), CountPeakDamage(false), NumTargets);
	TestEqual(TEXT("분산 예약 최대 프레임 피해 횟수"), CountPeakDamage(true), 1);


	// Pet의 상태 Source 정리 및 Downed 이후 기존 소유 상태 유지
	UDataTable* Weapons = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	UPetBaseDataAsset* PetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_02.DA_Pet_Test_02"));
	if (!TestNotNull(TEXT("Pet 무기 DT"), Weapons) || !TestNotNull(TEXT("Pet 정의"), PetData))
	{
		return false;
	}
	UDataTable* TestWeaponTable = DuplicateObject<UDataTable>(Weapons, GameInstance);
	FireWeaponFixture = InstallEffectlessWeaponFixture(*TestWeaponTable, TEXT("Weapon_Fire_01"));
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), FireWeaponFixture.Get()))
	{
		return false;
	}
	GameInstance->GetSubsystem<UItemPoolSubsystem>()->InitializeItemPoolSubsystem(TestWeaponTable, 1);
	APetCompanionCharacter* Pet = World->SpawnActor<APetCompanionCharacter>();
	APawn* PetOwner = World->SpawnActor<APawn>();
	if (!TestNotNull(TEXT("Pet 오너"), PetOwner)
		|| !TestTrue(TEXT("Pet 초기화"), Pet->TryInitializePet(TEXT("Pet_02"), PetData, PetOwner, FGuid::NewGuid())))
	{
		return false;
	}
	UCombatStatusEffectComponent* PetStatus = Pet->FindComponentByClass<UCombatStatusEffectComponent>();
	UPetStatComponent* PetStats = Pet->FindComponentByClass<UPetStatComponent>();
	const float BaseSpeed = PetStats->GetFinalStat(EPetStatType::MoveSpeed);
	// Pet의 둔화와 상태 정리를 격리된 상태 주입으로 검증
	FCombatDamageContext PetContext;
	PetContext.AttackId = FGuid::NewGuid();
	PetContext.Target = FCombatTargetRef::Capture(Pet);
	PetContext.Element = Normal;
	TestTrue(TEXT("Pet 피격 피해 적용"), Pet->TakeDamage(20.f, FCombatDamageEvent(PetContext), nullptr, nullptr) > 0.f);
	TestTrue(TEXT("Pet 역병 부착"), PetStatus->TryApplyStatus(Guaranteed, PetContext, PetStats->GetFinalStat(EPetStatType::MaxHealth)));
	TestTrue(TEXT("Pet 역병 활성"), PetStatus->HasStatus(Plague));
	TestTrue(TEXT("Pet 스탯 둔화"), FMath::IsNearlyEqual(PetStats->GetFinalStat(EPetStatType::MoveSpeed), BaseSpeed * 0.9f));
	PetContext.AttackId = FGuid::NewGuid();
	Pet->TakeDamage(1000000.f, FCombatDamageEvent(PetContext), nullptr, nullptr);
	TestFalse(TEXT("Pet Downed"), Pet->IsPetAlive());
	TestFalse(TEXT("Downed 역병 제거"), PetStatus->HasStatus(Plague));
	TestEqual(TEXT("Downed 상태 Source만 제거"), PetStats->GetFinalStat(EPetStatType::MoveSpeed), BaseSpeed);
	TestEqual(TEXT("Downed 이동 속도 보정 제거"), Pet->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed);
	Pet->Destroy();
	TestFalse(TEXT("EndPlay 후 상태 없음"), PetStatus->HasStatus(Plague));
	return true;
}

#endif
