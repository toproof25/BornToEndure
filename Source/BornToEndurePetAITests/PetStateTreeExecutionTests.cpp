/**
 * @file PetStateTreeExecutionTests.cpp
 * @brief P03 단일 StateTree Brain, 선로딩 실패, 동일 Leaf 실행 키 교체 및 4마리 Instance Data 격리를 검증합니다.
 */
#include "Misc/AutomationTest.h"

#include "AI/Pet/PetCommandPolicy.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetManagerComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Containers/Ticker.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Misc/ScopeExit.h"
#include "PetAIWorldScenario.h"
#include "StateTree.h"
#include "StateTreeTransitionProbeTask.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	constexpr EAutomationTestFlags P03TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** 격리 게임 월드·무기 DT·BT/ST DA를 준비하고 종료 시 전부 회수하는 P03 공통 Fixture입니다. */
	struct FPetP03WorldFixture
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		APawn* OwnerPawn = nullptr;
		UPetManagerComponent* Manager = nullptr;
		UClass* PetClass = nullptr;
		TStrongObjectPtr<UPetBaseDataAsset> BTData;
		TStrongObjectPtr<UPetBaseDataAsset> STData;
		TStrongObjectPtr<UStateTree> ProbeStateTree;
		TStrongObjectPtr<UDataTable> WeaponTable;
		TStrongObjectPtr<UPetFireWeaponItemDataAsset> WeaponFixture;
		TSubclassOf<class ABaseProjectile> ProjectileClass;

		bool Initialize(FString& OutError, bool bPreferSavedProbeAsset = true)
		{
			FPetSTProbeRegistry::ResetAll();

			GameInstance = NewObject<UGameInstance>(GEngine);
			if (!GameInstance)
			{
				OutError = TEXT("UGameInstance 생성 실패");
				return false;
			}
			GameInstance->AddToRoot();
			GameInstance->InitializeStandalone();
			World = GameInstance->GetWorld();
			const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
			if (!World || !World->SetGameMode(URL))
			{
				OutError = TEXT("격리 World GameMode 설정 실패");
				return false;
			}
			World->CreateAISystem();
			World->InitializeActorsForPlay(URL);
			World->BeginPlay();

			UDataTable* SourceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
			UItemPoolSubsystem* Items = GameInstance->GetSubsystem<UItemPoolSubsystem>();
			PetClass = LoadClass<APetCompanionCharacter>(nullptr,
				TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
			UPetBaseDataAsset* SourcePetData = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
			if (!SourceTable || !Items || !PetClass || !SourcePetData)
			{
				OutError = TEXT("필수 테스트 기준 에셋 로드 실패");
				return false;
			}

			// 효과 없는 동기 장착용 무기 Fixture 설치
			WeaponTable.Reset(DuplicateObject<UDataTable>(SourceTable, GameInstance));
			WeaponFixture = InstallEffectlessWeaponFixture(*WeaponTable, SourcePetData->StartWeaponID);
			if (!WeaponFixture.IsValid())
			{
				OutError = TEXT("동기 장착용 무기 사본 설치 실패");
				return false;
			}
			ProjectileClass = WeaponFixture->ProjectileClass;
			Items->InitializeItemPoolSubsystem(WeaponTable.Get(), 1);

			// Probe StateTree 로드 또는 메모리 컴파일
			UStateTree* LoadedProbe = bPreferSavedProbeAsset
				? LoadObject<UStateTree>(nullptr, TEXT("/Game/Tests/PetAI/ST_PetTransitionProbe.ST_PetTransitionProbe"))
				: nullptr;
			if (!IsValid(LoadedProbe) || !LoadedProbe->IsReadyToRun())
			{
				LoadedProbe = FPetAITestAssetBuilder::BuildCompiledTransitionProbeStateTree(GetTransientPackage(), TEXT("ST_PetTransitionProbe_Transient"), OutError);
				if (!LoadedProbe)
				{
					return false;
				}
			}
			ProbeStateTree.Reset(LoadedProbe);

			// 생산 DA와 분리된 복제본에서 BT와 StateTree 공존 검증
			BTData.Reset(DuplicateObject<UPetBaseDataAsset>(SourcePetData, GetTransientPackage()));
			BTData->AIExecutorType = EPetAIExecutorType::BehaviorTree;
			BTData->StateTree.Reset();
			BTData->BehaviorTree = TSoftObjectPtr<UBehaviorTree>(FSoftObjectPath(TEXT("/Game/AI/Pet/BT_Pet.BT_Pet")));

			UPetBaseDataAsset* PilotCopy = DuplicateObject<UPetBaseDataAsset>(SourcePetData, GetTransientPackage());
			PilotCopy->AIExecutorType = EPetAIExecutorType::StateTree;
			PilotCopy->StateTree = ProbeStateTree.Get();
			PilotCopy->BehaviorTree.Reset();
			STData.Reset(PilotCopy);

			OwnerPawn = World->SpawnActor<APawn>();
			if (!OwnerPawn)
			{
				OutError = TEXT("OwnerPawn 스폰 실패");
				return false;
			}

			Manager = NewObject<UPetManagerComponent>(OwnerPawn);
			OwnerPawn->AddInstanceComponent(Manager);
			Manager->RegisterComponent();
			Manager->DefaultPetClass = PetClass;
			return true;
		}

		void TickWorld(int32 Steps = 2, float DeltaSeconds = 0.05f) const
		{
			if (!World)
			{
				return;
			}
			for (int32 Index = 0; Index < Steps; ++Index)
			{
				// TickTaskManager는 동일 GFrameCounter의 컴포넌트 재틱을 건너뛰므로 프레임 카운터 진행
				++GFrameCounter;
				World->Tick(LEVELTICK_All, DeltaSeconds);
				FTSTicker::GetCoreTicker().Tick(DeltaSeconds);
			}
		}

		void Shutdown()
		{
			FPetSTProbeRegistry::ResetAll();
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
			OwnerPawn = nullptr;
			Manager = nullptr;
			BTData.Reset();
			STData.Reset();
			ProbeStateTree.Reset();
			WeaponTable.Reset();
			WeaponFixture.Reset();
		}

		~FPetP03WorldFixture()
		{
			Shutdown();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03SetupAssetsCommand, "BornToEndure.Pet.P03.SetupAssets", P03TestFlags)

bool FPetP03SetupAssetsCommand::RunTest(const FString& Parameters)
{
	FString Error;
	const bool bCreated = FPetAITestAssetBuilder::CreateAndSaveP03TestAssets(Error);
	TestTrue(FString::Printf(TEXT("P03 시험 에셋 생성·컴파일·저장: %s"), *Error), bCreated);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03T03aCoexistenceTest, "BornToEndure.Pet.P03.T03a.BTSTCoexistence", P03TestFlags)

bool FPetP03T03aCoexistenceTest::RunTest(const FString& Parameters)
{
	FPetP03WorldFixture Fixture;
	FString InitError;
	if (!TestTrue(FString::Printf(TEXT("Fixture 초기화: %s"), *InitError), Fixture.Initialize(InitError)))
	{
		return false;
	}

	// 동일 월드에서 기존 BT DA와 시험 ST DA 공존 스폰
	APetCompanionCharacter* BTPet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.BTData.Get());
	APetCompanionCharacter* STPet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.STData.Get());
	if (!TestNotNull(TEXT("BT Pet"), BTPet) || !TestNotNull(TEXT("ST Pet"), STPet))
	{
		return false;
	}

	APetCompanionAIController* BTAI = Cast<APetCompanionAIController>(BTPet->GetController());
	APetCompanionAIController* STAI = Cast<APetCompanionAIController>(STPet->GetController());
	if (!TestNotNull(TEXT("BT AI"), BTAI) || !TestNotNull(TEXT("ST AI"), STAI))
	{
		return false;
	}

	// BT는 기존 Brain·BB 유지, ST는 단일 StateTreeAIComponent 실행
	TestTrue(TEXT("BT Brain 실행"), BTAI->GetBrainComponent() && BTAI->GetBrainComponent()->IsRunning());
	TestNull(TEXT("BT Controller는 ST 컴포넌트 미생성"), BTAI->GetStateTreeAIComponent());
	TestTrue(TEXT("ST Brain은 StateTreeAIComponent"), Cast<UStateTreeAIComponent>(STAI->GetBrainComponent()) != nullptr);
	TestTrue(TEXT("ST Brain 실행"), STAI->GetBrainComponent()->IsRunning());
	TestNull(TEXT("ST Pet은 BB OwnerActor 미요구"), STAI->GetBlackboardComponent());

	// 준비 전 지연 Owner 공급 및 재호출 중복 방지 검증
	FActorSpawnParameters DelayedParams;
	DelayedParams.Owner = Fixture.OwnerPawn;
	DelayedParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APetCompanionCharacter* DelayedSTPet = Fixture.World->SpawnActor<APetCompanionCharacter>(
		Fixture.PetClass, FVector(200.f, 0.f, 0.f), FRotator::ZeroRotator, DelayedParams);
	if (!TestNotNull(TEXT("지연 ST Pet"), DelayedSTPet))
	{
		return false;
	}

	APetCompanionAIController* DelayedAI = Cast<APetCompanionAIController>(DelayedSTPet->GetController());
	if (!TestNotNull(TEXT("지연 ST AI"), DelayedAI))
	{
		return false;
	}
	TestTrue(TEXT("준비 전 Brain 미실행"), !DelayedAI->GetBrainComponent() || !DelayedAI->GetBrainComponent()->IsRunning());

	const FGuid DelayedId = FGuid::NewGuid();
	TestTrue(TEXT("Owner 없는 ST 데이터 준비"), DelayedSTPet->TryInitializePet(TEXT("Pet_01"), Fixture.STData.Get(), nullptr, DelayedId));
	TestFalse(TEXT("Owner 미공급 대기"), DelayedSTPet->IsPetReady());
	TestTrue(TEXT("Owner 공급 전 Brain 미실행"), !DelayedAI->GetBrainComponent() || !DelayedAI->GetBrainComponent()->IsRunning());

	DelayedSTPet->SetFollowOwner(Fixture.OwnerPawn);
	TestTrue(TEXT("Owner 공급 후 ST 시작"), DelayedAI->TryStartPetAI());
	TestTrue(TEXT("Owner 공급 후 ST 실행 중"), DelayedAI->GetBrainComponent() && DelayedAI->GetBrainComponent()->IsRunning());

	const uint64 GenBeforeReuse = DelayedAI->GetPossessGeneration();
	TestTrue(TEXT("재호출 중복 0"), DelayedAI->TryStartPetAI());
	TestEqual(TEXT("재호출 세대 불변"), DelayedAI->GetPossessGeneration(), GenBeforeReuse);

	// UnPossess -> 재소유 후 구세대 이벤트 무효 검증
	DelayedAI->UnPossess();
	TestFalse(TEXT("UnPossess 후 Brain 정지"), DelayedAI->GetBrainComponent() && DelayedAI->GetBrainComponent()->IsRunning());
	TestTrue(TEXT("UnPossess 세대 증가"), DelayedAI->GetPossessGeneration() > GenBeforeReuse);

	DelayedAI->Possess(DelayedSTPet);
	TestTrue(TEXT("재소유 후 ST 재시작"), DelayedAI->GetBrainComponent() && DelayedAI->GetBrainComponent()->IsRunning());
	TestFalse(TEXT("구세대 재평가 이벤트 거부"), DelayedAI->RequestStateTreeReevaluation(GetPetAIReevaluateEventTag(), GenBeforeReuse));

	DelayedSTPet->Destroy();
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03T03cPreloadFailureTest, "BornToEndure.Pet.P03.T03c.PreloadFailure", P03TestFlags)

