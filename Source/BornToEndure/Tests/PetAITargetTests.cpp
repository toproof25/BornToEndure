/**
 * @file PetAITargetTests.cpp
 * @brief P05 대상 적격성, 실패 백오프, 풀 세대 보호, Stop 발사체 수명 및 배회 실패·우선순위를 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "AI/Pet/PetCommandPolicy.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SphereComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatDamageEvent.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Navigation/PathFollowingComponent.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "TimerManager.h"

namespace
{
	struct FPetP05IsolatedWorld
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		UDataTable* TempWeaponTable = nullptr;
		TStrongObjectPtr<UPetFireWeaponItemDataAsset> TempWeaponFixture;

		bool Initialize(const FName StartWeaponId = TEXT("Weapon_Fire_01"))
		{
			GameInstance = NewObject<UGameInstance>(GEngine);
			if (!GameInstance)
			{
				return false;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone();
			World = GameInstance->GetWorld();
			const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
			if (!World || !World->SetGameMode(URL))
			{
				Shutdown();
				return false;
			}
			World->CreateAISystem();
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();

			if (!StartWeaponId.IsNone())
			{
				UDataTable* SourceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
				UItemPoolSubsystem* Items = GameInstance->GetSubsystem<UItemPoolSubsystem>();
				if (!SourceTable || !Items)
				{
					Shutdown();
					return false;
				}
				TempWeaponTable = DuplicateObject<UDataTable>(SourceTable, GameInstance);
				TempWeaponFixture = InstallEffectlessWeaponFixture(*TempWeaponTable, StartWeaponId);
				if (!TempWeaponTable || !TempWeaponFixture.IsValid())
				{
					Shutdown();
					return false;
				}
				Items->InitializeItemPoolSubsystem(TempWeaponTable, 1);
			}
			return true;
		}

		void Shutdown()
		{
			TempWeaponFixture.Reset();
			TempWeaponTable = nullptr;
			if (World)
			{
				World->EndPlay(EEndPlayReason::EndPlayInEditor);
			}
			if (GameInstance)
			{
				GameInstance->Shutdown();
			}
			if (World && GEngine)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
			}
			if (GameInstance)
			{
				GameInstance->RemoveFromRoot();
			}
			World = nullptr;
			GameInstance = nullptr;
		}

		~FPetP05IsolatedWorld()
		{
			Shutdown();
		}
	};

	ABaseEnemyCharacter* SpawnReadyTestEnemy(UWorld* World, const FVector& Location, float Health = 1000.f)
	{
		if (!World)
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(ABaseEnemyCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
		if (!Enemy)
		{
			return nullptr;
		}
		if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
		{
			Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
		}
		FEnemyDataRow Row{};
		Row.Health = Health;
		Row.MovementSpeed = 0.f;
		Row.RewardExp = 10.f;
		Row.RewardGold = 10;
		if (!Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
		{
			Enemy->Destroy();
			return nullptr;
		}
		return Enemy;
	}

	int32 CountActiveProjectiles(UWorld* World, UClass* ProjectileClass, ABaseProjectile** OutFirstActive = nullptr)
	{
		if (OutFirstActive)
		{
			*OutFirstActive = nullptr;
		}
		UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
		if (!Pool || !ProjectileClass)
		{
			return 0;
		}
		int32 Count = 0;
		if (const TArray<AActor*>* Actors = Pool->GetActorPools().Find(ProjectileClass))
		{
			for (AActor* Actor : *Actors)
			{
				if (IsValid(Actor) && !Actor->IsHidden())
				{
					if (OutFirstActive && !*OutFirstActive)
					{
						*OutFirstActive = Cast<ABaseProjectile>(Actor);
					}
					++Count;
				}
			}
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05TargetEligibilityTest,
	"BornToEndure.PetAI.P05.T05m.TargetEligibility",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05TargetEligibilityTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(NAME_None)))
	{
		return false;
	}

	// 1. 전투 준비된 적은 Eligible
	ABaseEnemyCharacter* Enemy = SpawnReadyTestEnemy(Env.World, FVector(200.f, 0.f, 0.f));
	if (!TestNotNull(TEXT("전투 준비 적 스폰"), Enemy))
	{
		return false;
	}
	const FCombatTargetRef EnemyRef = FCombatTargetRef::Capture(Enemy);
	TestEqual(TEXT("전투 준비 적은 Eligible"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(EnemyRef, Env.World),
		EPetTargetEligibility::Eligible);

	// 2. 일반 피해 가능 액터(장치 후보)는 UnsupportedTarget
	FActorSpawnParameters GenericParams;
	GenericParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* GenericDamageable = Env.World->SpawnActor<AActor>(AActor::StaticClass(), FVector(150.f, 0.f, 0.f), FRotator::ZeroRotator, GenericParams);
	if (!TestNotNull(TEXT("일반 피해 가능 액터 스폰"), GenericDamageable))
	{
		return false;
	}
	GenericDamageable->SetCanBeDamaged(true);
	const FCombatTargetRef GenericRef = FCombatTargetRef::Capture(GenericDamageable);
	TestEqual(TEXT("일반 피해 가능 액터는 UnsupportedTarget"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(GenericRef, Env.World),
		EPetTargetEligibility::UnsupportedTarget);

	// 3. 명시 Attack 정책에서도 일반 액터는 UnsupportedTarget 사유로 거부
	FPetCommandState PolicyState;
	PolicyState.PetId = FGuid::NewGuid();
	PolicyState.LifeGeneration = 1;

	FPetCommand AttackGeneric;
	AttackGeneric.PetId = PolicyState.PetId;
	AttackGeneric.OrderSequence = 1;
	AttackGeneric.Kind = EPetCommandKind::Attack;
	AttackGeneric.Enemy = GenericRef;

	FPetCommandEvent Event;
	Event.Command = AttackGeneric;
	Event.LifeGeneration = 1;
	Event.Signal = EPetCommandSignal::Submit;

	FPetCommandContext Context;
	Context.bOwnedInWorld = true;
	Context.bReady = true;
	Context.bAlive = true;
	Context.Incoming.bTargetCurrent = true;
	Context.Incoming.bSupportedTarget =
		(UPetCombatComponent::EvaluateCombatTargetEligibility(GenericRef, Env.World) != EPetTargetEligibility::UnsupportedTarget);

	const FPetCommandDecision Decision = ReducePetCommand(PolicyState, Event, Context);
	TestEqual(TEXT("명시 Attack 일반 액터 거부 결과 1건"), Decision.Results.Num(), 1);
	if (Decision.Results.Num() == 1)
	{
		TestEqual(TEXT("명시 Attack 일반 액터 Rejected"), Decision.Results[0].Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("명시 Attack 일반 액터 사유 UnsupportedTarget"), Decision.Results[0].Reason, EPetCommandReason::UnsupportedTarget);
	}

	// 4. 피해 금지·비활성 세대·파괴 상태 구분 확인
	Enemy->SetCanBeDamaged(false);
	TestEqual(TEXT("CanBeDamaged=false는 CannotBeDamaged"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(EnemyRef, Env.World),
		EPetTargetEligibility::CannotBeDamaged);
	Enemy->SetCanBeDamaged(true);

	IPoolable::Execute_DeactivateActor(Enemy);
	IPoolable::Execute_ActivateActor(Enemy);
	FEnemyDataRow Row{};
	Row.Health = 500.f;
	Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues());
	Enemy->MarkEnemyCombatReady();
	TestEqual(TEXT("재활성화 후 이전 세대 참조는 StaleGeneration"),
		UPetCombatComponent::EvaluateCombatTargetEligibility(EnemyRef, Env.World),
		EPetTargetEligibility::StaleGeneration);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05FailedTargetBackoffTest,
	"BornToEndure.PetAI.P05.T05d.FailedTargetBackoff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05FailedTargetBackoffTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(NAME_None)))
	{
		return false;
	}

	ABaseEnemyCharacter* EnemyA = SpawnReadyTestEnemy(Env.World, FVector(500.f, 0.f, 0.f));
	ABaseEnemyCharacter* EnemyB = SpawnReadyTestEnemy(Env.World, FVector(600.f, 0.f, 0.f));
	if (!TestNotNull(TEXT("적 A 스폰"), EnemyA) || !TestNotNull(TEXT("적 B 스폰"), EnemyB))
	{
		return false;
	}

	const FCombatTargetRef RefA_Gen1 = FCombatTargetRef::Capture(EnemyA);
	const FCombatTargetRef RefB_Gen1 = FCombatTargetRef::Capture(EnemyB);
	const FVector Anchor = FVector::ZeroVector;
	const float Range = 400.f;
	const FVector LocA = EnemyA->GetActorLocation();
	const FVector LocB = EnemyB->GetActorLocation();

	FPetFailedTargetBackoffTable Table;

	// 1. Unreachable 실패 → 유예 구간 내 억제(반복 요청 0), 대체 적 B는 억제되지 않음
	Table.RecordFailure(RefA_Gen1, EPetAttackPointFailureReason::Unreachable, 10.0, 1.5f, Anchor, Range, LocA);
	TestTrue(TEXT("Unreachable 유예 구간 내 A 억제"), Table.IsSuppressed(RefA_Gen1, 10.5, Anchor, Range, LocA, true));
	TestFalse(TEXT("대체 적 B는 억제되지 않아 선택 가능"), Table.IsSuppressed(RefB_Gen1, 10.5, Anchor, Range, LocB, true));
	TestFalse(TEXT("유예 만료 후 A 재평가 허용"), Table.IsSuppressed(RefA_Gen1, 11.6, Anchor, Range, LocA, true));
	TestFalse(TEXT("유예 중이어도 대상 이동 시 A 재평가 허용"), Table.IsSuppressed(RefA_Gen1, 10.5, Anchor, Range, LocA + FVector(120.f, 0.f, 0.f), true));

	// 2. ProvenOutside → 조건 불변 시 시간이 지나도 억제 유지, Anchor/Range/Target 변화 시 즉시 해제
	Table.RecordFailure(RefA_Gen1, EPetAttackPointFailureReason::ProvenOutside, 20.0, 1.5f, Anchor, Range, LocA);
	TestTrue(TEXT("ProvenOutside 조건 불변 시 장기 억제"), Table.IsSuppressed(RefA_Gen1, 100.0, Anchor, Range, LocA, true));
	TestFalse(TEXT("ProvenOutside Anchor 변경 시 재평가 허용"), Table.IsSuppressed(RefA_Gen1, 20.1, Anchor + FVector(100.f, 0.f, 0.f), Range, LocA, true));
	TestFalse(TEXT("ProvenOutside AttackRange 변경 시 재평가 허용"), Table.IsSuppressed(RefA_Gen1, 20.1, Anchor, Range + 100.f, LocA, true));

	// 3. NavUnavailable → Nav 가용 복구 또는 백오프 만료 시 재평가
	Table.RecordFailure(RefB_Gen1, EPetAttackPointFailureReason::NavUnavailable, 30.0, 2.0f, Anchor, Range, LocB);
	TestTrue(TEXT("NavUnavailable Nav 미가용 동안 억제"), Table.IsSuppressed(RefB_Gen1, 30.5, Anchor, Range, LocB, false));
	TestFalse(TEXT("NavUnavailable Nav 복구 시 즉시 재평가"), Table.IsSuppressed(RefB_Gen1, 30.5, Anchor, Range, LocB, true));
	TestFalse(TEXT("NavUnavailable 백오프 만료 시 재평가"), Table.IsSuppressed(RefB_Gen1, 32.5, Anchor, Range, LocB, false));

	// 4. 풀 재활성화로 세대 변경 시 기존 실패 항목 즉시 무시
	IPoolable::Execute_DeactivateActor(EnemyA);
	IPoolable::Execute_ActivateActor(EnemyA);
	FEnemyDataRow Row{};
	Row.Health = 500.f;
	EnemyA->TryInitializeEnemy(Row, FWaveDifficultyValues());
	EnemyA->MarkEnemyCombatReady();
	const FCombatTargetRef RefA_Gen2 = FCombatTargetRef::Capture(EnemyA);
	TestTrue(TEXT("재활성화 세대 증가"), RefA_Gen2.ActivationGeneration != RefA_Gen1.ActivationGeneration);
	TestFalse(TEXT("새 세대 A는 이전 세대 ProvenOutside에 억제되지 않음"), Table.IsSuppressed(RefA_Gen2, 20.1, Anchor, Range, LocA, true));

	// 5. TargetLost 기록 시 기존 항목 즉시 삭제
	Table.RecordFailure(RefA_Gen2, EPetAttackPointFailureReason::SearchExhausted, 40.0, 5.0f, Anchor, Range, LocA);
	TestTrue(TEXT("SearchExhausted 억제 확인"), Table.IsSuppressed(RefA_Gen2, 41.0, Anchor, Range, LocA, true));
	Table.RecordFailure(RefA_Gen2, EPetAttackPointFailureReason::TargetLost, 41.0, 5.0f, Anchor, Range, LocA);
	TestFalse(TEXT("TargetLost 기록 후 즉시 해제"), Table.IsSuppressed(RefA_Gen2, 41.0, Anchor, Range, LocA, true));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05PoolReuseGenerationTest,
	"BornToEndure.PetAI.P05.T05c.PoolReuseGeneration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05PoolReuseGenerationTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(TEXT("Weapon_Fire_01"))))
	{
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot"));
	if (!TestNotNull(TEXT("Pet BP 클래스 로드"), PetClass) || !TestNotNull(TEXT("Pilot DA 로드"), SourceDA))
	{
		return false;
	}

	UPetBaseDataAsset* TestDA = DuplicateObject<UPetBaseDataAsset>(SourceDA, GetTransientPackage());
	TestDA->StartWeaponID = TEXT("Weapon_Fire_01");
	TestDA->BaseStats.BaseValues.Add(EPetStatType::AttackRange, 600.f);
	TestDA->BaseStats.BaseValues.Add(EPetStatType::AttackSpeed, 1.f);

	APawn* OwnerPawn = Env.World->SpawnActor<APawn>(APawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	APetCompanionCharacter* Pet = Env.World->SpawnActor<APetCompanionCharacter>(PetClass, FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Owner 스폰"), OwnerPawn) || !TestNotNull(TEXT("Pet 스폰"), Pet))
	{
		return false;
	}
	TestTrue(TEXT("Pet 초기화"), Pet->TryInitializePet(TEXT("Pet_P05c"), TestDA, OwnerPawn, FGuid::NewGuid()));
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	if (!TestNotNull(TEXT("PetCombatComponent 확인"), Combat))
	{
		return false;
	}

	ABaseEnemyCharacter* Enemy = SpawnReadyTestEnemy(Env.World, FVector(250.f, 0.f, 0.f), 1000.f);
	if (!TestNotNull(TEXT("적 A 스폰"), Enemy))
	{
		return false;
	}
	const FCombatTargetRef Gen1Ref = FCombatTargetRef::Capture(Enemy);

	// 1. StateTree Pet에서는 외부 SetAttackTarget 직접 호출이 발사 권한을 부여하지 않음
	Combat->SetAttackTarget(Enemy);
	TestFalse(TEXT("StateTree Pet 외부 SetAttackTarget 권한 거부"), Combat->HasNormalAttackAuthority());

	// 2. Gen 1 정상 권한 부여
	TestTrue(TEXT("Gen 1 발사 권한 부여"), Combat->GrantNormalAttackAuthority(Gen1Ref, 101));
	TestEqual(TEXT("Gen 1 현재 대상 일치"), Combat->GetCurrentTarget(), static_cast<AActor*>(Enemy));

	// 3. 동일 Actor를 비활성화 → 재활성화(Gen 2)
	IPoolable::Execute_DeactivateActor(Enemy);
	IPoolable::Execute_ActivateActor(Enemy);
	FEnemyDataRow Row{};
	Row.Health = 1000.f;
	TestTrue(TEXT("Gen 2 재초기화"), Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()));
	TestTrue(TEXT("Gen 2 전투 준비"), Enemy->MarkEnemyCombatReady());
	const FCombatTargetRef Gen2Ref = FCombatTargetRef::Capture(Enemy);
	TestTrue(TEXT("세대 증가 확인"), Gen2Ref.ActivationGeneration != Gen1Ref.ActivationGeneration);

	// 4. Gen 1 고정 참조는 재활성화 후 무효 → GetCurrentTarget null, StartAttack/OnAttack/OnStatChanged/무기 교체 모두 발사 0
	TestNull(TEXT("세대 변경 후 GetCurrentTarget은 nullptr"), Combat->GetCurrentTarget());
	TestFalse(TEXT("이전 세대 IsValidAttackTargetRef 거짓"), Combat->IsValidAttackTargetRef(Gen1Ref));

	UClass* BulletClass = Env.TempWeaponFixture->ProjectileClass.Get();
	Combat->StopAttack();
	Combat->StartAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	Combat->OnStatChanged(EPetStatType::AttackSpeed, 2.f);

	UItemPoolSubsystem* Items = Env.GameInstance->GetSubsystem<UItemPoolSubsystem>();
	const FWeaponItemDataRow* WeaponRow = Items ? Items->GetWeaponItemDataRowByID(TEXT("Weapon_Fire_01")) : nullptr;
	if (TestNotNull(TEXT("무기 행 조회"), WeaponRow))
	{
		ABaseWeapon* Prepared = Combat->PrepareWeapon(*WeaponRow);
		if (TestNotNull(TEXT("교체 무기 준비"), Prepared))
		{
			Combat->CommitPreparedWeapon(Prepared);
		}
	}
	TestEqual(TEXT("구 세대(Gen 1) 재시작 경로 발사 수 0"), CountActiveProjectiles(Env.World, BulletClass), 0);

	// 5. 권한 회수 후 새 Gen 2 명시 부여 시에만 발사 성공
	Combat->RevokeNormalAttackAuthority(101);
	TestFalse(TEXT("권한 회수 확인"), Combat->HasNormalAttackAuthority());
	TestTrue(TEXT("Gen 2 명시 권한 부여"), Combat->GrantNormalAttackAuthority(Gen2Ref, 102));
	Combat->StopAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	ABaseProjectile* Gen2Shot = nullptr;
	TestEqual(TEXT("Gen 2 명시 획득 후 발사 1발"), CountActiveProjectiles(Env.World, BulletClass, &Gen2Shot), 1);
	if (TestNotNull(TEXT("Gen 2 발사체 확인"), Gen2Shot))
	{
		TestEqual(TEXT("발사체 대상 세대가 Gen 2와 일치"),
			Gen2Shot->GetCurrentAttackInfo().AttackSpec.DamageContext.Target.ActivationGeneration,
			Gen2Ref.ActivationGeneration);
	}
	Combat->RevokeNormalAttackAuthority(102);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05PreStopProjectileLifetimeTest,
	"BornToEndure.PetAI.P05.T05g.PreStopProjectileLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05PreStopProjectileLifetimeTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(TEXT("Weapon_Fire_01"))))
	{
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot"));
	if (!TestNotNull(TEXT("Pet BP 클래스 로드"), PetClass) || !TestNotNull(TEXT("Pilot DA 로드"), SourceDA))
	{
		return false;
	}

	UPetBaseDataAsset* TestDA = DuplicateObject<UPetBaseDataAsset>(SourceDA, GetTransientPackage());
	TestDA->StartWeaponID = TEXT("Weapon_Fire_01");
	TestDA->BaseStats.BaseValues.Add(EPetStatType::AttackRange, 600.f);
	TestDA->BaseStats.BaseValues.Add(EPetStatType::AttackSpeed, 10.f);

	APawn* OwnerPawn = Env.World->SpawnActor<APawn>(APawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	APetCompanionCharacter* Pet = Env.World->SpawnActor<APetCompanionCharacter>(PetClass, FVector::ZeroVector, FRotator::ZeroRotator);
	ABaseEnemyCharacter* Enemy = SpawnReadyTestEnemy(Env.World, FVector(250.f, 0.f, 0.f), 1000.f);
	if (!TestNotNull(TEXT("Owner"), OwnerPawn) || !TestNotNull(TEXT("Pet"), Pet) || !TestNotNull(TEXT("Enemy"), Enemy))
	{
		return false;
	}

	TestTrue(TEXT("Pet 초기화"), Pet->TryInitializePet(TEXT("Pet_P05g"), TestDA, OwnerPawn, FGuid::NewGuid()));
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	const FCombatTargetRef EnemyRef = FCombatTargetRef::Capture(Enemy);
	TestTrue(TEXT("발사 권한 부여"), Combat->GrantNormalAttackAuthority(EnemyRef, 201));

	// 1발 발사 직후 즉시 권한 회수(Stop)
	Combat->StopAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	UClass* BulletClass = Env.TempWeaponFixture->ProjectileClass.Get();
	ABaseProjectile* InFlightShot = nullptr;
	if (!TestEqual(TEXT("Stop 직전 발사체 1발 활성"), CountActiveProjectiles(Env.World, BulletClass, &InFlightShot), 1)
		|| !TestNotNull(TEXT("비행 중 발사체 확인"), InFlightShot))
	{
		return false;
	}

	Combat->RevokeNormalAttackAuthority(201);
	TestFalse(TEXT("Stop 후 발사 권한 해제"), Combat->HasNormalAttackAuthority());

	// Stop 이후 추가 발사 시도(StartAttack, OnAttack, OnStatChanged) → 신규 발사 0
	Combat->StartAttack();
	Combat->OnAttack(Enemy->GetActorLocation());
	Combat->OnStatChanged(EPetStatType::AttackSpeed, 20.f);
	TestEqual(TEXT("Stop 이후 신규 발사 0(비행 중 1발만 유지)"), CountActiveProjectiles(Env.World, BulletClass), 1);

	// 이미 발사된 비행 중 발사체는 정상 명중·피해·풀 반환 완료
	const float DamageBefore = Enemy->EnemyRewardPayload.TotalDamageReceiced;
	InFlightShot->OnProjectileHit(nullptr, Enemy, Cast<UPrimitiveComponent>(Enemy->GetRootComponent()), FVector::ZeroVector, FHitResult());
	TestTrue(TEXT("Stop 전 비행 발사체 정상 피해 적용"), Enemy->EnemyRewardPayload.TotalDamageReceiced > DamageBefore);
	TestTrue(TEXT("명중 후 발사체 풀 반환(Hidden)"), InFlightShot->IsHidden());
	TestEqual(TEXT("반환 후 활성 발사체 0"), CountActiveProjectiles(Env.World, BulletClass), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05RoamFailureAndPriorityTest,
	"BornToEndure.PetAI.P05.T05f.RoamFailureAndPriority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05RoamFailureAndPriorityTest::RunTest(const FString& Parameters)
{
	// 1. 순수 우선순위 평가: Return > Combat > FutureInteraction(double) > Roam > Idle
	{
		FPetAutonomousPriorityInput Input;
		Input.bAllowRoam = true;
		Input.bHasRoamCandidate = true;
		TestEqual(TEXT("배회만 가능 시 Roam"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::Roam);

		Input.bHasFutureInteractionCandidate = true;
		TestEqual(TEXT("미래 상호작용 후보가 Roam보다 우선"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::FutureInteraction);

		Input.bHasCombatCandidate = true;
		TestEqual(TEXT("전투 후보가 미래 상호작용·Roam보다 우선"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::Combat);

		Input.bNeedsReturn = true;
		TestEqual(TEXT("복귀가 전투보다 우선"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::Return);

		Input.bStop = true;
		TestEqual(TEXT("Stop은 모든 자율 행동 차단(Idle)"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::Idle);

		Input.bStop = false;
		Input.bHasDirectOrder = true;
		TestEqual(TEXT("직접 명령 활성 시 자율 행동 차단(Idle)"), EvaluatePetAutonomousPriority(Input), EPetAutonomousChoice::Idle);
	}

	// 2. NavMesh 부재 격리 월드에서 MaxRoamAttempts 소진 → Idle → Stop/직접 의도/Downed 시 배회 회수
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(TEXT("Weapon_Fire_01"))))
	{
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot"));
	if (!TestNotNull(TEXT("Pet BP 클래스"), PetClass) || !TestNotNull(TEXT("Pilot DA"), SourceDA))
	{
		return false;
	}

	UPetBaseDataAsset* TestDA = DuplicateObject<UPetBaseDataAsset>(SourceDA, GetTransientPackage());
	TestDA->StartWeaponID = TEXT("Weapon_Fire_01");
	TestDA->RoamSettings.MaxRoamAttempts = 4;
	TestDA->RoamSettings.RoamRetryInterval = 2.0f;

	APawn* OwnerPawn = Env.World->SpawnActor<APawn>(APawn::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Owner"), OwnerPawn))
	{
		return false;
	}
	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;

	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_P05f"), TestDA);
	if (!TestNotNull(TEXT("Pet 스폰 및 등록"), Pet))
	{
		return false;
	}
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!TestNotNull(TEXT("Pet AIController"), AI))
	{
		return false;
	}

	// Free 전술 설정 후 NavMesh 없는 월드에서 자율 평가 → Roam 실패, 백오프 설정, Idle 유지
	FPetCommand FreeCmd;
	FreeCmd.Kind = EPetCommandKind::SetTactic;
	FreeCmd.Tactic = EPetTactic::Free;
	Manager->DispatchSelected(FreeCmd);
	TestEqual(TEXT("Free 전술 반영"), Pet->GetCommandState().Tactic, EPetTactic::Free);

	AI->EvaluateAutonomousBehavior();
	TestEqual(TEXT("Nav 미가용 배회 실패 시 Idle 유지"), AI->GetDesiredExecutionKey().Action, EPetAIAction::Idle);
	TestTrue(TEXT("배회 실패 후 RoamRetryInterval 백오프 설정"), AI->GetNextRoamRetryAfter() > Env.World->GetTimeSeconds());

	// Stop 시 실행 키 유지(Idle) 및 재시도 억제
	FPetCommand StopCmd;
	StopCmd.Kind = EPetCommandKind::SetStop;
	StopCmd.bEnabled = true;
	Manager->DispatchSelected(StopCmd);
	AI->EvaluateAutonomousBehavior();
	TestEqual(TEXT("Stop 시 Idle 유지"), AI->GetDesiredExecutionKey().Action, EPetAIAction::Idle);

	// Downed 시 Brain 정지 및 활성 이동 0
	Pet->TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
	TestFalse(TEXT("Downed 전환"), Pet->IsPetAlive());
	TestFalse(TEXT("Downed 시 활성 이동 요청 없음"), AI->GetActiveMoveId().IsValid());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP07TargetLossAndStalePathTest,
	"BornToEndure.PetAI.P07.T07c.TargetLossAndStalePath",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP07TargetLossAndStalePathTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(TEXT("Weapon_Fire_01"))))
	{
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot"));
	if (!TestNotNull(TEXT("Pet BP 클래스"), PetClass) || !TestNotNull(TEXT("Pilot DA"), SourceDA))
	{
		return false;
	}

	UPetBaseDataAsset* TestDA = DuplicateObject<UPetBaseDataAsset>(SourceDA, GetTransientPackage());
	TestDA->StartWeaponID = TEXT("Weapon_Fire_01");
	TestDA->DefaultActiveSkill.Reset();

	APawn* OwnerPawn = Env.World->SpawnActor<APawn>(APawn::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Owner 스폰"), OwnerPawn))
	{
		return false;
	}
	USceneComponent* OwnerRoot = NewObject<USceneComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(OwnerRoot);
	OwnerPawn->SetRootComponent(OwnerRoot);
	OwnerRoot->RegisterComponent();
	OwnerPawn->SetActorLocation(FVector(0.f, 0.f, 100.f));

	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;

	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_T07c"), TestDA);
	if (!TestNotNull(TEXT("Pet 스폰"), Pet))
	{
		return false;
	}
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!TestNotNull(TEXT("Pet AIController"), AI))
	{
		return false;
	}
	if (UCharacterMovementComponent* MoveComp = Pet->GetCharacterMovement())
	{
		MoveComp->GravityScale = 0.f;
		MoveComp->StopMovementImmediately();
	}

	TArray<FPetCommandResult> RecordedResults;
	const FDelegateHandle ResultHandle = Pet->OnPetCommandResults.AddLambda(
		[&RecordedResults](const TArray<FPetCommandResult>& Results)
		{
			RecordedResults.Append(Results);
		});
	ON_SCOPE_EXIT
	{
		if (IsValid(Pet))
		{
			Pet->OnPetCommandResults.Remove(ResultHandle);
		}
	};

	auto TickWorld = [&Env](int32 Steps = 2, float Delta = 0.05f)
	{
		for (int32 i = 0; i < Steps; ++i)
		{
			++GFrameCounter;
			Env.World->Tick(LEVELTICK_All, Delta);
		}
	};

	Manager->SelectPetSlot(1);
	FPetCommand AutoOff;
	AutoOff.Kind = EPetCommandKind::SetAutoSkill;
	AutoOff.bEnabled = false;
	Manager->DispatchSelected(AutoOff);

	FPetCommand StopOn;
	StopOn.Kind = EPetCommandKind::SetStop;
	StopOn.bEnabled = true;
	Manager->DispatchSelected(StopOn);
	TickWorld(2);

	// 1. 풀 재사용으로 세대가 변경되면 이전 직접 Attack은 TargetLost로 종료되고 구 대상 피해 0
	ABaseEnemyCharacter* EnemyReuse = SpawnReadyTestEnemy(Env.World, Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f), 5000.f);
	if (!TestNotNull(TEXT("풀 재사용 시험 적 스폰"), EnemyReuse))
	{
		return false;
	}
	const FCombatTargetRef ReuseRefGen1 = FCombatTargetRef::Capture(EnemyReuse);
	FPetCommand AttackReuse;
	AttackReuse.Kind = EPetCommandKind::Attack;
	AttackReuse.Enemy = ReuseRefGen1;
	const auto ReuseDispatch = Manager->DispatchSelected(AttackReuse);
	TestTrue(TEXT("직접 Attack 수락"), ReuseDispatch.Num() == 1 && ReuseDispatch[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 ReuseSeq = ReuseDispatch.Num() == 1 ? ReuseDispatch[0].Result.OrderSequence : 0;
	TickWorld(2);

	// 풀 반환·재활성화(새 세대) 후 구 참조에 대한 피해 0 및 TargetLost 확인
	IPoolable::Execute_DeactivateActor(EnemyReuse);
	IPoolable::Execute_ActivateActor(EnemyReuse);
	FEnemyDataRow ReuseRow{};
	ReuseRow.Health = 5000.f;
	EnemyReuse->TryInitializeEnemy(ReuseRow, FWaveDifficultyValues());
	EnemyReuse->MarkEnemyCombatReady();
	EnemyReuse->SetActorLocation(Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f));
	TickWorld(3);

	const bool bReuseTargetLost = RecordedResults.ContainsByPredicate([ReuseSeq](const FPetCommandResult& R)
	{
		return R.OrderSequence == ReuseSeq && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
	});
	TestTrue(TEXT("풀 재사용 시 직접 Attack은 TargetLost로 종료"), bReuseTargetLost);

	// 구 세대 컨텍스트 피해 적용 시도 → 0 피해 확인
	FCombatDamageContext StaleContext;
	StaleContext.AttackId = FGuid::NewGuid();
	StaleContext.SourceActor = Pet;
	StaleContext.SourcePetInstanceId = Pet->GetPetInstanceId();
	StaleContext.SourcePetRowName = Pet->GetPetRowName();
	StaleContext.Target = ReuseRefGen1;
	const float StaleDamage = EnemyReuse->TakeDamage(100.f, FCombatDamageEvent(StaleContext), AI, Pet);
	TestEqual(TEXT("구 세대 대상 피해 0"), StaleDamage, 0.f);

	// 2. 보상 없는(비-Pet) 치명 피해로 확정 사망 시 Completed와 TargetLost·PathFailed 구분
	ABaseEnemyCharacter* EnemyKill = SpawnReadyTestEnemy(Env.World, Pet->GetActorLocation() + FVector(240.f, 0.f, 0.f), 500.f);
	if (!TestNotNull(TEXT("보상 없는 처치 시험 적 스폰"), EnemyKill))
	{
		return false;
	}
	const FCombatTargetRef KillRef = FCombatTargetRef::Capture(EnemyKill);
	FPetCommand AttackKill;
	AttackKill.Kind = EPetCommandKind::Attack;
	AttackKill.Enemy = KillRef;
	const auto KillDispatch = Manager->DispatchSelected(AttackKill);
	TestTrue(TEXT("처치 확인용 직접 Attack 수락"), KillDispatch.Num() == 1 && KillDispatch[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 KillSeq = KillDispatch.Num() == 1 ? KillDispatch[0].Result.OrderSequence : 0;
	TickWorld(2);

	int32 DeathConfirmedEvents = 0;
	const FDelegateHandle DeathHandle = EnemyKill->OnEnemyDeathConfirmed.AddLambda(
		[&DeathConfirmedEvents](ABaseEnemyCharacter*, uint32)
		{
			++DeathConfirmedEvents;
		});
	// Pet 보상 플래그 없이 일반 FDamageEvent로 처치
	EnemyKill->TakeDamage(9999.f, FDamageEvent(), nullptr, nullptr);
	EnemyKill->OnEnemyDeathConfirmed.Remove(DeathHandle);
	TickWorld(2);

	TestEqual(TEXT("OnEnemyDeathConfirmed 보상 무관 1회 방송"), DeathConfirmedEvents, 1);
	TestTrue(TEXT("WasGenerationKilled 확정 처치 세대 기록"), EnemyKill->WasGenerationKilled(KillRef.ActivationGeneration));
	TestTrue(TEXT("공통 수신자 사망 조회는 보상과 무관"), EnemyKill->WasCombatGenerationKilled(KillRef.ActivationGeneration));
	TestFalse(TEXT("반환된 현재 세대에는 과거 처치가 귀속되지 않음"),
		EnemyKill->WasCombatGenerationKilled(EnemyKill->GetCombatGeneration()));
	const bool bKillCompleted = RecordedResults.ContainsByPredicate([KillSeq](const FPetCommandResult& R)
	{
		return R.OrderSequence == KillSeq && R.Outcome == EPetCommandOutcome::Completed;
	});
	TestTrue(TEXT("보상 없는 확정 사망 시 직접 Attack은 Completed"), bKillCompleted);

	// 3. 단절/Nav 부재 접근 실패 → PathFailed 구분 및 구 이동 완료 통지 주입 후 신규 명령 지속
	ABaseEnemyCharacter* EnemyFar = SpawnReadyTestEnemy(Env.World, Pet->GetActorLocation() + FVector(2000.f, 0.f, 0.f), 5000.f);
	if (!TestNotNull(TEXT("원거리 적 스폰"), EnemyFar))
	{
		return false;
	}
	FPetCommand AttackFar;
	AttackFar.Kind = EPetCommandKind::Attack;
	AttackFar.Enemy = FCombatTargetRef::Capture(EnemyFar);
	const auto FarDispatch = Manager->DispatchSelected(AttackFar);
	TestTrue(TEXT("원거리 직접 Attack 수락"), FarDispatch.Num() == 1 && FarDispatch[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 FarSeq = FarDispatch.Num() == 1 ? FarDispatch[0].Result.OrderSequence : 0;
	TickWorld(2);

	const bool bFarPathFailed = RecordedResults.ContainsByPredicate([FarSeq](const FPetCommandResult& R)
	{
		return R.OrderSequence == FarSeq && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
	});
	TestTrue(TEXT("Nav 미가용 원거리 직접 Attack은 PathFailed"), bFarPathFailed);

	// 4. 신규 직접 Attack 중 구 이동 RequestID 완료 통지 주입 시 무시되고 신규 주문 유지
	ABaseEnemyCharacter* EnemyNext = SpawnReadyTestEnemy(Env.World, Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f), 5000.f);
	if (!TestNotNull(TEXT("신규 직접 공격 적 스폰"), EnemyNext))
	{
		return false;
	}
	FPetCommand AttackNext;
	AttackNext.Kind = EPetCommandKind::Attack;
	AttackNext.Enemy = FCombatTargetRef::Capture(EnemyNext);
	const auto NextDispatch = Manager->DispatchSelected(AttackNext);
	TestTrue(TEXT("신규 직접 Attack 수락"), NextDispatch.Num() == 1 && NextDispatch[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 NextSeq = NextDispatch.Num() == 1 ? NextDispatch[0].Result.OrderSequence : 0;
	TickWorld(2);

	if (UPathFollowingComponent* PathFollowing = AI->GetPathFollowingComponent())
	{
		PathFollowing->OnRequestFinished.Broadcast(FAIRequestID(98765), FPathFollowingResult(EPathFollowingResult::Success));
	}
	TickWorld(2);
	TestTrue(TEXT("구 이동 완료 통지 주입 후 신규 Attack 활성 유지"),
		Pet->GetCommandState().Active.IsSet() && Pet->GetCommandState().Active->Command.OrderSequence == NextSeq);

	// Destroy 시 TargetLost 종결
	EnemyNext->Destroy();
	TickWorld(2);
	const bool bDestroyedTargetLost = RecordedResults.ContainsByPredicate([NextSeq](const FPetCommandResult& R)
	{
		return R.OrderSequence == NextSeq && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
	});
	TestTrue(TEXT("대상 Destroy 시 TargetLost 종결"), bDestroyedTargetLost);

	UE_LOG(LogTemp, Display, TEXT("[T07c] 완료 ReuseSeq=%llu KillSeq=%llu FarSeq=%llu NextSeq=%llu"),
		ReuseSeq, KillSeq, FarSeq, NextSeq);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP07UnsupportedAttackTargetTest,
	"BornToEndure.PetAI.P07.T07f.UnsupportedAttackTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP07UnsupportedAttackTargetTest::RunTest(const FString& Parameters)
{
	FPetP05IsolatedWorld Env;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(TEXT("Weapon_Fire_01"))))
	{
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot"));
	if (!TestNotNull(TEXT("Pet BP 클래스"), PetClass) || !TestNotNull(TEXT("Pilot DA"), SourceDA))
	{
		return false;
	}

	UPetBaseDataAsset* TestDA = DuplicateObject<UPetBaseDataAsset>(SourceDA, GetTransientPackage());
	TestDA->StartWeaponID = TEXT("Weapon_Fire_01");
	TestDA->DefaultActiveSkill.Reset();

	APawn* OwnerPawn = Env.World->SpawnActor<APawn>(APawn::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Owner 스폰"), OwnerPawn))
	{
		return false;
	}
	UPetManagerComponent* Manager = NewObject<UPetManagerComponent>(OwnerPawn);
	OwnerPawn->AddInstanceComponent(Manager);
	Manager->RegisterComponent();
	Manager->DefaultPetClass = PetClass;

	APetCompanionCharacter* Pet = Manager->SpawnAndAddPet(TEXT("Pet_T07f"), TestDA);
	if (!TestNotNull(TEXT("Pet 스폰"), Pet))
	{
		return false;
	}
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!TestNotNull(TEXT("Pet AIController"), AI))
	{
		return false;
	}

	// 일반 적 1기 + 피해 가능한 일반 액터(Enemy 채널 콜리전 포함) 1기 배치
	ABaseEnemyCharacter* Enemy = SpawnReadyTestEnemy(Env.World, Pet->GetActorLocation() + FVector(300.f, 0.f, 0.f), 5000.f);
	FActorSpawnParameters GenericParams;
	GenericParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* GenericDamageable = Env.World->SpawnActor<AActor>(
		AActor::StaticClass(), Pet->GetActorLocation() + FVector(120.f, 0.f, 0.f), FRotator::ZeroRotator, GenericParams);
	if (!TestNotNull(TEXT("일반 적 스폰"), Enemy) || !TestNotNull(TEXT("일반 피해 가능 액터 스폰"), GenericDamageable))
	{
		return false;
	}
	USphereComponent* GenericSphere = NewObject<USphereComponent>(GenericDamageable);
	GenericDamageable->AddInstanceComponent(GenericSphere);
	GenericDamageable->SetRootComponent(GenericSphere);
	GenericSphere->InitSphereRadius(50.f);
	GenericSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GenericSphere->SetCollisionObjectType(ECC_GameTraceChannel3);
	GenericSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	GenericSphere->RegisterComponent();
	GenericDamageable->SetActorLocation(Pet->GetActorLocation() + FVector(120.f, 0.f, 0.f));
	GenericDamageable->SetCanBeDamaged(true);

	// 1. 자율 탐지 후보는 ABaseEnemyCharacter만 포함
	TArray<FCombatTargetRef> Detected;
	AI->DetectCombatCandidates(Detected);
	TestEqual(TEXT("자율 탐지 후보는 일반 적 1기만 포함"), Detected.Num(), 1);
	if (Detected.Num() == 1)
	{
		TestEqual(TEXT("탐지된 대상은 ABaseEnemyCharacter"), Detected[0].Actor.Get(), static_cast<AActor*>(Enemy));
	}

	// 2. 일반 액터 대상 직접 AttackTarget → Rejected(UnsupportedTarget), 공격/권한 0
	Manager->SelectPetSlot(1);
	FPetCommand AttackGeneric;
	AttackGeneric.Kind = EPetCommandKind::Attack;
	AttackGeneric.Enemy = FCombatTargetRef::Capture(GenericDamageable);
	const auto AttackRes = Manager->DispatchSelected(AttackGeneric);
	TestEqual(TEXT("일반 액터 AttackTarget 결과 1건"), AttackRes.Num(), 1);
	if (AttackRes.Num() == 1)
	{
		TestEqual(TEXT("일반 액터 AttackTarget Rejected"), AttackRes[0].Result.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("일반 액터 AttackTarget 사유 UnsupportedTarget"), AttackRes[0].Result.Reason, EPetCommandReason::UnsupportedTarget);
	}
	TestFalse(TEXT("일반 액터 AttackTarget 후 활성 명령 없음"), Pet->GetCommandState().Active.IsSet());

	// 3. IPetInteractable 미구현 일반 액터 대상 직접 InteractTarget → Rejected(UnsupportedTarget)
	FPetCommand InteractGeneric;
	InteractGeneric.Kind = EPetCommandKind::Interact;
	InteractGeneric.InteractionTarget = GenericDamageable;
	InteractGeneric.InteractionLifetime = 1;
	const auto InteractRes = Manager->DispatchSelected(InteractGeneric);
	TestEqual(TEXT("일반 액터 InteractTarget 결과 1건"), InteractRes.Num(), 1);
	if (InteractRes.Num() == 1)
	{
		TestEqual(TEXT("일반 액터 InteractTarget Rejected"), InteractRes[0].Result.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("일반 액터 InteractTarget 사유 UnsupportedTarget"), InteractRes[0].Result.Reason, EPetCommandReason::UnsupportedTarget);
	}
	TestEqual(TEXT("일반 액터 상호작용 실행 ID 0"), AI->GetActiveInteractionExecutionId(), static_cast<uint64>(0));

	// 4. 대상 미지정 InteractTarget → Rejected(InvalidTarget)
	FPetCommand InteractUnset;
	InteractUnset.Kind = EPetCommandKind::Interact;
	const auto UnsetRes = Manager->DispatchSelected(InteractUnset);
	TestEqual(TEXT("미지정 InteractTarget 결과 1건"), UnsetRes.Num(), 1);
	if (UnsetRes.Num() == 1)
	{
		TestEqual(TEXT("미지정 InteractTarget Rejected"), UnsetRes[0].Result.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("미지정 InteractTarget 사유 InvalidTarget"), UnsetRes[0].Result.Reason, EPetCommandReason::InvalidTarget);
	}

	return true;
}

#endif
