/**
 * @file PetStatusEffectTests.cpp
 * @brief 공용 상태이상 데이터, 주기 피해, 이동 보정과 풀 수명 계약을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/LegacyFireWeaponFixture.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Weapon/FireWeapon.h"
#include "Misc/ScopeExit.h"
#include "Subsystem/ItemPoolSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetStatusEffectTest, "BornToEndure.Pet.StatusEffects",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetStatusEffectTest::RunTest(const FString& Parameters)
{
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> LegacyFireWeapon;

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
	FCombatStatusEffectSpec& Spec = Definition->EffectSpec;
	Spec.StatusTag = Plague;
	Spec.DurationSeconds = 30.f;
	Spec.PeriodicDamage.bEnabled = true;
	Spec.PeriodicDamage.Mode = ECombatPeriodicDamageMode::FractionOfMaxHealth;
	Spec.PeriodicDamage.Magnitude = 0.01f;
	Spec.PeriodicDamage.MaxExecutions = 30;
	Spec.MoveSpeed.bEnabled = true;
	Spec.MoveSpeed.Mode = ECombatMoveSpeedReductionMode::Fraction;
	Spec.MoveSpeed.Reduction = 0.1f;
	TestTrue(TEXT("공용 역병 정의 유효"), Definition->IsEffectSpecValid());

	UPetWeaponItemDataAsset* WeaponData = NewObject<UPetWeaponItemDataAsset>(GameInstance);
	WeaponData->AttackElement = Normal;
	FWeaponStatusApplication& Slot = WeaponData->OnDamageStatusEffects.AddDefaulted_GetRef();
	Slot.Effect = Definition;
	Slot.Chance = 1.f;
	UPetWeaponItemDataAsset* DisabledWeaponData = DuplicateObject<UPetWeaponItemDataAsset>(WeaponData, GameInstance);
	DisabledWeaponData->OnDamageStatusEffects[0].Chance = 0.f;
	AFireWeapon* GuaranteedWeapon = World->SpawnActor<AFireWeapon>();
	AFireWeapon* DisabledWeapon = World->SpawnActor<AFireWeapon>();
	if (!TestNotNull(TEXT("적용 무기"), GuaranteedWeapon) || !TestNotNull(TEXT("미적용 무기"), DisabledWeapon))
	{
		return false;
	}
	GuaranteedWeapon->InitializeWeapon(*WeaponData);
	DisabledWeapon->InitializeWeapon(*DisabledWeaponData);
	if (!TestEqual(TEXT("적용 무기 효과 설정"), GuaranteedWeapon->GetOnDamageStatusEffects().Num(), 1)
		|| !TestEqual(TEXT("미적용 무기 효과 설정"), DisabledWeapon->GetOnDamageStatusEffects().Num(), 1))
	{
		return false;
	}
	const FCombatStatusApplication Guaranteed = GuaranteedWeapon->GetOnDamageStatusEffects()[0];
	const FCombatStatusApplication Disabled = DisabledWeapon->GetOnDamageStatusEffects()[0];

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
	const auto Hit = [Normal](AActor* Target, const FCombatStatusApplication& Application, float Amount, FName Source)
	{
		FCombatDamageContext Context;
		Context.AttackId = FGuid::NewGuid();
		Context.SourcePetRowName = Source;
		Context.SourcePetInstanceId = Source.IsNone() ? FGuid() : FGuid::NewGuid();
		Context.Target = FCombatTargetRef::Capture(Target);
		Context.Element = Normal;
		Context.StatusEffects.Add(Application);
		return Target->TakeDamage(Amount, FCombatDamageEvent(Context), nullptr, nullptr);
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
	Hit(Enemy, Disabled, 1.f, NAME_None);
	TestFalse(TEXT("0% 확률 부착 없음"), Status->HasStatus(Plague));
	Hit(Enemy, Guaranteed, 1.f, SourceRow);
	TestTrue(TEXT("역병 부착"), Status->HasStatus(Plague));
	TestEqual(TEXT("역병 10% 둔화"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 270.f);
	TickWorld(242);
	ExpectDamage(TEXT("만료와 동시에 피해 없음: 1 + 29 × 10"), 291.f);
	TestFalse(TEXT("30초 후 역병 만료"), Status->HasStatus(Plague));
	TestEqual(TEXT("만료 후 속도 복원"), Enemy->GetCharacterMovement()->MaxWalkSpeed, 300.f);

	TestTrue(TEXT("즉시 피해 검증 준비"), PrepareEnemy());
	FCombatStatusApplication Immediate = Guaranteed;
	Immediate.EffectSpec.PeriodicDamage.bExecuteOnApply = true;
	Hit(Enemy, Immediate, 1.f, SourceRow);
	TickWorld(242);
	ExpectDamage(TEXT("즉시 피해 포함 30회: 1 + 30 × 10"), 301.f);

	// 고정 수치와 스택 충돌, 프레임 지연 시 따라잡기 제한
	TestTrue(TEXT("고정 수치 검증 준비"), PrepareEnemy());
	FCombatStatusApplication Fixed = Guaranteed;
	Fixed.EffectSpec.DurationSeconds = 2.f;
	Fixed.EffectSpec.MaxStacks = 2;
	Fixed.EffectSpec.StackPolicy = ECombatStatusStackPolicy::AddUpToCap;
	Fixed.EffectSpec.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
	Fixed.EffectSpec.PeriodicDamage.Magnitude = 4.f;
	Fixed.EffectSpec.PeriodicDamage.IntervalSeconds = 0.015625f;
	Fixed.EffectSpec.MoveSpeed.Mode = ECombatMoveSpeedReductionMode::Fixed;
	Fixed.EffectSpec.MoveSpeed.Reduction = 50.f;
	Hit(Enemy, Fixed, 1.f, SourceRow);
	Hit(Enemy, Fixed, 1.f, SourceRow);
	FCombatStatusApplication Conflict = Fixed;
	Conflict.EffectSpec.MoveSpeed.Reduction = 70.f;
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
	FCombatStatusApplication Wet;
	Wet.EffectSpec.StatusTag = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status.Wet"));
	Wet.EffectSpec.DurationSeconds = 0.5f;
	Wet.EffectSpec.StackPolicy = ECombatStatusStackPolicy::Refresh;
	Hit(Enemy, Wet, 1.f, SourceRow);
	TickWorld(2);
	Hit(Enemy, Wet, 1.f, SourceRow);
	TickWorld(2);
	TestTrue(TEXT("Wet 갱신 후 최초 만료 시점에도 유지"), Status->HasStatus(Wet.EffectSpec.StatusTag));
	TickWorld(4);
	TestFalse(TEXT("갱신한 Wet도 만료"), Status->HasStatus(Wet.EffectSpec.StatusTag));
	ExpectDamage(TEXT("표식에 의한 추가 피해 없음"), 2.f);

	// 다수 대상의 동시 예약과 분산 예약에서 프레임당 DoT 횟수 비교
	constexpr int32 NumTargets = 8;
	const auto CountPeakDamage = [&](bool bStaggered)
	{
		TArray<ABaseEnemyCharacter*, TInlineAllocator<NumTargets>> Targets;
		FCombatStatusApplication Timed = Guaranteed;
		Timed.EffectSpec.PeriodicDamage.Mode = ECombatPeriodicDamageMode::Fixed;
		Timed.EffectSpec.PeriodicDamage.Magnitude = 1.f;
		Timed.EffectSpec.PeriodicDamage.MaxExecutions = 1;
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
	LegacyFireWeapon = InstallLegacyFireWeaponFixture(*TestWeaponTable);
	if (!TestNotNull(TEXT("동기 장착용 Fire DA 사본"), LegacyFireWeapon.Get()))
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
	Hit(Pet, Guaranteed, 20.f, NAME_None);
	TestTrue(TEXT("Pet 피격 상태 부착"), PetStatus->HasStatus(Plague));
	TestTrue(TEXT("Pet 스탯 둔화"), FMath::IsNearlyEqual(PetStats->GetFinalStat(EPetStatType::MoveSpeed), BaseSpeed * 0.9f));
	Hit(Pet, Guaranteed, 1000000.f, NAME_None);
	TestFalse(TEXT("Pet Downed"), Pet->IsPetAlive());
	TestFalse(TEXT("Downed 역병 제거"), PetStatus->HasStatus(Plague));
	TestEqual(TEXT("Downed 상태 Source만 제거"), PetStats->GetFinalStat(EPetStatType::MoveSpeed), BaseSpeed);
	TestEqual(TEXT("Downed 이동 속도 보정 제거"), Pet->GetCharacterMovement()->MaxWalkSpeed, BaseSpeed);
	Pet->Destroy();
	TestFalse(TEXT("EndPlay 후 상태 없음"), PetStatus->HasStatus(Plague));
	return true;
}

#endif
