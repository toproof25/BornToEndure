/**
 * @file PetAIDirectCommandTests.cpp
 * @brief P07 Guard NavUnavailable 1-batch 백오프 및 2마리 Pet 직접 상호작용 수명·예약·취소·펜싱을 검증합니다.
 */
#include "Misc/AutomationTest.h"

#include "AI/Pet/PetCommandPolicy.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Components/CapsuleComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DamageEvents.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PetAIWorldScenario.h"
#include "PetTestInteractionTarget.h"
#include "StateTree.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags P07TestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const TCHAR* P07PilotDataPath = TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot");

	/** 격리 월드에서 다중 StateTree Pilot Pet과 시험 대상을 관리하는 P07 픽스처입니다. */
	struct FP07IsolatedWorldFixture
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		TWeakObjectPtr<APawn> OwnerPawn;
		TWeakObjectPtr<UPetManagerComponent> Manager;
		TArray<TWeakObjectPtr<APetCompanionCharacter>> Pets;
		TArray<TWeakObjectPtr<AActor>> ExtraActors;
		TStrongObjectPtr<UPetBaseDataAsset> PilotCopy;
		TStrongObjectPtr<UStateTree> RuntimeTree;
		TStrongObjectPtr<UDataTable> TempWeaponTable;
		TStrongObjectPtr<UPetFireWeaponItemDataAsset> TempWeaponData;

		~FP07IsolatedWorldFixture()
		{
			Shutdown();
		}

		bool Initialize(FString& OutError)
		{
			UPetBaseDataAsset* SourcePilot = LoadObject<UPetBaseDataAsset>(nullptr, P07PilotDataPath);
			if (!IsValid(SourcePilot) || !SourcePilot->UsesStateTreeExecutor())
			{
				OutError = TEXT("DA_Pet_AI_Pilot 로드 실패 또는 StateTree 실행기 미설정");
				return false;
			}

			GameInstance = NewObject<UGameInstance>(GEngine);
			if (!GameInstance)
			{
				OutError = TEXT("격리 GameInstance 생성 실패");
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

			UItemPoolSubsystem* Pool = GameInstance->GetSubsystem<UItemPoolSubsystem>();
			UDataTable* SourceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
			UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
				TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
			if (!Pool || !SourceTable || !PetClass)
			{
				OutError = TEXT("필수 무기 테이블 또는 Pet BP 로드 실패");
				return false;
			}

			PilotCopy.Reset(DuplicateObject<UPetBaseDataAsset>(SourcePilot, GetTransientPackage()));
			RuntimeTree.Reset(FPetAITestAssetBuilder::BuildCompiledRuntimeStateTree(
				GetTransientPackage(), TEXT("P07_InMemoryRuntimeST"), OutError));
			if (!PilotCopy.IsValid() || !RuntimeTree.IsValid())
			{
				return false;
			}
			PilotCopy->StateTree = RuntimeTree.Get();
			PilotCopy->DefaultActiveSkill.Reset();

			TempWeaponTable.Reset(DuplicateObject<UDataTable>(SourceTable, GameInstance));
			if (!TempWeaponTable.IsValid())
			{
				OutError = TEXT("DT_WeaponItem 복제 실패");
				return false;
			}
			if (FWeaponItemDataRow* Row = TempWeaponTable->FindRow<FWeaponItemDataRow>(PilotCopy->StartWeaponID, TEXT("P07Fixture")))
			{
				if (UPetFireWeaponItemDataAsset* SourceWeapon = Cast<UPetFireWeaponItemDataAsset>(Row->WeaponItemDataAsset.LoadSynchronous()))
				{
					TempWeaponData.Reset(DuplicateObject<UPetFireWeaponItemDataAsset>(SourceWeapon, GetTransientPackage()));
					TempWeaponData->OnHitEffects.Reset();
					Row->WeaponItemDataAsset = TempWeaponData.Get();
				}
			}
			Pool->InitializeItemPoolSubsystem(TempWeaponTable.Get(), 1);

			FActorSpawnParameters OwnerParams;
			OwnerParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APawn* SpawnedOwner = World->SpawnActor<APawn>(
				APawn::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, OwnerParams);
			if (!SpawnedOwner)
			{
				OutError = TEXT("OwnerPawn 스폰 실패");
				return false;
			}
			USceneComponent* Root = NewObject<USceneComponent>(SpawnedOwner);
			SpawnedOwner->AddInstanceComponent(Root);
			SpawnedOwner->SetRootComponent(Root);
			Root->RegisterComponent();
			SpawnedOwner->SetActorLocation(FVector(0.f, 0.f, 100.f));

			UPetManagerComponent* SpawnedManager = NewObject<UPetManagerComponent>(SpawnedOwner);
			SpawnedOwner->AddInstanceComponent(SpawnedManager);
			SpawnedManager->RegisterComponent();
			SpawnedManager->DefaultPetClass = PetClass;

			OwnerPawn = SpawnedOwner;
			Manager = SpawnedManager;
			return true;
		}

		APetCompanionCharacter* SpawnPet(FName RowName, const FVector& Location)
		{
			if (!Manager.IsValid() || !PilotCopy.IsValid())
			{
				return nullptr;
			}
			APetCompanionCharacter* NewPet = Manager->SpawnAndAddPet(RowName, PilotCopy.Get());
			if (!IsValid(NewPet))
			{
				return nullptr;
			}
			NewPet->SetActorLocation(Location);
			if (UCharacterMovementComponent* Move = NewPet->GetCharacterMovement())
			{
				Move->GravityScale = 0.f;
				Move->StopMovementImmediately();
			}
			Pets.Add(NewPet);
			return NewPet;
		}

		ABaseEnemyCharacter* SpawnEnemy(const FVector& Location, float Health = 5000.f)
		{
			if (!World)
			{
				return nullptr;
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ABaseEnemyCharacter* Enemy = World->SpawnActor<ABaseEnemyCharacter>(
				ABaseEnemyCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
			if (!Enemy)
			{
				return nullptr;
			}
			if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
			{
				Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
			}
			if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
			{
				Move->GravityScale = 0.f;
				Move->StopMovementImmediately();
			}
			FEnemyDataRow Row{};
			Row.Health = Health;
			if (!Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
			{
				Enemy->Destroy();
				return nullptr;
			}
			ExtraActors.Add(Enemy);
			return Enemy;
		}

		APetTestInteractionTarget* SpawnInteractionTarget(const FVector& Location)
		{
			if (!World)
			{
				return nullptr;
			}
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APetTestInteractionTarget* Target = World->SpawnActor<APetTestInteractionTarget>(
				APetTestInteractionTarget::StaticClass(), Location, FRotator::ZeroRotator, Params);
			if (Target)
			{
				ExtraActors.Add(Target);
			}
			return Target;
		}

		void TickWorld(int32 Steps = 2, float DeltaSeconds = 0.05f)
		{
			if (!World)
			{
				return;
			}
			for (int32 i = 0; i < Steps; ++i)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, DeltaSeconds);
			}
		}

		void Shutdown()
		{
			if (World)
			{
				for (TWeakObjectPtr<AActor>& Actor : ExtraActors)
				{
					if (Actor.IsValid() && !Actor->IsActorBeingDestroyed())
					{
						Actor->Destroy();
					}
				}
				ExtraActors.Reset();
				for (TWeakObjectPtr<APetCompanionCharacter>& Pet : Pets)
				{
					if (Pet.IsValid() && !Pet->IsActorBeingDestroyed())
					{
						Pet->Destroy();
					}
				}
				Pets.Reset();
				if (OwnerPawn.IsValid() && !OwnerPawn->IsActorBeingDestroyed())
				{
					OwnerPawn->Destroy();
				}
				World->EndPlay(EEndPlayReason::EndPlayInEditor);
			}
			if (GameInstance)
			{
				GameInstance->Shutdown();
				if (GEngine && World)
				{
					GEngine->DestroyWorldContext(World);
					World->DestroyWorld(false);
				}
				GameInstance->RemoveFromRoot();
			}
			World = nullptr;
			GameInstance = nullptr;
			PilotCopy.Reset();
			RuntimeTree.Reset();
			TempWeaponTable.Reset();
			TempWeaponData.Reset();
		}
	};
}

