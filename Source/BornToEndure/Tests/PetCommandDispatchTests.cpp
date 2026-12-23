/**
 * @file PetCommandDispatchTests.cpp
 * @brief 격리 월드에서 Pet 슬롯의 수명과 명령 배분의 동기 재진입을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "StateTree.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Core/DefaultPlayerController.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/GameTypes.h"
#include "Data/PetBaseDataAsset.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"

struct FPetCommandDispatchTestAccess
{
	static const FPetCommandState& State(const APetCompanionCharacter& Pet)
	{
		return Pet.CommandState;
	}

	static bool CompleteSpawn(UPetManagerComponent& Manager, const FGuid& RequestId,
		const TSharedPtr<const FWeaponEffectAssetLease>& Lease)
	{
		UPetManagerComponent::FPendingPetSpawn* Pending = Manager.PendingPetSpawns.Find(RequestId);
		if (!Pending || !Pending->Data.Get() || !Pending->PetDataHandle)
		{
			return false;
		}

		// 자동 로더의 통지를 회수하고 실제 완료 진입점에 순서를 지정해 전달
		Pending->PetDataHandle->CancelHandle();
		Pending->WeaponRow = Pending->Data.Get()->StartWeaponID;
		Manager.CompletePendingPetSpawn(RequestId, Lease);
		return true;
	}
};

namespace
{
constexpr double TestTimeoutSeconds = 20.0;
constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

struct FPetDispatchFixture
{
	UGameInstance* Instance = nullptr;
	UWorld* World = nullptr;
	UPetManagerComponent* Manager = nullptr;
	TStrongObjectPtr<UPetBaseDataAsset> PetData;
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Weapon;
	const double Deadline = FPlatformTime::Seconds() + TestTimeoutSeconds;
	TSharedPtr<FWeaponEffectAssetPreloader> WeaponWork;

	bool Initialize(bool bLegacyBehaviorTree = false)
	{
		Instance = NewObject<UGameInstance>(GEngine);
		Instance->AddToRoot();
		Instance->InitializeStandalone();
		World = Instance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!World || !World->SetGameMode(URL))
		{
			return false;
		}
		World->CreateAISystem();
		World->InitializeActorsForPlay(URL);
		World->BeginPlay();

		UDataTable* Source = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
		UItemPoolSubsystem* Items = Instance->GetSubsystem<UItemPoolSubsystem>();
		UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
			TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
		UPetBaseDataAsset* SourcePet = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
		APawn* OwningPawn = World->SpawnActor<APawn>();
		if (!Source || !Items || !PetClass || !SourcePet || !OwningPawn)
		{
			return false;
		}
		// 공통 계약에는 저장된 StateTree 구성을 사용하고 T02c에만 기존 실행기를 제공
		PetData.Reset(DuplicateObject<UPetBaseDataAsset>(SourcePet, Instance));
		if (bLegacyBehaviorTree)
		{
			PetData->AIExecutorType = EPetAIExecutorType::BehaviorTree;
			PetData->StateTree.Reset();
			PetData->BehaviorTree = TSoftObjectPtr<UBehaviorTree>(FSoftObjectPath(TEXT("/Game/AI/Pet/BT_Pet.BT_Pet")));
		}
		else if (!PetData->UsesStateTreeExecutor() || PetData->StateTree.IsNull())
		{
			return false;
		}

		UDataTable* WeaponTable = DuplicateObject<UDataTable>(Source, Instance);
		Weapon = InstallEffectlessWeaponFixture(*WeaponTable, PetData->StartWeaponID);
		if (!Weapon.Get())
		{
			return false;
		}
		Items->InitializeItemPoolSubsystem(WeaponTable, 1);
		Manager = NewObject<UPetManagerComponent>(OwningPawn);
		OwningPawn->AddInstanceComponent(Manager);
		Manager->RegisterComponent();
		Manager->DefaultPetClass = PetClass;
		return true;
	}

	APetCompanionCharacter* SpawnPet() const
	{
		return Manager->SpawnAndAddPet(TEXT("Pet_01"), PetData.Get());
	}

	ABaseEnemyCharacter* SpawnEnemy(const FVector& Location) const
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(
			ABaseEnemyCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
		FEnemyDataRow Row{};
		Row.Health = 100.f;
		return Enemy && Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) && Enemy->MarkEnemyCombatReady() ? Enemy : nullptr;
	}

	~FPetDispatchFixture()
	{
		if (WeaponWork)
		{
			WeaponWork->Cancel();
		}
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		if (Instance)
		{
			Instance->RemoveFromRoot();
		}
	}
};

FPetCommand MakeCommand(EPetCommandKind Kind)
{
	FPetCommand Command;
	Command.Kind = Kind;
	return Command;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCommandSlotsTest, "BornToEndure.Pet.CommandDispatch.T02a", TestFlags)

bool FPetCommandSlotsTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPetDispatchFixture> Fixture = MakeShared<FPetDispatchFixture>();
	if (!TestTrue(TEXT("격리 월드 준비"), Fixture->Initialize()))
	{
		return false;
	}

	struct FState
	{
		TSharedPtr<const FWeaponEffectAssetLease> Lease;
		FGuid Requests[4];
		FGuid Registered[4];
		TArray<int32> CompletionOrder;
		TWeakObjectPtr<APetCompanionCharacter> RetryPet;
		bool bPreparationFinished = false;
		bool bRetryStarted = false;
		bool bRetryFinished = false;
	};
	const TSharedRef<FState> State = MakeShared<FState>();
	Fixture->WeaponWork = FWeaponEffectAssetPreloader::Request(FSoftObjectPath(Fixture->Weapon.Get()),
		{ Fixture->PetData->PetMesh.ToSoftObjectPath(), Fixture->PetData->StateTree.ToSoftObjectPath() },
		[State](TSharedPtr<const FWeaponEffectAssetLease> Lease, FString)
		{
			State->Lease = MoveTemp(Lease);
			State->bPreparationFinished = true;
		});

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, State]()
	{
		if (!State->bPreparationFinished || (State->bRetryStarted && !State->bRetryFinished))
		{
			if (FPlatformTime::Seconds() < Fixture->Deadline)
			{
				return false;
			}
			AddError(TEXT("슬롯 시험의 비동기 준비 또는 재등록 시간 초과"));
			return true;
		}

		UPetManagerComponent& Manager = *Fixture->Manager;
		if (!State->bRetryStarted)
		{
			if (!TestTrue(TEXT("비동기 초기화에 필요한 Lease 준비"), State->Lease.IsValid()))
			{
				return true;
			}

			// 네 요청을 예약하고 같은 틱에서 완료를 역순으로 제어
			for (int32 Index = 0; Index < 4; ++Index)
			{
				State->Requests[Index] = Manager.RequestSpawnAndAddPet(TEXT("Pet_01"), Fixture->PetData.Get(),
					[State, Index](FGuid, APetCompanionCharacter* Pet)
					{
						State->CompletionOrder.Add(Index + 1);
						State->Registered[Index] = IsValid(Pet) ? Pet->GetPetInstanceId() : FGuid{};
					});
				TestTrue(TEXT("비동기 예약 성공"), State->Requests[Index].IsValid());
			}
			TestNull(TEXT("네 예약 중 추가 동기 요청 거절"), Fixture->SpawnPet());
			for (int32 Index = 3; Index >= 0; --Index)
			{
				TestTrue(TEXT("예약 요청의 완료 진입"),
					FPetCommandDispatchTestAccess::CompleteSpawn(Manager, State->Requests[Index], Index == 1 ? nullptr : State->Lease));
			}
			TestTrue(TEXT("완료 순서는 4→3→2→1"), State->CompletionOrder == TArray<int32>{ 4, 3, 2, 1 });
			TestFalse(TEXT("2번 준비 실패"), State->Registered[1].IsValid());
			TestEqual(TEXT("등록은 세 마리"), Manager.GetPetCount(), 3);

			// 첫 등록은 4번이며 재요청은 비워진 2번을 일반 비동기 경로로 채움
			const auto Initial = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
			TestTrue(TEXT("최초 적격 등록의 슬롯 자동 선택"), Initial.Num() == 1 && Initial[0].SlotNumber == 4);
			State->bRetryStarted = true;
			const FGuid Retry = Manager.RequestSpawnAndAddPet(TEXT("Pet_01"), Fixture->PetData.Get(),
				[State](FGuid, APetCompanionCharacter* Pet)
				{
					State->RetryPet = Pet;
					State->bRetryFinished = true;
				});
			return !TestTrue(TEXT("2번 재요청 접수"), Retry.IsValid());
		}

		Manager.SelectAllPetSlots();
		const auto Results = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
		if (!TestNotNull(TEXT("실제 비동기 재등록 완료"), State->RetryPet.Get())
			|| !TestEqual(TEXT("전체 발령은 네 슬롯"), Results.Num(), 4))
		{
			return true;
		}
		for (int32 Index = 0; Index < Results.Num(); ++Index)
		{
			TestEqual(TEXT("완료 순서와 무관한 슬롯 순서"), Results[Index].SlotNumber, Index + 1);
			const FGuid Expected = Index == 1 ? State->RetryPet->GetPetInstanceId() : State->Registered[Index];
			TestEqual(TEXT("슬롯에 올바른 GUID 등록"), Results[Index].Result.PetId, Expected);
		}
		TestEqual(TEXT("취소한 로더는 중복 통지 없음"), State->CompletionOrder.Num(), 4);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCommandPartialDispatchTest, "BornToEndure.Pet.CommandDispatch.T02b", TestFlags)

bool FPetCommandPartialDispatchTest::RunTest(const FString& Parameters)
{
	FPetDispatchFixture Fixture;
	if (!TestTrue(TEXT("격리 월드 준비"), Fixture.Initialize()))
	{
		return false;
	}
	UPetManagerComponent& Manager = *Fixture.Manager;
	APetCompanionCharacter* Pets[4]{};
	for (APetCompanionCharacter*& Pet : Pets)
	{
		Pet = Fixture.SpawnPet();
		if (!TestNotNull(TEXT("편성 Pet 등록"), Pet))
		{
			return false;
		}
	}

	// 발령 전에 제거 실패와 이미 Downed인 수신자 준비
	const FGuid FirstId = Pets[0]->GetPetInstanceId();
	Manager.SelectPetSlot(1);
	Pets[0]->SetRole(ROLE_SimulatedProxy);
	Manager.RemovePet(Pets[0]);
	Pets[0]->SetRole(ROLE_Authority);
	const auto AfterFailure = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
	TestEqual(TEXT("Destroy 실패 후 기존 첫 항목 복구"), Manager.GetActivePet(), Pets[0]);
	TestTrue(TEXT("Destroy 실패 후 슬롯과 현재 선택 유지"),
		AfterFailure.Num() == 1 && AfterFailure[0].Result.PetId == FirstId
		&& AfterFailure[0].Result.Outcome == EPetCommandOutcome::Accepted);
	Manager.SelectPetSlot(2);
	const auto BeforeDowned = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
	TArray<FPetCommandResult> DownedResults;
	const FDelegateHandle DownedHandle = Pets[1]->OnPetCommandResults.AddLambda(
		[&DownedResults](const TArray<FPetCommandResult>& Entries) { DownedResults.Append(Entries); });
	Pets[1]->TakeDamage(1.0e6f, FDamageEvent{}, nullptr, nullptr);
	Pets[1]->OnPetCommandResults.Remove(DownedHandle);
	TestFalse(TEXT("두 번째 Pet Downed"), Pets[1]->IsPetAlive());
	TestTrue(TEXT("Downed 시 기존 주문을 한 번 종결"), BeforeDowned.Num() == 1 && DownedResults.Num() == 1
		&& DownedResults[0].OrderSequence == BeforeDowned[0].Result.OrderSequence
		&& DownedResults[0].Outcome == EPetCommandOutcome::Cancelled && DownedResults[0].Reason == EPetCommandReason::Downed);

	const FGuid RemovedId = Pets[2]->GetPetInstanceId();
	bool bChanged = false;
	APetCompanionCharacter* Replacement = nullptr;
	const FDelegateHandle Handle = Pets[0]->OnPetCommandResults.AddLambda([&](const TArray<FPetCommandResult>&)
	{
		if (!bChanged)
		{
			bChanged = true;
			Pets[2]->Destroy();
			Replacement = Fixture.SpawnPet();
		}
	});
	Manager.SelectAllPetSlots();
	const auto Results = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
	Pets[0]->OnPetCommandResults.Remove(Handle);
	if (!TestEqual(TEXT("같은 발령에서 슬롯별 결과 1건"), Results.Num(), 4)
		|| !TestNotNull(TEXT("재진입에서 같은 슬롯에 새 Pet 등록"), Replacement))
	{
		return false;
	}
	TestTrue(TEXT("첫 번째와 네 번째 수락"), Results[0].Result.Outcome == EPetCommandOutcome::Accepted
		&& Results[3].Result.Outcome == EPetCommandOutcome::Accepted);
	TestTrue(TEXT("두 번째는 Downed"), Results[1].Result.Reason == EPetCommandReason::Downed);
	TestTrue(TEXT("세 번째 이전 GUID는 Gone"), Results[2].Result.PetId == RemovedId
		&& Results[2].Result.Reason == EPetCommandReason::Gone);
	TestTrue(TEXT("대체 Pet은 이전 발령을 받지 않음"), FPetCommandDispatchTestAccess::State(*Replacement).LastSeenSequence == 0);

	// Downed의 수신 이력과 제거의 기존 명령 종결 통지 검증
	TArray<FPetCommandResult> RemovedResults;
	const FDelegateHandle RemovedHandle = Pets[3]->OnPetCommandResults.AddLambda(
		[&RemovedResults](const TArray<FPetCommandResult>& Entries) { RemovedResults.Append(Entries); });
	Manager.RemovePet(Pets[3]);
	if (IsValid(Pets[3]))
	{
		Pets[3]->OnPetCommandResults.Remove(RemovedHandle);
	}
	TestTrue(TEXT("제거 시 실행 중인 주문을 한 번 종결"), RemovedResults.Num() == 1
		&& RemovedResults[0].Outcome == EPetCommandOutcome::Cancelled && RemovedResults[0].Reason == EPetCommandReason::Gone);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCommandLegacyDispatchTest, "BornToEndure.Pet.CommandDispatch.T02c", TestFlags)

bool FPetCommandLegacyDispatchTest::RunTest(const FString& Parameters)
{
	FPetDispatchFixture Fixture;
	if (!TestTrue(TEXT("격리 BT 월드 준비"), Fixture.Initialize(true)))
	{
		return false;
	}
	UPetManagerComponent& Manager = *Fixture.Manager;
	int32 Added = 0;
	int32 Removed = 0;
	const FDelegateHandle AddedHandle = Manager.OnPetAdded.AddLambda([&](UPetManagerComponent* Source)
	{
		++Added;
		const auto Result = Source->DispatchSelected(MakeCommand(EPetCommandKind::Recall));
		if (Added == 1)
		{
			TestTrue(TEXT("Added 시점에 첫 슬롯이 준비됨"), Result.Num() == 1 && Result[0].SlotNumber == 1);
		}
	});
	const FDelegateHandle RemovedHandle = Manager.OnPetRemoved.AddLambda([&Removed](UPetManagerComponent*) { ++Removed; });

	APetCompanionCharacter* First = Fixture.SpawnPet();
	APetCompanionCharacter* Second = Fixture.SpawnPet();
	if (TestNotNull(TEXT("기존 BT 첫 Pet"), First) && TestNotNull(TEXT("기존 BT 두 번째 Pet"), Second))
	{
		TestEqual(TEXT("기존 목록 수"), Manager.GetPetList().Num(), 2);
		TestTrue(TEXT("두 번째 명령 슬롯 선택"), Manager.SelectPetSlot(2));
		TestEqual(TEXT("명령 선택과 기존 첫 Pet 조회 독립"), Manager.GetActivePet(), First);
		const auto Result = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
		TestTrue(TEXT("BT는 새 명령 미지원"), Result.Num() == 1 && Result[0].Result.PetId == Second->GetPetInstanceId()
			&& Result[0].Result.Reason == EPetCommandReason::UnsupportedExecutor);
		Manager.RemovePet(Second);
		TestTrue(TEXT("선택 제거 후 빈 선택"), Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall)).IsEmpty());
		First->Destroy();
		TestEqual(TEXT("Added 2회"), Added, 2);
		TestEqual(TEXT("Removed 2회"), Removed, 2);
		TestEqual(TEXT("기존 목록 정리"), Manager.GetPetList().Num(), 0);
	}
	Manager.OnPetAdded.Remove(AddedHandle);
	Manager.OnPetRemoved.Remove(RemovedHandle);

	const FDelegateHandle RemoveOnAdd = Manager.OnPetAdded.AddLambda([](UPetManagerComponent* Source)
	{
		Source->RemovePet(Source->GetActivePet());
	});
	TestNull(TEXT("Added 중 제거된 Pet은 스폰 결과로 반환되지 않음"), Fixture.SpawnPet());
	Manager.OnPetAdded.Remove(RemoveOnAdd);
	TestEqual(TEXT("재진입 제거 후 목록은 비어 있음"), Manager.GetPetCount(), 0);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCommandFocusTest, "BornToEndure.Pet.CommandDispatch.T02d", TestFlags)

bool FPetCommandFocusTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPetDispatchFixture> Fixture = MakeShared<FPetDispatchFixture>();
	if (!TestTrue(TEXT("격리 월드 준비"), Fixture->Initialize()))
	{
		return false;
	}

	APetCompanionCharacter* First = Fixture->SpawnPet();
	APetCompanionCharacter* Second = Fixture->SpawnPet();
	ADefaultPlayerController* Controller = Fixture->World->SpawnActor<ADefaultPlayerController>();
	ABaseEnemyCharacter* EnemyA = Fixture->SpawnEnemy(FVector(200.f, 0.f, 100.f));
	ABaseEnemyCharacter* EnemyB = Fixture->SpawnEnemy(FVector(400.f, 0.f, 100.f));
	if (!TestNotNull(TEXT("첫 번째 Pet"), First) || !TestNotNull(TEXT("두 번째 Pet"), Second)
		|| !TestNotNull(TEXT("Focus Controller"), Controller) || !TestNotNull(TEXT("적 A"), EnemyA)
		|| !TestNotNull(TEXT("적 B"), EnemyB))
	{
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, First, Second, Controller, EnemyA, EnemyB]()
	{
		const FPetActiveSkillDebugInfo Skill = Second->GetCombatComponent()->GetActiveSkillDebugInfo();
		if (Skill.bLoading && FPlatformTime::Seconds() < Fixture->Deadline)
		{
			return false;
		}
		if (!TestTrue(TEXT("두 번째 Pet의 유효 스킬 준비"), !Skill.bLoading && !Skill.bLoadFailed && !Skill.SkillId.IsNone()))
		{
			return true;
		}

		UPetManagerComponent& Manager = *Fixture->Manager;
		const auto FocusA = Controller->SetFocusTarget(EnemyA);
		if (!TestTrue(TEXT("적 A 선택"), FocusA.IsSet()))
		{
			return true;
		}
		TestFalse(TEXT("Focus 지정만으로 명령 없음"), FPetCommandDispatchTestAccess::State(*First).Active.IsSet());
		FPetCommand Attack = MakeCommand(EPetCommandKind::Attack);
		Attack.Enemy = FocusA->Enemy;
		Manager.SelectPetSlot(1);
		const auto AttackResults = Manager.DispatchSelected(Attack);
		TestTrue(TEXT("A 공격 수락"), AttackResults.Num() == 1 && AttackResults[0].Result.Outcome == EPetCommandOutcome::Accepted);

		const auto FocusB = Controller->SetFocusTarget(EnemyB);
		if (!TestTrue(TEXT("적 B 선택"), FocusB.IsSet()))
		{
			return true;
		}
		FPetCommand EnemySkill = MakeCommand(EPetCommandKind::EnemySkill);
		EnemySkill.Enemy = FocusB->Enemy;
		EnemySkill.SkillId = Skill.SkillId;
		Manager.SelectPetSlot(2);
		const auto SkillResults = Manager.DispatchSelected(EnemySkill);
		TestTrue(TEXT("B 스킬 수락"), SkillResults.Num() == 1 && SkillResults[0].Result.Outcome == EPetCommandOutcome::Accepted);
		const auto& IntentA = FPetCommandDispatchTestAccess::State(*First).Active;
		const auto& IntentB = FPetCommandDispatchTestAccess::State(*Second).Active;
		TestTrue(TEXT("A 공격과 B 스킬의 스냅샷 분리"),
			IntentA.IsSet() && IntentA->Command.Enemy.Actor.Get() == EnemyA && IntentB.IsSet() && IntentB->Command.Enemy.Actor.Get() == EnemyB);

		// 결합 발령은 이전 Focus가 남아 있어도 이번 설정 결과를 사용
		const uint64 BeforeFailure = FPetCommandDispatchTestAccess::State(*Second).LastSeenSequence;
		if (const auto Failed = Controller->SetFocusTarget(nullptr); Failed.IsSet())
		{
			Attack.Enemy = Failed->Enemy;
			Manager.DispatchSelected(Attack);
		}
		const auto RemainingFocus = Controller->CaptureFocusTarget();
		TestTrue(TEXT("잘못된 조준 후 이전 B 표시 유지"), RemainingFocus.IsSet() && RemainingFocus->Actor.Get() == EnemyB);
		TestEqual(TEXT("실패한 결합 조작은 발령하지 않음"), FPetCommandDispatchTestAccess::State(*Second).LastSeenSequence, BeforeFailure);
		Controller->ClearFocusTarget();
		TestFalse(TEXT("Focus 명시 해제"), Controller->CaptureFocusTarget().IsSet());
		TestTrue(TEXT("Focus 해제 후 기존 지시 보존"), IntentA.IsSet() && IntentB.IsSet());

		TestTrue(TEXT("기존 A 세대 선택"), Controller->SetFocusTarget(EnemyA).IsSet());
		EnemyA->DeactivateActor_Implementation();
		EnemyA->ActivateActor_Implementation();
		FEnemyDataRow Row{};
		Row.Health = 100.f;
		TestTrue(TEXT("같은 적 Actor의 새 생명 준비"), EnemyA->TryInitializeEnemy(Row, FWaveDifficultyValues()) && EnemyA->MarkEnemyCombatReady());
		TestFalse(TEXT("이전 A Focus는 새 생명에 적용되지 않음"), Controller->CaptureFocusTarget().IsSet());
		TestTrue(TEXT("새 A 생명은 명시 재선택 가능"), Controller->SetFocusTarget(EnemyA).IsSet());
		Manager.SelectPetSlot(1);
		const auto Stale = Manager.DispatchSelected(Attack);
		TestTrue(TEXT("풀 재사용 전 공격 스냅샷은 TargetLost"), Stale.Num() == 1 && Stale[0].Result.Reason == EPetCommandReason::TargetLost);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetCommandReentrantDispatchTest, "BornToEndure.Pet.CommandDispatch.T02e", TestFlags)

bool FPetCommandReentrantDispatchTest::RunTest(const FString& Parameters)
{
	FPetDispatchFixture Fixture;
	if (!TestTrue(TEXT("격리 월드 준비"), Fixture.Initialize()))
	{
		return false;
	}
	UPetManagerComponent& Manager = *Fixture.Manager;
	APetCompanionCharacter* Pets[4]{};
	for (APetCompanionCharacter*& Pet : Pets)
	{
		Pet = Fixture.SpawnPet();
		if (!TestNotNull(TEXT("편성 Pet 등록"), Pet))
		{
			return false;
		}
	}
	ABaseEnemyCharacter* Enemy = Fixture.SpawnEnemy(FVector(300.f, 0.f, 100.f));
	if (!TestNotNull(TEXT("새 Attack의 대상"), Enemy))
	{
		return false;
	}

	Manager.SelectAllPetSlots();
	for (const EPetCommandKind LatestKind : { EPetCommandKind::Reset, EPetCommandKind::Attack })
	{
		FPetCommand Latest = MakeCommand(LatestKind);
		Latest.Enemy = FCombatTargetRef::Capture(Enemy);
		bool bReentered = false;
		TArray<FPetCommandDispatchResult> NewResults;
		const FDelegateHandle Handle = Pets[0]->OnPetCommandResults.AddLambda([&](const TArray<FPetCommandResult>&)
		{
			if (!bReentered)
			{
				bReentered = true;
				NewResults = Manager.DispatchSelected(Latest);
			}
		});
		const auto OldResults = Manager.DispatchSelected(MakeCommand(EPetCommandKind::Recall));
		Pets[0]->OnPetCommandResults.Remove(Handle);

		if (!TestEqual(TEXT("이전 배분 결과 수"), OldResults.Num(), 4)
			|| !TestEqual(TEXT("신규 배분 결과 수"), NewResults.Num(), 4))
		{
			return false;
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FPetCommandState& State = FPetCommandDispatchTestAccess::State(*Pets[Index]);
			TestTrue(TEXT("새 수신 결과 및 순번 유지"), NewResults[Index].Result.Outcome == EPetCommandOutcome::Accepted
				&& State.LastSeenSequence == NewResults[Index].Result.OrderSequence
				&& State.LastSeenSequence > OldResults[Index].Result.OrderSequence);
			if (Index > 0)
			{
				TestTrue(TEXT("재개한 이전 배분은 Stale"), OldResults[Index].Result.Reason == EPetCommandReason::Stale);
			}
			TestTrue(TEXT("이전 Recall이 다시 시작되지 않음"), LatestKind == EPetCommandKind::Reset
				? !State.Active.IsSet() : State.Active.IsSet() && State.Active->Command.Kind == LatestKind);
		}
	}
	return !HasAnyErrors();
}

#endif