bool FPetP03T03cPreloadFailureTest::RunTest(const FString& Parameters)
{
	const TSharedRef<FPetP03WorldFixture> Fixture = MakeShared<FPetP03WorldFixture>();
	FString InitError;
	if (!TestTrue(FString::Printf(TEXT("Fixture 초기화: %s"), *InitError), Fixture->Initialize(InitError)))
	{
		return false;
	}

	struct FAsyncFailureState
	{
		int32 AddedCount = 0;
		bool bBTAsyncDone = false;
		bool bSTAsyncDone = false;
		APetCompanionCharacter* BTAsyncResult = nullptr;
		APetCompanionCharacter* STAsyncResult = nullptr;
		TStrongObjectPtr<UPetBaseDataAsset> MissingBTData;
		TStrongObjectPtr<UPetBaseDataAsset> MissingSTData;
		double Deadline = 0.0;
	};
	const TSharedRef<FAsyncFailureState> State = MakeShared<FAsyncFailureState>();
	State->Deadline = FPlatformTime::Seconds() + 10.0;

	Fixture->Manager->OnPetAdded.AddLambda([State](UPetManagerComponent*) { ++State->AddedCount; });

	// 누락된 구형 BT DA와 누락된 신형 ST DA 메모리 사본 준비
	UPetBaseDataAsset* MissingBT = DuplicateObject<UPetBaseDataAsset>(Fixture->BTData.Get(), GetTransientPackage());
	MissingBT->AIExecutorType = EPetAIExecutorType::BehaviorTree;
	MissingBT->BehaviorTree.Reset();
	State->MissingBTData.Reset(MissingBT);

	UPetBaseDataAsset* MissingST = DuplicateObject<UPetBaseDataAsset>(Fixture->STData.Get(), GetTransientPackage());
	MissingST->AIExecutorType = EPetAIExecutorType::StateTree;
	MissingST->StateTree.Reset();
	State->MissingSTData.Reset(MissingST);

	// 1. 동기 실패 검증
	TestNull(TEXT("BT 누락 동기 생성 실패"), Fixture->Manager->SpawnAndAddPet(TEXT("Pet_01"), MissingBT));
	TestNull(TEXT("ST 누락 동기 생성 실패"), Fixture->Manager->SpawnAndAddPet(TEXT("Pet_01"), MissingST));

	// 2. 비동기 실패 요청 접수 (실제 엔진 틱으로 StreamableManager 완료 대기)
	const FGuid BTReqId = Fixture->Manager->RequestSpawnAndAddPet(TEXT("Pet_01"), MissingBT,
		[State](FGuid, APetCompanionCharacter* Pet)
		{
			State->BTAsyncResult = Pet;
			State->bBTAsyncDone = true;
		});
	TestTrue(TEXT("BT 누락 비동기 요청 접수"), BTReqId.IsValid());

	const FGuid STReqId = Fixture->Manager->RequestSpawnAndAddPet(TEXT("Pet_01"), MissingST,
		[State](FGuid, APetCompanionCharacter* Pet)
		{
			State->STAsyncResult = Pet;
			State->bSTAsyncDone = true;
		});
	TestTrue(TEXT("ST 누락 비동기 요청 접수"), STReqId.IsValid());

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, State]()
	{
		if (!State->bBTAsyncDone || !State->bSTAsyncDone)
		{
			if (FPlatformTime::Seconds() < State->Deadline)
			{
				return false;
			}
			AddError(TEXT("T03c 비동기 실패 완료 대기 시간 초과"));
			return true;
		}

		UObjectPoolSubsystem* Pool = Fixture->World->GetSubsystem<UObjectPoolSubsystem>();
		TestNull(TEXT("BT 누락 비동기 결과 null"), State->BTAsyncResult);
		TestNull(TEXT("ST 누락 비동기 결과 null"), State->STAsyncResult);
		TestEqual(TEXT("실패 후 보유 Pet 0"), Fixture->Manager->GetPetCount(), 0);
		TestEqual(TEXT("실패 후 Added 0"), State->AddedCount, 0);
		if (TestNotNull(TEXT("Pool subsystem"), Pool))
		{
			TestEqual(TEXT("실패 후 무기 풀 사용량 0"), Pool->GetPoolUseCount(Fixture->ProjectileClass), 0);
		}

		// 예약 회수 확인: 정상 ST Pet 4마리 모두 슬롯 점유 가능
		for (int32 SlotIdx = 0; SlotIdx < 4; ++SlotIdx)
		{
			TestNotNull(FString::Printf(TEXT("예약 회수 후 슬롯 %d 스폰"), SlotIdx + 1),
				Fixture->Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture->STData.Get()));
		}
		TestEqual(TEXT("정상 4슬롯 점유"), Fixture->Manager->GetPetCount(), 4);
		return true;
	}));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03T03dBrainOwnershipTest, "BornToEndure.Pet.P03.T03d.BrainOwnershipLifecycle", P03TestFlags)