// ============================================================================
// T07b (World Automation): Guard NavUnavailable 1-Batch & Backoff
struct FPetP07DirectCommandTestAccess
{
	static void EstablishGuardState(APetCompanionCharacter& Pet, const FVector& GuardLocation)
	{
		Pet.CommandState.Tactic = EPetTactic::Guard;
		Pet.CommandState.GuardLocation = GuardLocation;
		if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet.GetController()))
		{
			AI->NotifyCommandStateChanged();
		}
	}
};

// ============================================================================
// T07b (World Automation): Guard NavUnavailable 1-Batch, Anchor Retention & Backoff
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP07GuardNavUnavailableTest,
	"BornToEndure.PetAI.P07.T07b.GuardNavUnavailable", P07TestFlags)

bool FPetP07GuardNavUnavailableTest::RunTest(const FString& Parameters)
{
	FP07IsolatedWorldFixture Env;
	FString Error;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(Error)))
	{
		AddError(Error);
		return false;
	}

	const FVector GuardAnchor(0.f, 0.f, 100.f);
	APetCompanionCharacter* Pet = Env.SpawnPet(TEXT("Pet_01"), GuardAnchor);
	if (!TestNotNull(TEXT("Pet 스폰"), Pet))
	{
		return false;
	}
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!TestNotNull(TEXT("Pet AIController"), AI))
	{
		return false;
	}

	// NavMesh 미구성 격리 월드에서 기존 Guard 상태(Anchor 포함)가 유지된 시나리오를 직접 구성
	FPetP07DirectCommandTestAccess::EstablishGuardState(*Pet, GuardAnchor);
	Env.TickWorld(2);
	TestEqual(TEXT("초기 Guard 전술 설정 확인"), Pet->GetCommandState().Tactic, EPetTactic::Guard);
	TestTrue(TEXT("초기 Guard Anchor 존재 확인"), Pet->GetCommandState().GuardLocation.IsSet());

	const float AttackRange = Pet->GetAttackRange();
	const float ReturnRadius = Env.PilotCopy->ReturnSettings.ReturnStartRadius;
	// 현재 사거리 밖이지만 ReturnStartRadius + AttackRange 이내(기하학적 겹침 가능 영역)에 적 배치
	const float EnemyDist = FMath::Min(AttackRange + 150.f, ReturnRadius + AttackRange - 80.f);
	ABaseEnemyCharacter* Enemy = Env.SpawnEnemy(GuardAnchor + FVector(EnemyDist, 0.f, 0.f), 5000.f);
	if (!TestNotNull(TEXT("NavUnavailable 시험 적 스폰"), Enemy))
	{
		return false;
	}

	const FCombatTargetRef EnemyRef = FCombatTargetRef::Capture(Enemy);
	FVector OutPos = FVector::ZeroVector;
	bool bAlreadyInPos = false;
	int32 Checked = 0;
	const EPetAttackPointFailureReason Reason = AI->FindNormalAttackPosition(EnemyRef, OutPos, bAlreadyInPos, false, &Checked);
	TestEqual(TEXT("Guard + Nav 미구성 시 실패 사유는 NavUnavailable"), Reason, EPetAttackPointFailureReason::NavUnavailable);
	TestFalse(TEXT("현재 위치 사격 불가"), bAlreadyInPos);

	// Guard Pet이 일시적으로 경계 밖에 있을 때도 내부 적은 ProvenOutside로 오분류되지 않아야 함
	Pet->SetActorLocation(GuardAnchor + FVector(-(ReturnRadius + 180.f), 0.f, 0.f));
	const EPetAttackPointFailureReason OutsidePetReason = AI->FindNormalAttackPosition(EnemyRef, OutPos, bAlreadyInPos, false, &Checked);
	TestEqual(TEXT("Guard Pet 일시 이탈 중 내부 적은 ProvenOutside가 아닌 NavUnavailable"),
		OutsidePetReason, EPetAttackPointFailureReason::NavUnavailable);
	Pet->SetActorLocation(GuardAnchor);

	// Guard 직접 Attack 명령 1회 발령 → 1배치 NavUnavailable → PathFailed 종결 및 Guard/Anchor/백오프 유지
	TArray<FPetCommandResult> Results;
	const FDelegateHandle ResultHandle = Pet->OnPetCommandResults.AddLambda(
		[&Results](const TArray<FPetCommandResult>& InResults)
		{
			Results.Append(InResults);
		});

	Env.Manager->SelectPetSlot(1);
	FPetCommand Attack1;
	Attack1.Kind = EPetCommandKind::Attack;
	Attack1.Enemy = EnemyRef;
	const auto Res1 = Env.Manager->DispatchSelected(Attack1);
	TestTrue(TEXT("1차 Guard 직접 Attack 수락"), Res1.Num() == 1 && Res1[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 Seq1 = Res1.Num() == 1 ? Res1[0].Result.OrderSequence : 0;
	Env.TickWorld(3);

	const bool bFailed1 = Results.ContainsByPredicate([Seq1](const FPetCommandResult& R)
	{
		return R.OrderSequence == Seq1 && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
	});
	TestTrue(TEXT("1차 Guard 직접 Attack NavUnavailable → PathFailed 종결"), bFailed1);
	TestEqual(TEXT("1차 Guard 직접 Attack 1-batch 확인"), AI->GetLastDirectAttackBatchCount(), 1);
	TestEqual(TEXT("1차 Guard 직접 Attack 누적 배치 1"), AI->GetTotalDirectAttackBatchCount(), 1);
	TestEqual(TEXT("직접 Attack 실패 진단 사유 NavUnavailable"), AI->GetLastDirectAttackFailureReason(), EPetAttackPointFailureReason::NavUnavailable);
	TestEqual(TEXT("1차 실패 후 Guard 전술 유지"), Pet->GetCommandState().Tactic, EPetTactic::Guard);
	TestTrue(TEXT("1차 실패 후 Guard Anchor 유지"),
		Pet->GetCommandState().GuardLocation.IsSet()
		&& Pet->GetCommandState().GuardLocation.GetValue().Equals(GuardAnchor, 1.f));

	// 공용 FailedTargetBackoff에서 동일 세대 억제 및 Nav 가용 복구 시 해제 확인
	const double Now = Env.World->GetTimeSeconds();
	TestTrue(TEXT("Nav 미가용 동안 동일 세대 자율 재탐색 억제"),
		AI->GetFailedTargetBackoff().IsSuppressed(EnemyRef, Now, GuardAnchor, AttackRange, Enemy->GetActorLocation(), false));
	TestFalse(TEXT("Nav 가용 복구 시 백오프 즉시 해제"),
		AI->GetFailedTargetBackoff().IsSuppressed(EnemyRef, Now, GuardAnchor, AttackRange, Enemy->GetActorLocation(), true));

	// 신규 명시 Attack 명령은 백오프 중에도 1회 새 Guard 배치 허용
	FPetCommand Attack2;
	Attack2.Kind = EPetCommandKind::Attack;
	Attack2.Enemy = EnemyRef;
	const auto Res2 = Env.Manager->DispatchSelected(Attack2);
	TestTrue(TEXT("2차 명시 Guard Attack 수락"), Res2.Num() == 1 && Res2[0].Result.Outcome == EPetCommandOutcome::Accepted);
	const uint64 Seq2 = Res2.Num() == 1 ? Res2[0].Result.OrderSequence : 0;
	Env.TickWorld(3);

	const bool bFailed2 = Results.ContainsByPredicate([Seq2](const FPetCommandResult& R)
	{
		return R.OrderSequence == Seq2 && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
	});
	TestTrue(TEXT("2차 명시 Guard Attack도 PathFailed로 정상 종결"), bFailed2);
	TestEqual(TEXT("2차 명시 Guard Attack 1-batch 확인"), AI->GetLastDirectAttackBatchCount(), 1);
	TestEqual(TEXT("2차 명시 Guard Attack 누적 배치 2"), AI->GetTotalDirectAttackBatchCount(), 2);
	TestEqual(TEXT("2차 실패 후 Guard 전술 유지"), Pet->GetCommandState().Tactic, EPetTactic::Guard);
	TestTrue(TEXT("2차 실패 후 Guard Anchor 유지"),
		Pet->GetCommandState().GuardLocation.IsSet()
		&& Pet->GetCommandState().GuardLocation.GetValue().Equals(GuardAnchor, 1.f));

	Pet->OnPetCommandResults.Remove(ResultHandle);
	UE_LOG(LogTemp, Display, TEXT("[T07b.GuardNavUnavailable] 완료 Seq1=%llu Seq2=%llu 세대=%u 총배치=%d 마지막배치=%d 사유=%d"),
		Seq1, Seq2, EnemyRef.ActivationGeneration, AI->GetTotalDirectAttackBatchCount(),
		AI->GetLastDirectAttackBatchCount(), static_cast<int32>(AI->GetLastDirectAttackFailureReason()));
	return true;
}

// ============================================================================
// T07h (World Automation): 2-Pet Interaction Lifecycle, Cancellation, Protection & Fencing
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP07InteractionLifecycleTest,
	"BornToEndure.PetAI.P07.T07h.InteractionLifecycle", P07TestFlags)