bool FPetP03T03dBrainOwnershipTest::RunTest(const FString& Parameters)
{
	FPetP03WorldFixture Fixture;
	FString InitError;
	if (!TestTrue(FString::Printf(TEXT("Fixture 초기화: %s"), *InitError), Fixture.Initialize(InitError)))
	{
		return false;
	}

	APetCompanionCharacter* STPet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.STData.Get());
	APetCompanionCharacter* BTPet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.BTData.Get());
	if (!TestNotNull(TEXT("ST Pet"), STPet) || !TestNotNull(TEXT("BT Pet"), BTPet))
	{
		return false;
	}

	APetCompanionAIController* STAI = Cast<APetCompanionAIController>(STPet->GetController());
	APetCompanionAIController* BTAI = Cast<APetCompanionAIController>(BTPet->GetController());
	if (!TestNotNull(TEXT("ST AI"), STAI) || !TestNotNull(TEXT("BT AI"), BTAI))
	{
		return false;
	}

	// 동일 Controller 클래스 확인 및 단일 활성 Brain 확인
	TestEqual(TEXT("동일 AIController 클래스 사용"), STAI->GetClass(), BTAI->GetClass());
	UStateTreeAIComponent* STBrain = Cast<UStateTreeAIComponent>(STAI->GetBrainComponent());
	TestNotNull(TEXT("GetBrainComponent가 ST 반환"), STBrain);
	TestEqual(TEXT("ST Brain의 AIOwner가 Controller"), STBrain->GetAIOwner(), static_cast<AAIController*>(STAI));

	// ST Pet에서 SetAndRunBehaviorTree 호출 거부 및 BT/ST 동시 실행 0 확인
	UBehaviorTree* LegacyBT = Fixture.BTData->BehaviorTree.LoadSynchronous();
	STAI->SetAndRunBehaviorTree(LegacyBT);
	TestEqual(TEXT("BT 강제 실행 거부 후 Brain 유지"), STAI->GetBrainComponent(), static_cast<UBrainComponent*>(STBrain));
	TestTrue(TEXT("ST Brain 실행 유지"), STBrain->IsRunning());

	int32 RunningBrainCount = 0;
	TArray<UBrainComponent*> AllBrains;
	STAI->GetComponents<UBrainComponent>(AllBrains);
	for (const UBrainComponent* Brain : AllBrains)
	{
		if (Brain && Brain->IsRunning())
		{
			++RunningBrainCount;
		}
	}
	TestEqual(TEXT("Controller당 실행 Brain 최대 1개"), RunningBrainCount, 1);

	// Stop -> UnPossess -> 재소유 -> EndPlay 수명 검증
	const uint64 GenBeforeStop = STAI->GetPossessGeneration();
	STAI->StopForDowned();
	TestFalse(TEXT("StopForDowned 후 Brain 정지"), STBrain->IsRunning());

	STAI->UnPossess();
	STAI->Possess(STPet);
	TestTrue(TEXT("재소유 후 ST 재가동"), STBrain->IsRunning());
	TestFalse(TEXT("이전 세대 키 설정 거부"), STAI->SetDesiredExecutionKey(FPetAIExecutionKey{ EPetAIAction::ProbeA }, GenBeforeStop));

	Fixture.Manager->RemovePet(STPet);
	TestFalse(TEXT("제거 후 ST Brain 미실행"), STBrain->IsRunning());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03T03eEventAndSameLeafTest, "BornToEndure.Pet.P03.T03e.EventAndSameLeaf", P03TestFlags)

bool FPetP03T03eEventAndSameLeafTest::RunTest(const FString& Parameters)
{
	FPetP03WorldFixture Fixture;
	FString InitError;
	if (!TestTrue(FString::Printf(TEXT("Fixture 초기화: %s"), *InitError), Fixture.Initialize(InitError)))
	{
		return false;
	}

	APetCompanionCharacter* Pet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.STData.Get());
	if (!TestNotNull(TEXT("ST Pet"), Pet))
	{
		return false;
	}

	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!TestNotNull(TEXT("ST AI"), AI))
	{
		return false;
	}

	Fixture.TickWorld();
	const uint64 PossessGen = AI->GetPossessGeneration();
	const uint64 LifeGen = Pet->GetCommandState().LifeGeneration;
	TestEqual(TEXT("초기 상태는 Idle"), AI->GetActiveExecutionKey().Action, EPetAIAction::Idle);
	TestEqual(TEXT("초기 Probe 진입 0"), FPetSTProbeRegistry::GetRecord(AI).EnterCount, 0);

	// 1. Idle -> ProbeA 전환
	FPetAIExecutionKey KeyA1;
	KeyA1.Action = EPetAIAction::ProbeA;
	KeyA1.OrderSequence = 10;
	KeyA1.LifeGeneration = LifeGen;
	KeyA1.ActionGeneration = 1;
	KeyA1.DestinationRevision = 1;
	TestTrue(TEXT("ProbeA 키1 설정"), AI->SetDesiredExecutionKey(KeyA1, PossessGen));
	Fixture.TickWorld();

	FPetSTProbeControllerRecord Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("ProbeA 진입 1회"), Rec.EnterCount, 1);
	TestEqual(TEXT("ProbeA 종료 0회"), Rec.ExitCount, 0);
	TestTrue(TEXT("활성 키가 KeyA1"), AI->GetActiveExecutionKey() == KeyA1);
	const uint64 FirstToken = Rec.ActiveTokenId;
	TestTrue(TEXT("토큰 발급됨"), FirstToken != 0);

	// 2. 동일 키 중복 환경 이벤트 3회 발송 -> 재시작 0회
	for (int32 Count = 0; Count < 3; ++Count)
	{
		TestTrue(TEXT("동일 키 재평가 이벤트 전송"), AI->RequestStateTreeReevaluation(GetPetAIReevaluateEventTag(), PossessGen));
		Fixture.TickWorld();
	}
	Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("동일 키 중복 이벤트 재진입 0"), Rec.EnterCount, 1);
	TestEqual(TEXT("동일 키 중복 이벤트 종료 0"), Rec.ExitCount, 0);
	TestEqual(TEXT("동일 키 토큰 유지"), Rec.ActiveTokenId, FirstToken);

	// 3. 동일 Leaf(ProbeA)에서 목적지/순번 키 변경 -> 1회 Exit + 1회 Enter 교체
	FPetAIExecutionKey KeyA2 = KeyA1;
	KeyA2.OrderSequence = 11;
	KeyA2.ActionGeneration = 2;
	KeyA2.DestinationRevision = 2;
	TestTrue(TEXT("동일 Leaf 키2 설정"), AI->SetDesiredExecutionKey(KeyA2, PossessGen));
	Fixture.TickWorld();

	Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("동일 Leaf 교체 진입 2회"), Rec.EnterCount, 2);
	TestEqual(TEXT("동일 Leaf 교체 이전 종료 1회"), Rec.ExitCount, 1);
	TestEqual(TEXT("이전 토큰 정확히 취소됨"), Rec.LastExitedTokenId, FirstToken);
	TestTrue(TEXT("새 토큰 발급됨"), Rec.ActiveTokenId != 0 && Rec.ActiveTokenId != FirstToken);
	TestTrue(TEXT("활성 키가 KeyA2"), AI->GetActiveExecutionKey() == KeyA2);

	// 4. ProbeA -> ProbeB 다른 Leaf 전환
	FPetAIExecutionKey KeyB;
	KeyB.Action = EPetAIAction::ProbeB;
	KeyB.OrderSequence = 12;
	KeyB.LifeGeneration = LifeGen;
	KeyB.ActionGeneration = 3;
	TestTrue(TEXT("ProbeB 키 설정"), AI->SetDesiredExecutionKey(KeyB, PossessGen));
	Fixture.TickWorld();

	Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("ProbeB 진입 3회"), Rec.EnterCount, 3);
	TestEqual(TEXT("ProbeA 종료 2회"), Rec.ExitCount, 2);
	TestEqual(TEXT("ProbeB 액션 확인"), Rec.LastEnteredAction, EPetAIAction::ProbeB);
	TestTrue(TEXT("활성 키가 KeyB"), AI->GetActiveExecutionKey() == KeyB);

	// 5. ProbeB Tick Succeeded 주입 -> OnStateCompleted로 Idle 복귀
	FPetSTProbeRegistry::InjectTickStatus(AI, EStateTreeRunStatus::Succeeded, true);
	Fixture.TickWorld();

	Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("Succeeded 완료 기록"), Rec.LastCompletionStatus, EStateTreeRunStatus::Succeeded);
	TestEqual(TEXT("Succeeded 후 ProbeB 종료"), Rec.ExitCount, 3);
	TestEqual(TEXT("완료 후 Idle 복귀"), AI->GetActiveExecutionKey().Action, EPetAIAction::Idle);

	// 6. ProbeA 조기 Failed 주입 -> OnStateCompleted로 Idle 복귀
	FPetSTProbeRegistry::InjectEnterStatus(AI, EStateTreeRunStatus::Failed, true);
	FPetAIExecutionKey KeyFail;
	KeyFail.Action = EPetAIAction::ProbeA;
	KeyFail.OrderSequence = 13;
	KeyFail.LifeGeneration = LifeGen;
	KeyFail.ActionGeneration = 4;
	TestTrue(TEXT("실패 주입용 ProbeA 키 설정"), AI->SetDesiredExecutionKey(KeyFail, PossessGen));
	Fixture.TickWorld();

	Rec = FPetSTProbeRegistry::GetRecord(AI);
	TestEqual(TEXT("Failed 완료 기록"), Rec.LastCompletionStatus, EStateTreeRunStatus::Failed);
	TestEqual(TEXT("실패 후 Idle 복귀"), AI->GetActiveExecutionKey().Action, EPetAIAction::Idle);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP03T03fFourPetIsolationTest, "BornToEndure.Pet.P03.T03f.FourPetInstanceDataIsolation", P03TestFlags)