bool FPetP07InteractionLifecycleTest::RunTest(const FString& Parameters)
{
	FP07IsolatedWorldFixture Env;
	FString Error;
	if (!TestTrue(TEXT("격리 월드 초기화"), Env.Initialize(Error)))
	{
		AddError(Error);
		return false;
	}

	const FVector TargetLoc(0.f, 0.f, 100.f);
	APetCompanionCharacter* Pet1 = Env.SpawnPet(TEXT("Pet_01"), TargetLoc + FVector(-40.f, 0.f, 0.f));
	APetCompanionCharacter* Pet2 = Env.SpawnPet(TEXT("Pet_02"), TargetLoc + FVector(40.f, 0.f, 0.f));
	APetTestInteractionTarget* Target = Env.SpawnInteractionTarget(TargetLoc);
	if (!TestNotNull(TEXT("Pet1 스폰"), Pet1)
		|| !TestNotNull(TEXT("Pet2 스폰"), Pet2)
		|| !TestNotNull(TEXT("상호작용 시험 대상 스폰"), Target))
	{
		return false;
	}

	APetCompanionAIController* AI1 = Cast<APetCompanionAIController>(Pet1->GetController());
	APetCompanionAIController* AI2 = Cast<APetCompanionAIController>(Pet2->GetController());
	if (!TestNotNull(TEXT("AI1"), AI1) || !TestNotNull(TEXT("AI2"), AI2))
	{
		return false;
	}

	Target->SetInteractionRangeCm(160.f);
	Target->SetAutoCompleteSynchronously(false);
	Target->SetAutoCompleteDelay(0.f);

	TArray<FPetCommandResult> Results1;
	TArray<FPetCommandResult> Results2;
	const FDelegateHandle Handle1 = Pet1->OnPetCommandResults.AddLambda([&Results1](const TArray<FPetCommandResult>& R) { Results1.Append(R); });
	const FDelegateHandle Handle2 = Pet2->OnPetCommandResults.AddLambda([&Results2](const TArray<FPetCommandResult>& R) { Results2.Append(R); });

	// 두 Pet 모두 Stop 활성화해 자율 행동 배제 및 D05 보존 검증
	Env.Manager->SelectAllPetSlots();
	FPetCommand AutoOff;
	AutoOff.Kind = EPetCommandKind::SetAutoSkill;
	AutoOff.bEnabled = false;
	Env.Manager->DispatchSelected(AutoOff);
	FPetCommand StopOn;
	StopOn.Kind = EPetCommandKind::SetStop;
	StopOn.bEnabled = true;
	Env.Manager->DispatchSelected(StopOn);
	Env.TickWorld(2);

	auto IssueInteract = [&](int32 Slot, APetTestInteractionTarget* InTarget) -> FPetCommandResult
	{
		Env.Manager->SelectPetSlot(Slot);
		FPetCommand Cmd;
		Cmd.Kind = EPetCommandKind::Interact;
		Cmd.InteractionTarget = InTarget;
		Cmd.InteractionLifetime = InTarget->GetLifetimeToken();
		const auto Res = Env.Manager->DispatchSelected(Cmd);
		return Res.Num() == 1 ? Res[0].Result : FPetCommandResult{};
	};

	// 1. 취소 가능 상호작용 시작 → 새 명령(SetStop)으로 취소 확인 및 예약 해제 → Pet2 즉시 예약·완료 가능
	Target->SetCancellableAfterStart(true);
	const FPetCommandResult R1 = IssueInteract(1, Target);
	TestEqual(TEXT("취소 가능 상호작용 수락"), R1.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);
	TestTrue(TEXT("Pet1 Interacting 진입 및 실행 시작"), Target->IsExecutionInProgress() && Target->GetStartSuccessCount() == 1);
	TestTrue(TEXT("Pet1 정책 단계 Interaction"), Pet1->GetCommandState().Active.IsSet() && Pet1->GetCommandState().Active->Stage == EPetCommandStage::Interaction);

	const uint64 CancelledExecId = Target->GetActiveExecutionId();
	const uint64 CancelledToken = Target->GetLifetimeToken();

	Env.Manager->SelectPetSlot(1);
	FPetCommand CancelStop;
	CancelStop.Kind = EPetCommandKind::SetStop;
	CancelStop.bEnabled = true;
	Env.Manager->DispatchSelected(CancelStop);
	Env.TickWorld(2);

	TestFalse(TEXT("취소 가능 구간 취소 후 대상 실행 중단"), Target->IsExecutionInProgress());
	TestFalse(TEXT("취소 가능 구간 취소 후 예약 해제"), Target->HasActiveReservation());
	TestEqual(TEXT("대상 측 취소 확인 1회"), Target->GetCancelSuccessCount(), 1);
	TestEqual(TEXT("예약 해제 1회"), Target->GetReservationReleaseCount(), 1);

	// 2. 취소 불가 보호 구간(CommittedInteraction): 새 직접 명령 보류 + Downed 시 Pet 권한만 회수·대상 예약 유지 → Pet2 거부 → 실제 종료 후 Pet2 성공
	Target->SetCancellableAfterStart(false);
	const FPetCommandResult R2 = IssueInteract(1, Target);
	TestEqual(TEXT("취소 불가 상호작용 수락"), R2.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);

	TestTrue(TEXT("취소 불가 상호작용 시작"), Target->IsExecutionInProgress() && Target->GetStartSuccessCount() == 2);
	TestTrue(TEXT("정책 단계 CommittedInteraction 보호 진입"),
		Pet1->GetCommandState().Active.IsSet() && Pet1->GetCommandState().Active->Stage == EPetCommandStage::CommittedInteraction);
	const uint64 CommittedExecId = Target->GetActiveExecutionId();
	const uint64 CommittedToken = Target->GetLifetimeToken();

	// 보호 구간 중 새 직접 명령(Recall) 보류(Deferred) 확인
	Env.Manager->SelectPetSlot(1);
	FPetCommand DeferredRecall;
	DeferredRecall.Kind = EPetCommandKind::Recall;
	const auto DeferredRes = Env.Manager->DispatchSelected(DeferredRecall);
	TestTrue(TEXT("취소 불가 구간 중 Recall은 Deferred"),
		DeferredRes.Num() == 1 && DeferredRes[0].Result.Outcome == EPetCommandOutcome::Deferred);
	TestTrue(TEXT("Recall 보류 중 상호작용 실행 유지"), Target->IsExecutionInProgress());

	// Pet1 치명 피해 → Downed: Pet1 권한은 즉시 무효화되지만 대상 예약은 실제 종료까지 유지
	Pet1->TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
	Env.TickWorld(2);
	TestFalse(TEXT("Pet1 Downed 전환"), Pet1->IsPetAlive());
	TestEqual(TEXT("Downed 직후 Pet1 실행 ID 즉시 회수"), AI1->GetActiveInteractionExecutionId(), static_cast<uint64>(0));
	TestTrue(TEXT("취소 불가 구간 Downed 후에도 대상 예약 유지"), Target->HasActiveReservation() && Target->IsExecutionInProgress());
	const int32 ReleasesBeforeEnd = Target->GetReservationReleaseCount();

	// Pet2가 동일 대상 상호작용 시도 → 예약 점유 중이므로 거부(Failed)
	const FPetCommandResult R2_Denied = IssueInteract(2, Target);
	TestEqual(TEXT("Pet2 명령 수락 후 실행 예약 단계 진입"), R2_Denied.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);
	const bool bPet2Denied = Results2.ContainsByPredicate([&R2_Denied](const FPetCommandResult& R)
	{
		return R.OrderSequence == R2_Denied.OrderSequence && R.Outcome == EPetCommandOutcome::Failed;
	});
	TestTrue(TEXT("실제 종료 전 Pet2 예약 거부 및 실패 종결"), bPet2Denied);
	TestTrue(TEXT("대상 예약 거부 카운트 증가"), Target->GetReserveDeniedCount() >= 1);
	TestEqual(TEXT("Pet2 시작 성공 없음"), Target->GetStartSuccessCount(), 2);

	// 대상 실제 실행 종료 → 예약 1회 해제 + Downed Pet1로의 지연 콜백 영향 0
	TestTrue(TEXT("대상 실제 실행 종료 호출"), Target->CompleteActiveExecution(EPetInteractionResultKind::Succeeded, EPetCommandReason::None));
	TestFalse(TEXT("실제 종료 후 예약 해제 완료"), Target->HasActiveReservation());
	TestEqual(TEXT("실제 종료 시 예약 해제 정확히 1회 증가"), Target->GetReservationReleaseCount(), ReleasesBeforeEnd + 1);
	Env.TickWorld(2);

	// 이제 Pet2가 다시 상호작용 시도 → 성공 및 완료 + Stop 보존(D05)
	Target->SetAutoCompleteSynchronously(true);
	const FPetCommandResult R2_Success = IssueInteract(2, Target);
	TestEqual(TEXT("실제 종료 후 Pet2 상호작용 수락"), R2_Success.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);
	const bool bPet2Completed = Results2.ContainsByPredicate([&R2_Success](const FPetCommandResult& R)
	{
		return R.OrderSequence == R2_Success.OrderSequence && R.Outcome == EPetCommandOutcome::Completed;
	});
	TestTrue(TEXT("실제 종료 후 Pet2 상호작용 완료"), bPet2Completed);
	TestTrue(TEXT("상호작용 완료 후 Pet2 Stop 유지(D05)"), Pet2->GetCommandState().bStop);
	TestEqual(TEXT("Pet2 시작 1회 성공"), Target->GetStartSuccessCount(), 3);

	// 3. Pet2 대상 상실(수명 토큰 무효화) 및 구 실행 ID 지연 콜백 주입 영향 0 검증
	Target->SetAutoCompleteSynchronously(false);
	Target->SetCancellableAfterStart(false);
	const FPetCommandResult R2_Loss = IssueInteract(2, Target);
	TestEqual(TEXT("대상 상실 시험 상호작용 수락"), R2_Loss.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);
	TestTrue(TEXT("Pet2 상호작용 진행 중"), Target->IsExecutionInProgress());

	Target->InvalidateLifetimeToken();
	Env.TickWorld(3);
	const bool bPet2TargetLost = Results2.ContainsByPredicate([&R2_Loss](const FPetCommandResult& R)
	{
		return R.OrderSequence == R2_Loss.OrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
	});
	TestTrue(TEXT("수명 토큰 무효화 시 TargetLost 종결"), bPet2TargetLost);
	TestTrue(TEXT("TargetLost 후 Stop 보존"), Pet2->GetCommandState().bStop);

	// 지연 콜백 주입(구 실행 ID·구 토큰) → Pet2 새 의도에 영향 0
	const int32 Results2BeforeLate = Results2.Num();
	Target->InjectLateCallback(CancelledExecId, CancelledToken, Pet1->GetPetInstanceId(), EPetInteractionResultKind::Succeeded);
	Target->InjectLateCallback(CommittedExecId, CommittedToken, Pet2->GetPetInstanceId(), EPetInteractionResultKind::Failed);
	Env.TickWorld(2);
	TestEqual(TEXT("지연 콜백 주입 후 Pet2 결과 변화 0"), Results2.Num(), Results2BeforeLate);

	// 4. Pet2 제거(RemovePet/EndPlay) 중 취소 불가 상호작용 예약 유지 및 실제 종료 후 Pet3 성공 검증
	const FPetCommandResult R2_Remove = IssueInteract(2, Target);
	TestEqual(TEXT("제거 시험용 상호작용 수락"), R2_Remove.Outcome, EPetCommandOutcome::Accepted);
	Env.TickWorld(3);
	TestTrue(TEXT("제거 직전 상호작용 실행 중"), Target->IsExecutionInProgress());

	Pet2->OnPetCommandResults.Remove(Handle2);
	Env.Manager->RemovePet(Pet2);
	Env.TickWorld(2);
	TestTrue(TEXT("Pet2 제거 후에도 취소 불가 대상 예약 유지"), Target->HasActiveReservation() && Target->IsExecutionInProgress());

	TestTrue(TEXT("제거된 Pet2 작업 실제 종료(크래시 0)"), Target->CompleteActiveExecution(EPetInteractionResultKind::Succeeded, EPetCommandReason::None));
	TestFalse(TEXT("실제 종료 후 예약 해제"), Target->HasActiveReservation());

	APetCompanionCharacter* Pet3 = Env.SpawnPet(TEXT("Pet_03"), TargetLoc + FVector(0.f, 40.f, 0.f));
	if (TestNotNull(TEXT("신규 Pet3 스폰"), Pet3))
	{
		Env.TickWorld(2);
		Target->SetAutoCompleteSynchronously(true);
		const int32 Pet3Slot = Env.Manager->FindPetSlot(Pet3->GetPetInstanceId());
		TArray<FPetCommandResult> Results3;
		const FDelegateHandle Handle3 = Pet3->OnPetCommandResults.AddLambda([&Results3](const TArray<FPetCommandResult>& R) { Results3.Append(R); });
		const FPetCommandResult R3 = IssueInteract(Pet3Slot, Target);
		TestEqual(TEXT("실제 종료 후 신규 Pet3 상호작용 수락"), R3.Outcome, EPetCommandOutcome::Accepted);
		Env.TickWorld(3);
		const bool bPet3Done = Results3.ContainsByPredicate([&R3](const FPetCommandResult& R)
		{
			return R.OrderSequence == R3.OrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		TestTrue(TEXT("실제 종료 후 신규 Pet3 상호작용 완료"), bPet3Done);
		Pet3->OnPetCommandResults.Remove(Handle3);
	}

	if (IsValid(Pet1))
	{
		Pet1->OnPetCommandResults.Remove(Handle1);
	}

	UE_LOG(LogTemp, Display, TEXT("[T07h.InteractionLifecycle] 완료 시작=%d 취소=%d 예약거부=%d 예약해제=%d"),
		Target->GetStartSuccessCount(), Target->GetCancelSuccessCount(),
		Target->GetReserveDeniedCount(), Target->GetReservationReleaseCount());
	return true;
}

#endif