bool FPetP03T03fFourPetIsolationTest::RunTest(const FString& Parameters)
{
	FPetP03WorldFixture Fixture;
	FString InitError;
	if (!TestTrue(FString::Printf(TEXT("Fixture 초기화: %s"), *InitError), Fixture.Initialize(InitError)))
	{
		return false;
	}

	TArray<APetCompanionCharacter*> Pets;
	TArray<APetCompanionAIController*> Controllers;
	TArray<uint64> InitialTokens;

	// 동일 ST 에셋을 공유하는 4마리 Pet 생성 및 각자 ProbeA 진입
	for (int32 Index = 0; Index < 4; ++Index)
	{
		APetCompanionCharacter* Pet = Fixture.Manager->SpawnAndAddPet(TEXT("Pet_01"), Fixture.STData.Get());
		if (!TestNotNull(FString::Printf(TEXT("Pet %d"), Index), Pet))
		{
			return false;
		}

		APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
		if (!TestNotNull(FString::Printf(TEXT("AI %d"), Index), AI))
		{
			return false;
		}

		Pets.Add(Pet);
		Controllers.Add(AI);

		FPetAIExecutionKey Key;
		Key.Action = EPetAIAction::ProbeA;
		Key.OrderSequence = static_cast<uint64>(100 + Index);
		Key.LifeGeneration = Pet->GetCommandState().LifeGeneration;
		Key.ActionGeneration = 1;
		Key.DestinationRevision = 1;
		TestTrue(FString::Printf(TEXT("Pet %d 초기 ProbeA"), Index), AI->SetDesiredExecutionKey(Key, AI->GetPossessGeneration()));
	}

	Fixture.TickWorld();

	TSet<uint64> UniqueTokens;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FPetSTProbeControllerRecord Rec = FPetSTProbeRegistry::GetRecord(Controllers[Index]);
		TestEqual(FString::Printf(TEXT("Pet %d 초기 진입 1"), Index), Rec.EnterCount, 1);
		TestTrue(FString::Printf(TEXT("Pet %d 고유 토큰"), Index), Rec.ActiveTokenId != 0 && !UniqueTokens.Contains(Rec.ActiveTokenId));
		UniqueTokens.Add(Rec.ActiveTokenId);
		InitialTokens.Add(Rec.ActiveTokenId);
	}

	// 두 Pawn(0, 1)만 키 교체 -> 나머지 두 Pawn(2, 3)은 무영향
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FPetAIExecutionKey UpdatedKey = Controllers[Index]->GetDesiredExecutionKey();
		UpdatedKey.ActionGeneration = 2;
		UpdatedKey.DestinationRevision = 2;
		TestTrue(FString::Printf(TEXT("Pet %d 키 교체"), Index),
			Controllers[Index]->SetDesiredExecutionKey(UpdatedKey, Controllers[Index]->GetPossessGeneration()));
	}
	Fixture.TickWorld();

	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FPetSTProbeControllerRecord Rec = FPetSTProbeRegistry::GetRecord(Controllers[Index]);
		TestEqual(FString::Printf(TEXT("교체 Pet %d 진입 2"), Index), Rec.EnterCount, 2);
		TestEqual(FString::Printf(TEXT("교체 Pet %d 종료 1"), Index), Rec.ExitCount, 1);
		TestEqual(FString::Printf(TEXT("교체 Pet %d 이전 토큰 정리"), Index), Rec.LastExitedTokenId, InitialTokens[Index]);
	}
	for (int32 Index = 2; Index < 4; ++Index)
	{
		const FPetSTProbeControllerRecord Rec = FPetSTProbeRegistry::GetRecord(Controllers[Index]);
		TestEqual(FString::Printf(TEXT("유지 Pet %d 진입 1 유지"), Index), Rec.EnterCount, 1);
		TestEqual(FString::Printf(TEXT("유지 Pet %d 종료 0 유지"), Index), Rec.ExitCount, 0);
		TestEqual(FString::Printf(TEXT("유지 Pet %d 토큰 불변"), Index), Rec.ActiveTokenId, InitialTokens[Index]);
	}

	// Pet 2 UnPossess -> 재소유 후 이전 소유 세대 이벤트 발행 시 새 세대 오염 0
	APetCompanionAIController* AI2 = Controllers[2];
	const uint64 OldGen2 = AI2->GetPossessGeneration();
	AI2->UnPossess();
	TestEqual(TEXT("Pet 2 UnPossess 종료 기록"), FPetSTProbeRegistry::GetRecord(AI2).ExitCount, 1);
	TestEqual(TEXT("Pet 2 활성 토큰 해제"), FPetSTProbeRegistry::GetRecord(AI2).ActiveTokenId, static_cast<uint64>(0));

	AI2->Possess(Pets[2]);
	Fixture.TickWorld();
	TestEqual(TEXT("Pet 2 재소유 후 Idle"), AI2->GetActiveExecutionKey().Action, EPetAIAction::Idle);

	FPetAIExecutionKey StaleKey;
	StaleKey.Action = EPetAIAction::ProbeB;
	StaleKey.OrderSequence = 999;
	StaleKey.LifeGeneration = Pets[2]->GetCommandState().LifeGeneration;
	StaleKey.ActionGeneration = 99;
	TestFalse(TEXT("Pet 2 구세대 키 교체 거부"), AI2->SetDesiredExecutionKey(StaleKey, OldGen2));
	TestFalse(TEXT("Pet 2 구세대 이벤트 거부"), AI2->RequestStateTreeReevaluation(GetPetAIReevaluateEventTag(), OldGen2));
	Fixture.TickWorld();

	TestEqual(TEXT("Pet 2 새 세대 오염 0 (Idle 유지)"), AI2->GetActiveExecutionKey().Action, EPetAIAction::Idle);
	TestEqual(TEXT("Pet 3 무영향 유지"), FPetSTProbeRegistry::GetRecord(Controllers[3]).ActiveTokenId, InitialTokens[3]);

	return !HasAnyErrors();
}
