/**
 * @file PetAIWorldScenario.cpp
 * @brief 에디터 시험 전용 FunctionalTest 어댑터, 공통 월드 시나리오 러너 및 UE5.8 에셋 빌더를 구현합니다.
 */
#include "PetAIWorldScenario.h"

#include "AI/Pet/PetCommandPolicy.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BrainComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/Blueprint.h"
#include "Engine/DataTable.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "StateTree.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "StateTreeTransitionProbeTask.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Tests/WeaponEquipTestFixture.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	constexpr float T03bIdleObserveDurationSeconds = 0.35f;
	constexpr float T03bIdleDisplacementToleranceCm = 1.0f;

	const TCHAR* PilotDataAssetPath = TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot");
	const TCHAR* ProbeStateTreePackagePath = TEXT("/Game/Tests/PetAI/ST_PetTransitionProbe");
	const TCHAR* PilotDataPackagePath = TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot");
	const TCHAR* FunctionalTestBPPackagePath = TEXT("/Game/Tests/PetAI/BP_FT_PetCommands");
	const FName ReturnScenarioId(TEXT("T04_FollowGuardRecall"));
	const FName BoundaryScenarioId(TEXT("T04a_BoundaryHysteresis"));
	const FName TerrainScenarioId(TEXT("T04cd_DisconnectedAndOffset"));
	const FName RoamScenarioId(TEXT("T04f_RoamProvider"));
	const FName TargetRetentionScenarioId(TEXT("T05a_TargetRetention"));
	const FName GuardCombatScenarioId(TEXT("T05b_GuardCombatAndStop"));
	const FName FreeRoamCombatScenarioId(TEXT("T05e_FreeRoamCombat"));
	const FName CastProtectionScenarioId(TEXT("T06b_CastProtection"));
	const FName StopSkillTacticsScenarioId(TEXT("T06e_StopSkillTactics"));
	const FName SkillApproachInvalidationScenarioId(TEXT("T06g_SkillApproachInvalidation"));
	const TCHAR* P06PIESkillPowerShotPath = TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestPowerShot.DA_Skill_TestPowerShot");
	const TCHAR* FunctionalTestLevelPackagePath = TEXT("/Game/Tests/PetAI/L_PetCommands");

	const TCHAR* FixtureIslandALabel = TEXT("PetAI_P04Fixture_IslandA");
	const TCHAR* FixtureIslandBLabel = TEXT("PetAI_P04Fixture_IslandB");
	const TCHAR* FixtureNarrowLedgeLabel = TEXT("PetAI_P04Fixture_NarrowLedge");

	bool IsPIENavScenario(FName InScenarioId)
	{
		return InScenarioId == ReturnScenarioId
			|| InScenarioId == BoundaryScenarioId
			|| InScenarioId == TerrainScenarioId
			|| InScenarioId == RoamScenarioId
			|| InScenarioId == TargetRetentionScenarioId
			|| InScenarioId == GuardCombatScenarioId
			|| InScenarioId == FreeRoamCombatScenarioId
			|| InScenarioId == CastProtectionScenarioId
			|| InScenarioId == StopSkillTacticsScenarioId
			|| InScenarioId == SkillApproachInvalidationScenarioId;
	}

	UPetActiveSkillDataAsset* DuplicatePIESkillCopy(
		const TCHAR* AssetPath, FName SkillId, float CastSeconds, float CooldownSeconds, float CastRangeCm,
		TArray<TStrongObjectPtr<UPetActiveSkillDataAsset>>& OutKept)
	{
		UPetActiveSkillDataAsset* Source = LoadObject<UPetActiveSkillDataAsset>(nullptr, AssetPath);
		if (!Source)
		{
			return nullptr;
		}
		UPetActiveSkillDataAsset* Copy = DuplicateObject<UPetActiveSkillDataAsset>(Source, GetTransientPackage());
		if (!Copy)
		{
			return nullptr;
		}
		Copy->SkillId = SkillId;
		Copy->CastSeconds = CastSeconds;
		Copy->CooldownSeconds = CooldownSeconds;
		Copy->CastRangeCm = CastRangeCm;
		OutKept.Emplace(Copy);
		return Copy;
	}

	ABaseEnemyCharacter* SpawnPIECombatEnemy(UWorld* InWorld, const FVector& Location, TArray<TWeakObjectPtr<AActor>>& OutTracked, float Health = 5000.f)
	{
		if (!IsValid(InWorld))
		{
			return nullptr;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ABaseEnemyCharacter* Enemy = InWorld->SpawnActor<ABaseEnemyCharacter>(ABaseEnemyCharacter::StaticClass(), Location, FRotator::ZeroRotator, Params);
		if (!IsValid(Enemy))
		{
			return nullptr;
		}
		if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
		{
			Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
		}
		if (UCharacterMovementComponent* MoveComp = Enemy->GetCharacterMovement())
		{
			MoveComp->GravityScale = 0.f;
			MoveComp->StopMovementImmediately();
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
		OutTracked.Add(Enemy);
		return Enemy;
	}

	bool NeedsFourPetsScenario(FName InScenarioId)
	{
		return InScenarioId == ReturnScenarioId || InScenarioId == BoundaryScenarioId;
	}

	AActor* FindFixtureActorByLabel(UWorld* InWorld, const TCHAR* ExpectedLabel)
	{
		if (!IsValid(InWorld))
		{
			return nullptr;
		}
		for (TActorIterator<AActor> It(InWorld); It; ++It)
		{
			AActor* Actor = *It;
			if (!IsValid(Actor))
			{
				continue;
			}
#if WITH_EDITOR
			if (Actor->GetActorLabel().Equals(ExpectedLabel, ESearchCase::IgnoreCase))
			{
				return Actor;
			}
#endif
			if (Actor->GetName().Equals(ExpectedLabel, ESearchCase::IgnoreCase))
			{
				return Actor;
			}
		}
		return nullptr;
	}

	bool SaveAssetPackage(UPackage* Package, UObject* Asset, FString& OutError)
	{
		if (!Package || !Asset)
		{
			OutError = TEXT("저장 대상 패키지 또는 에셋이 무효함");
			return false;
		}

		Package->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);

		const FString Filename = FPackageName::LongPackageNameToFilename(
			Package->GetName(),
			Asset->IsA<UWorld>() ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension());

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.Error = GError;
		SaveArgs.SaveFlags = SAVE_NoError;

		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, SaveArgs);
		if (!bSaved)
		{
			OutError = FString::Printf(TEXT("패키지 저장 실패: %s"), *Filename);
		}
		return bSaved;
	}
}

FPetAIWorldScenarioRunner::~FPetAIWorldScenarioRunner()
{
	Cleanup();
}

bool FPetAIWorldScenarioRunner::PrepareWeaponFixture(UWorld& InWorld, UPetBaseDataAsset& InPilotData, FString& OutError)
{
	UGameInstance* GameInstance = InWorld.GetGameInstance();
	UItemPoolSubsystem* Items = GameInstance ? GameInstance->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!Items)
	{
		OutError = TEXT("UItemPoolSubsystem 조회 실패");
		return false;
	}

	if (Items->GetWeaponItemDataRowByID(InPilotData.StartWeaponID) != nullptr)
	{
		return true;
	}

	if (&InWorld != OwnedWorld)
	{
		OutError = FString::Printf(TEXT("시험 월드에 시작 무기 행이 없음: %s"), *InPilotData.StartWeaponID.ToString());
		return false;
	}

	// 격리 World의 임시 무기 데이터 준비
	UDataTable* SourceTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DataTableRow/DT_WeaponItem.DT_WeaponItem"));
	if (!SourceTable)
	{
		OutError = TEXT("DT_WeaponItem 로드 실패");
		return false;
	}

	TempWeaponTable.Reset(DuplicateObject<UDataTable>(SourceTable, GameInstance));
	if (!TempWeaponTable.IsValid())
	{
		OutError = TEXT("DT_WeaponItem 복제 실패");
		return false;
	}

	TempWeaponFixture = InstallEffectlessWeaponFixture(*TempWeaponTable, InPilotData.StartWeaponID);
	if (!TempWeaponFixture.IsValid())
	{
		OutError = TEXT("시험용 무기 사본 설치 실패");
		return false;
	}

	Items->InitializeItemPoolSubsystem(TempWeaponTable.Get(), 1);
	return Items->GetWeaponItemDataRowByID(InPilotData.StartWeaponID) != nullptr;
}

bool FPetAIWorldScenarioRunner::StartScenario(UWorld* InWorld, FName InScenarioId, UPetBaseDataAsset* InPilotData,
	float InTimeoutSeconds, const FVector& InAnchorLocation, FString& OutError)
{
	// 중복 실행 거부 및 입력 검증
	if (bRunning)
	{
		OutError = FString::Printf(TEXT("이미 실행 중인 시나리오가 존재함 ExecutionId=%s"), *ExecutionId.ToString());
		return false;
	}

	if (!IsValid(InWorld) || InWorld->bIsTearingDown)
	{
		OutError = TEXT("유효하지 않은 월드");
		return false;
	}

	UPetBaseDataAsset* ResolvedPilot = InPilotData ? InPilotData : LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!IsValid(ResolvedPilot) || !ResolvedPilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("유효한 StateTree Pilot DA 로드 실패");
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	if (!PetClass)
	{
		OutError = TEXT("BP_PetCompanionCharacter2 클래스 로드 실패");
		return false;
	}

	if (IsPIENavScenario(InScenarioId) && !InWorld->GetGameInstance())
	{
		OutError = TEXT("P04 실제 Nav 시험은 L_PetCommands의 PIE에서 실행");
		return false;
	}

	// 지형 의존 시나리오(T04c/T04d)는 사용자 배치 Fixture 액터 존재 여부를 먼저 확인
	FixtureIslandALocation = FVector::ZeroVector;
	FixtureIslandBLocation = FVector::ZeroVector;
	FixtureNarrowLedgeLocation = FVector::ZeroVector;
	if (InScenarioId == TerrainScenarioId)
	{
		TArray<FString> MissingLabels;
		AActor* IslandA = FindFixtureActorByLabel(InWorld, FixtureIslandALabel);
		AActor* IslandB = FindFixtureActorByLabel(InWorld, FixtureIslandBLabel);
		AActor* NarrowLedge = FindFixtureActorByLabel(InWorld, FixtureNarrowLedgeLabel);
		if (!IslandA) { MissingLabels.Add(FixtureIslandALabel); }
		if (!IslandB) { MissingLabels.Add(FixtureIslandBLabel); }
		if (!NarrowLedge) { MissingLabels.Add(FixtureNarrowLedgeLabel); }

		if (MissingLabels.Num() > 0)
		{
			Stage = EPetAIScenarioStage::Skipped;
			Summary = FString::Printf(TEXT("[Fixture 미배치] 누락 액터: %s"), *FString::Join(MissingLabels, TEXT(", ")));
			LiveDetail = TEXT("L_PetCommands에 지정된 단절 섬·협소 단차 배치 및 Nav 빌드 후 재실행 필요");
			OutError = Summary;
			return false;
		}

		FixtureIslandALocation = IslandA->GetActorLocation() + FVector(0., 0., 120.);
		FixtureIslandBLocation = IslandB->GetActorLocation() + FVector(0., 0., 120.);
		FixtureNarrowLedgeLocation = NarrowLedge->GetActorLocation() + FVector(0., 0., 120.);
	}

	// Editor World(GameInstance 없음)에서 FunctionalTest가 실행되면 격리 GameInstance/World를 생성해 구동
	UWorld* TargetWorld = InWorld;
	if (!TargetWorld->GetGameInstance())
	{
		OwnedGameInstance = NewObject<UGameInstance>(GEngine);
		if (!OwnedGameInstance)
		{
			OutError = TEXT("격리 GameInstance 생성 실패");
			return false;
		}
		OwnedGameInstance->AddToRoot();
		OwnedGameInstance->InitializeStandalone();
		OwnedWorld = OwnedGameInstance->GetWorld();
		const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
		if (!OwnedWorld || !OwnedWorld->SetGameMode(URL))
		{
			Cleanup();
			OutError = TEXT("격리 World GameMode 설정 실패");
			return false;
		}
		OwnedWorld->CreateAISystem();
		OwnedWorld->InitializeActorsForPlay(URL);
		OwnedWorld->BeginPlay();
		TargetWorld = OwnedWorld;
	}

	if (!PrepareWeaponFixture(*TargetWorld, *ResolvedPilot, OutError))
	{
		Cleanup();
		return false;
	}

	// 격리 OwnerPawn·PetManager 및 Pilot Pet 생성
	ExecutionId = FGuid::NewGuid();
	ScenarioId = InScenarioId;
	World = TargetWorld;
	PilotData.Reset(ResolvedPilot);
	TimeoutSeconds = InTimeoutSeconds > 0.f ? InTimeoutSeconds : 10.f;
	ElapsedSeconds = 0.f;
	IdleStartSeconds = 0.f;
	ScenarioStep = 0;
	StepObservedAt = 0.f;
	BaselineRevisions.Reset();
	bObservedInFlightInsideArrival = false;
	bLastCleanupSucceeded = true;
	Summary.Reset();
	LiveDetail = TEXT("시작 무기 및 Pilot Pet 준비 중");
	Stage = EPetAIScenarioStage::PreparingPilot;

	const FVector SpawnAnchor = InScenarioId == TerrainScenarioId ? FixtureIslandALocation : InAnchorLocation;
	FActorSpawnParameters OwnerParams;
	OwnerParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APawn* SpawnedOwner = TargetWorld->SpawnActor<APawn>(APawn::StaticClass(), SpawnAnchor, FRotator::ZeroRotator, OwnerParams);
	if (!IsValid(SpawnedOwner))
	{
		Cleanup();
		OutError = TEXT("시험용 OwnerPawn 스폰 실패");
		return false;
	}

	if (IsPIENavScenario(InScenarioId) && !SpawnedOwner->GetRootComponent())
	{
		USceneComponent* AnchorRoot = NewObject<USceneComponent>(SpawnedOwner);
		SpawnedOwner->AddInstanceComponent(AnchorRoot);
		SpawnedOwner->SetRootComponent(AnchorRoot);
		AnchorRoot->RegisterComponent();
		SpawnedOwner->SetActorLocation(SpawnAnchor);
	}

	UPetManagerComponent* SpawnedManager = NewObject<UPetManagerComponent>(SpawnedOwner);
	SpawnedOwner->AddInstanceComponent(SpawnedManager);
	SpawnedManager->RegisterComponent();
	SpawnedManager->DefaultPetClass = PetClass;

	OwnerPawn = SpawnedOwner;
	Manager = SpawnedManager;
	bRunning = true;
	if (!RequestPetSpawn(*SpawnedManager, *ResolvedPilot))
	{
		Cleanup();
		OutError = TEXT("Pilot StateTree Pet 스폰 요청 거부");
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[FPetAIWorldScenarioRunner] 시나리오 시작 Id=%s ExecutionId=%s World=%s PIE=%d 요청=%s"),
		*ScenarioId.ToString(), *ExecutionId.ToString(), *TargetWorld->GetOutermost()->GetName(),
		TargetWorld->WorldType == EWorldType::PIE, *SpawnRequestId.ToString());
	return true;
}

bool FPetAIWorldScenarioRunner::RequestPetSpawn(UPetManagerComponent& ActiveManager, UPetBaseDataAsset& Data)
{
	// 콜백에 러너 주소를 남기지 않고 현재 요청의 완료 데이터만 전달
	PendingSpawn = MakeShared<FSpawnCompletion>();
	PendingSpawn->ExecutionId = ExecutionId;
	SpawnRequestId = ActiveManager.RequestSpawnAndAddPet(TEXT("Pet_01"), &Data,
		[WeakCompletion = TWeakPtr<FSpawnCompletion>(PendingSpawn)](FGuid RequestId, APetCompanionCharacter* Pet)
		{
			if (const TSharedPtr<FSpawnCompletion> Completion = WeakCompletion.Pin())
			{
				Completion->RequestId = RequestId;
				Completion->Pet = Pet;
			}
		});
	return SpawnRequestId.IsValid();
}

FPetAIScenarioStatus FPetAIWorldScenarioRunner::GetStatus() const
{
	return { Stage, ExecutionId, ElapsedSeconds, TimeoutSeconds, Summary, LiveDetail, bLastCleanupSucceeded };
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::AbortScenario(const FString& Reason)
{
	const FString AbortText = Reason.IsEmpty() ? TEXT("사용자 요청으로 시나리오 중단됨") : Reason;
	UE_LOG(LogTemp, Warning, TEXT("[FPetAIWorldScenarioRunner] 시나리오 중단 Id=%s ExecutionId=%s 사유=%s"),
		*ScenarioId.ToString(), *ExecutionId.ToString(), *AbortText);
	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Aborted;
	Summary = AbortText;
	LiveDetail = bCleanupOk ? TEXT("중단 및 정리 완료") : TEXT("중단 후 정리 실패");
	FPetAIScenarioResult Result;
	Result.bFinished = true;
	Result.bPassed = false;
	Result.bAborted = true;
	Result.bCleanupSucceeded = bCleanupOk;
	Result.Summary = AbortText;
	return Result;
}

void FPetAIWorldScenarioRunner::ResetStatus()
{
	if (bRunning)
	{
		Cleanup();
	}
	Stage = EPetAIScenarioStage::Waiting;
	ElapsedSeconds = 0.f;
	Summary.Reset();
	LiveDetail.Reset();
	bLastCleanupSucceeded = true;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::FailAndCleanup(const FString& Reason, EPetAIScenarioStage TerminalStage)
{
	UE_LOG(LogTemp, Error, TEXT("[FPetAIWorldScenarioRunner] 시나리오 종료(실패/시간초과) Id=%s ExecutionId=%s 사유=%s"),
		*ScenarioId.ToString(), *ExecutionId.ToString(), *Reason);
	const bool bCleanupOk = Cleanup();
	Stage = TerminalStage;
	Summary = Reason;
	LiveDetail = bCleanupOk ? TEXT("정리 완료") : TEXT("정리 실패");
	FPetAIScenarioResult Result;
	Result.bFinished = true;
	Result.bPassed = false;
	Result.bTimedOut = (TerminalStage == EPetAIScenarioStage::TimedOut);
	Result.bSkipped = (TerminalStage == EPetAIScenarioStage::Skipped);
	Result.bCleanupSucceeded = bCleanupOk;
	Result.Summary = Reason;
	return Result;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickScenario(float DeltaSeconds)
{
	if (!bRunning)
	{
		FPetAIScenarioResult Result;
		Result.bFinished = true;
		Result.bPassed = false;
		Result.Summary = TEXT("실행 중인 시나리오 없음");
		return Result;
	}

	ElapsedSeconds += DeltaSeconds;
	if (ElapsedSeconds >= TimeoutSeconds)
	{
		FString Diagnostics;
		if (ScenarioId == ReturnScenarioId && Manager.IsValid())
		{
			Diagnostics = FString::Printf(TEXT(" P04 단계=%d 복귀 관측=%d 결과=%d"),
				ReturnCheck, ObservedReturningPets.Num(), RecallResults.Num());
			for (const APetCompanionCharacter* Pet : Manager->GetPetList())
			{
				if (!IsValid(Pet))
				{
					continue;
				}
				const APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
				Diagnostics += FString::Printf(TEXT(" 슬롯=%d 위치=%s 행동=%d"),
					Manager->FindPetSlot(Pet->GetPetInstanceId()), *Pet->GetNavAgentLocation().ToCompactString(),
					AI ? static_cast<int32>(AI->GetActiveExecutionKey().Action) : -1);
			}
		}
		return FailAndCleanup(
			FString::Printf(TEXT("시나리오 제한 시간 초과(%.2fs)%s"), TimeoutSeconds, *Diagnostics),
			EPetAIScenarioStage::TimedOut);
	}

	// 자체 격리 World를 소유한 경우 매 프레임 틱 진행
	if (OwnedWorld && !OwnedWorld->bIsTearingDown)
	{
		++GFrameCounter;
		OwnedWorld->Tick(LEVELTICK_All, FMath::Max(DeltaSeconds, 0.016f));
	}

	UWorld* ActiveWorld = World.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || ActiveWorld->bIsTearingDown || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("실행 중 월드 또는 Manager가 무효화됨"));
	}

	// 현재 실행의 비동기 스폰 결과 접수
	if (Stage == EPetAIScenarioStage::PreparingPilot || Stage == EPetAIScenarioStage::PreparingZeroHP)
	{
		if (!PendingSpawn || PendingSpawn->ExecutionId != ExecutionId || PendingSpawn->RequestId != SpawnRequestId)
		{
			return {};
		}

		APetCompanionCharacter* SpawnedPet = PendingSpawn->Pet.Get();
		PendingSpawn.Reset();
		SpawnRequestId.Invalidate();
		if (!IsValid(SpawnedPet) || !SpawnedPet->IsPetReady())
		{
			return FailAndCleanup(Stage == EPetAIScenarioStage::PreparingPilot
				? TEXT("Pilot Pet 시작 무기 준비 또는 스폰 실패") : TEXT("초기 HP 0 Pet 준비 또는 스폰 실패"));
		}

		if (Stage == EPetAIScenarioStage::PreparingZeroHP)
		{
			ZeroHPPet = SpawnedPet;
			const APetCompanionAIController* ZeroHPAI = Cast<APetCompanionAIController>(SpawnedPet->GetController());
			if (SpawnedPet->IsPetAlive() || !IsValid(ZeroHPAI)
				|| (ZeroHPAI->GetBrainComponent() && ZeroHPAI->GetBrainComponent()->IsRunning()))
			{
				return FailAndCleanup(TEXT("초기 HP 0 Pet의 Downed 상태 또는 AI 정지 확인 실패"));
			}
			Stage = EPetAIScenarioStage::Cleanup;
			return {};
		}

		if (OwnedWorld && SpawnedPet->GetCharacterMovement())
		{
			// 바닥이 없는 격리 World의 낙하 제외
			SpawnedPet->GetCharacterMovement()->GravityScale = 0.f;
			SpawnedPet->GetCharacterMovement()->StopMovementImmediately();
		}
		if (NeedsFourPetsScenario(ScenarioId) && ActiveManager->GetPetCount() < 4)
		{
			if (!AlivePet.IsValid())
			{
				AlivePet = SpawnedPet;
			}
			if (!RequestPetSpawn(*ActiveManager, *PilotData.Get()))
			{
				return FailAndCleanup(TEXT("P04 네 슬롯 시험의 추가 Pet 스폰 요청 거부"));
			}
			return {};
		}

		if (!AlivePet.IsValid())
		{
			AlivePet = SpawnedPet;
		}
		InitialAliveLocation = SpawnedPet->GetActorLocation();
		IdleStartSeconds = ElapsedSeconds;
		if (ScenarioId == ReturnScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyReturn;
		}
		else if (ScenarioId == BoundaryScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyBoundary;
		}
		else if (ScenarioId == TerrainScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyTerrain;
		}
		else if (ScenarioId == RoamScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyRoam;
		}
		else if (ScenarioId == TargetRetentionScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyTargetRetention;
		}
		else if (ScenarioId == GuardCombatScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyGuardCombat;
		}
		else if (ScenarioId == FreeRoamCombatScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyFreeRoamCombat;
		}
		else if (ScenarioId == CastProtectionScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyCastProtection;
		}
		else if (ScenarioId == StopSkillTacticsScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyStopSkillTactics;
		}
		else if (ScenarioId == SkillApproachInvalidationScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifySkillApproachInvalidation;
		}
		else
		{
			Stage = EPetAIScenarioStage::ObserveIdle;
		}
	}

	APetCompanionCharacter* Pet = AlivePet.Get();
	if (!IsValid(Pet))
	{
		return FailAndCleanup(TEXT("실행 중 Pilot Pet이 무효화됨"));
	}

	if (Stage == EPetAIScenarioStage::Cleanup)
	{
		ActiveManager->RemovePet(Pet);
		ActiveManager->RemovePet(ZeroHPPet.Get());
		if (ActiveManager->GetPetCount() != 0)
		{
			return FailAndCleanup(TEXT("제거 후 PetManager 보유 목록 잔류"));
		}
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T03b Idle·Downed·초기HP0·정리 검증 통과");
		LiveDetail = TEXT("모든 T03b 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	APetCompanionAIController* AI = Cast<APetCompanionAIController>(Pet->GetController());
	if (!IsValid(AI))
	{
		return FailAndCleanup(TEXT("Pet AIController가 무효함"));
	}

	if (Stage == EPetAIScenarioStage::VerifyReturn)
	{
		return TickReturnScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyBoundary)
	{
		return TickBoundaryScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyTerrain)
	{
		return TickTerrainScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyRoam)
	{
		return TickRoamScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyTargetRetention)
	{
		return TickTargetRetentionScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyGuardCombat)
	{
		return TickGuardCombatScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyFreeRoamCombat)
	{
		return TickFreeRoamCombatScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyCastProtection)
	{
		return TickCastProtectionScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyStopSkillTactics)
	{
		return TickStopSkillTacticsScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifySkillApproachInvalidation)
	{
		return TickSkillApproachInvalidationScenario(*Pet, *AI);
	}

	// 1단계: Alive 상태에서 Idle 유지·변위 허용오차·단일 ST Brain 확인
	if (Stage == EPetAIScenarioStage::ObserveIdle)
	{
		UStateTreeAIComponent* STComp = Cast<UStateTreeAIComponent>(AI->GetBrainComponent());
		if (!STComp || !STComp->IsRunning())
		{
			return FailAndCleanup(TEXT("Alive 시험 Pet의 단일 StateTreeAIComponent가 실행 중이 아님"));
		}

		if (AI->GetActiveExecutionKey().Action != EPetAIAction::Idle)
		{
			return FailAndCleanup(TEXT("명령과 적이 없는 상태에서 활성 Leaf가 Idle이 아님"));
		}

		const float Displacement = FVector::Dist(Pet->GetActorLocation(), InitialAliveLocation);
		if (Displacement > T03bIdleDisplacementToleranceCm)
		{
			return FailAndCleanup(FString::Printf(TEXT("Idle 변위 허용오차 초과: %.2fcm"), Displacement));
		}

		if (const UPathFollowingComponent* PathComp = AI->GetPathFollowingComponent())
		{
			if (PathComp->GetStatus() != EPathFollowingStatus::Idle)
			{
				return FailAndCleanup(TEXT("Idle 상태에서 이동 요청이 활성화됨"));
			}
		}

		if (Pet->GetCombatComponent() && Pet->GetCombatComponent()->GetCurrentTarget() != nullptr)
		{
			return FailAndCleanup(TEXT("Idle 상태에서 공격 대상이 존재함"));
		}

		if (ElapsedSeconds - IdleStartSeconds >= T03bIdleObserveDurationSeconds)
		{
			Stage = EPetAIScenarioStage::VerifyDowned;
		}
		return {};
	}

	// 2단계: Downed 전환·명령 거부 및 초기 HP 0 스폰 요청
	if (Stage == EPetAIScenarioStage::VerifyDowned)
	{
		const float Applied = Pet->TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
		if (Applied <= 0.f || Pet->IsPetAlive())
		{
			return FailAndCleanup(TEXT("치명 피해 후 Downed 전이 실패"));
		}

		if (AI->GetBrainComponent() && AI->GetBrainComponent()->IsRunning())
		{
			return FailAndCleanup(TEXT("Downed 이후 BrainComponent가 정지하지 않음"));
		}

		if (Pet->GetCharacterMovement() && Pet->GetCharacterMovement()->MovementMode != MOVE_None)
		{
			return FailAndCleanup(TEXT("Downed 이후 이동 비활성화 누락"));
		}

		if (Pet->GetCombatComponent() && Pet->GetCombatComponent()->GetCurrentTarget() != nullptr)
		{
			return FailAndCleanup(TEXT("Downed 이후 공격 대상 잔류"));
		}

		// Downed Pet에 대한 명령 거부 확인
		FPetCommand Command;
		Command.Kind = EPetCommandKind::SetTactic;
		Command.Tactic = EPetTactic::Free;
		const TArray<FPetCommandDispatchResult> Results = ActiveManager->DispatchSelected(Command);
		if (Results.Num() != 1
			|| Results[0].Result.Outcome != EPetCommandOutcome::Rejected
			|| Results[0].Result.Reason != EPetCommandReason::Downed)
		{
			return FailAndCleanup(TEXT("Downed Pet 명령이 Downed 사유로 거부되지 않음"));
		}

		// 비동기 요청이 참조하는 임시 DA 보존
		ZeroHPData.Reset(DuplicateObject<UPetBaseDataAsset>(PilotData.Get(), GetTransientPackage()));
		if (!ZeroHPData.IsValid())
		{
			return FailAndCleanup(TEXT("초기 HP 0 시험 DA 복제 실패"));
		}
		ZeroHPData->BaseStats.BaseValues.Add(EPetStatType::MaxHealth, 0.f);
		Stage = EPetAIScenarioStage::PreparingZeroHP;
		if (!RequestPetSpawn(*ActiveManager, *ZeroHPData.Get()))
		{
			return FailAndCleanup(TEXT("초기 HP 0 Pet 스폰 요청 거부"));
		}
		return {};
	}

	return FailAndCleanup(TEXT("시험 실행 단계가 유효하지 않음"));
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickReturnScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(Owner) || !IsValid(ActiveManager) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("P04 시험 Owner 또는 Pilot 데이터 무효"));
	}

	const FPetReturnSettings& Settings = PilotData->ReturnSettings;
	const double DistanceSq = FVector::DistSquared(Pet.GetNavAgentLocation(), Owner->GetNavAgentLocation());
	if (ReturnCheck == 0)
	{
		// 같은 위치의 엔진 MoveTo가 반환 전에 결과를 알리는지 검증
		UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
		if (!PathFollowing)
		{
			return FailAndCleanup(TEXT("T04e PathFollowingComponent 누락"));
		}
		FAIRequestID EarlyId = FAIRequestID::InvalidRequest;
		int32 ImmediateCompletions = 0;
		const FDelegateHandle Handle = PathFollowing->OnRequestFinished.AddLambda(
			[&EarlyId, &ImmediateCompletions](FAIRequestID Id, const FPathFollowingResult& Result)
			{
				if (Result.IsSuccess())
				{
					EarlyId = Id;
					++ImmediateCompletions;
				}
			});
		FAIMoveRequest SameLocation(Pet.GetNavAgentLocation());
		SameLocation.SetProjectGoalLocation(false).SetAcceptanceRadius(100.f);
		const FPathFollowingRequestResult Immediate = AI.MoveTo(SameLocation);
		PathFollowing->OnRequestFinished.Remove(Handle);
		if (Immediate.Code != EPathFollowingRequestResult::AlreadyAtGoal
			|| ImmediateCompletions != 1 || EarlyId != Immediate.MoveId)
		{
			return FailAndCleanup(TEXT("T04e AlreadyAtGoal 조기 통지 또는 반환 ID 불일치"));
		}

		ImmediateMoveId = static_cast<uint32>(Immediate.MoveId);

		// 네 슬롯을 Nav 시작점에 분산한 뒤 동일 Player Anchor의 대형 복귀 확인
		const FVector StartOffsets[] = {
			FVector(1200., -350., 0.), FVector(1200., 350., 0.),
			FVector(-1200., -350., 0.), FVector(-1200., 350., 0.)
		};
		const auto& Pets = ActiveManager->GetPetList();
		if (Pets.Num() != UE_ARRAY_COUNT(StartOffsets))
		{
			return FailAndCleanup(TEXT("Follow 복귀 시험의 슬롯 4개 등록 실패"));
		}
		for (int32 Index = 0; Index < Pets.Num(); ++Index)
		{
			APetCompanionCharacter* SlotPet = Pets[Index];
			const int32 Slot = ActiveManager->FindPetSlot(SlotPet->GetPetInstanceId());
			if (Slot != Index + 1)
			{
				return FailAndCleanup(TEXT("Follow 복귀 시험의 고정 슬롯 불일치"));
			}
			const FVector Start = Owner->GetActorLocation() + StartOffsets[Index];
			const APetCompanionAIController* SlotAI = Cast<APetCompanionAIController>(SlotPet->GetController());
			FVector Projected;
			if (!SlotAI || !SlotAI->ResolveReachablePoint(Start, Projected) || !SlotPet->TeleportTo(Start, SlotPet->GetActorRotation()))
			{
				return FailAndCleanup(TEXT("Follow 복귀 시작점에 도달할 수 없음"));
			}
		}
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 1)
	{
		UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
		if (AI.GetActiveExecutionKey().Action == EPetAIAction::Returning && !bInjectedStaleMove && PathFollowing && PathFollowing->GetStatus() == EPathFollowingStatus::Moving)
		{
			const FAIRequestID RunningId = PathFollowing->GetCurrentRequestId();
			PathFollowing->OnRequestFinished.Broadcast(FAIRequestID(ImmediateMoveId),
				FPathFollowingResult(EPathFollowingResult::Aborted, FPathFollowingResultFlags::OwnerFinished));
			bInjectedStaleMove = true;
			if (PathFollowing->GetCurrentRequestId() != RunningId)
			{
				return FailAndCleanup(TEXT("이전 Abort 통지 후 현재 이동 ID가 교체됨"));
			}
		}
		bool bAllArrived = true;
		for (const APetCompanionCharacter* SlotPet : ActiveManager->GetPetList())
		{
			const APetCompanionAIController* SlotAI = Cast<APetCompanionAIController>(SlotPet->GetController());
			if (!SlotAI)
			{
				return FailAndCleanup(TEXT("Follow 복귀 시험의 슬롯 Controller 누락"));
			}
			if (SlotAI->GetActiveExecutionKey().Action == EPetAIAction::Returning)
			{
				ObservedReturningPets.Add(SlotPet->GetPetInstanceId());
			}
			const int32 Slot = ActiveManager->FindPetSlot(SlotPet->GetPetInstanceId());
			if (Slot < 1 || !Settings.FollowOffsets.IsValidIndex(Slot - 1))
			{
				return FailAndCleanup(TEXT("Follow 복귀 시험의 대형 오프셋 누락"));
			}
			const FVector Anchor = Owner->GetNavAgentLocation();
			const FRotator Facing(0., Owner->GetActorRotation().Yaw, 0.);
			const FVector Formation = Anchor + Facing.RotateVector(Settings.FollowOffsets[Slot - 1]);
			bAllArrived &= SlotAI->GetActiveExecutionKey().Action == EPetAIAction::Idle
				&& FVector::DistSquared(SlotPet->GetNavAgentLocation(), Anchor) <= FMath::Square(Settings.ArrivalRadius)
				&& FVector::DistSquaredXY(SlotPet->GetNavAgentLocation(), Formation) <= FMath::Square(75.);
		}
		if (ObservedReturningPets.Num() == 4 && !bShiftedFollowAnchor)
		{
			if (!Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0., 110., 0.)))
			{
				return FailAndCleanup(TEXT("이동 중 Follow Anchor 재배치 실패"));
			}
			bShiftedFollowAnchor = true;
			return {};
		}
		if (!bShiftedFollowAnchor || !bAllArrived)
		{
			return {};
		}

		if (!bInjectedStaleMove)
		{
			return FailAndCleanup(TEXT("이전 완료 통지를 대조할 활성 이동이 없었음"));
		}
		ActiveManager->SelectPetSlot(1);
		FPetCommand Guard;
		Guard.Kind = EPetCommandKind::SetTactic;
		Guard.Tactic = EPetTactic::Guard;
		Guard.GuardLocation = Pet.GetNavAgentLocation();
		const TArray<FPetCommandDispatchResult> SetGuard = ActiveManager->DispatchSelected(Guard);
		const TOptional<FVector> Anchor = Pet.GetCommandState().GuardLocation;
		if (SetGuard.Num() != 1 || SetGuard[0].Result.Outcome != EPetCommandOutcome::Accepted || !Anchor.IsSet())
		{
			return FailAndCleanup(TEXT("Follow 복귀 뒤 유효 Guard 지점 등록 실패"));
		}

		Guard.GuardLocation = Owner->GetActorLocation() + FVector(0., 0., 1000.);
		const TArray<FPetCommandDispatchResult> Rejected = ActiveManager->DispatchSelected(Guard);
		if (Rejected.Num() != 1 || Rejected[0].Result.Reason != EPetCommandReason::PathFailed
			|| Pet.GetCommandState().GuardLocation != Anchor)
		{
			return FailAndCleanup(TEXT("무효 Guard 요청이 기존 Anchor에 영향을 줌"));
		}

		FPetCommand Stop;
		Stop.Kind = EPetCommandKind::SetStop;
		Stop.bEnabled = true;
		ActiveManager->DispatchSelected(Stop);

		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			for (const FPetCommandResult& Result : Results)
			{
				if (Result.OrderSequence == RecallOrderSequence
					&& (Result.Outcome == EPetCommandOutcome::Completed || Result.Outcome == EPetCommandOutcome::Failed))
				{
					RecallResults.Add(Result);
				}
			}
		});
		FPetCommand Recall;
		Recall.Kind = EPetCommandKind::Recall;
		const TArray<FPetCommandDispatchResult> Receipt = ActiveManager->DispatchSelected(Recall);
		if (Receipt.Num() != 1 || Receipt[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("Guard+Stop 중 Recall 수락 실패"));
		}
		RecallOrderSequence = Receipt[0].Result.OrderSequence;
		++ReturnCheck;
		return {};
	}

	const FPetCommandState& State = Pet.GetCommandState();
	if (State.Active.IsSet())
	{
		return {};
	}
	if (ReturnCheck == 2)
	{
		if (State.Tactic != EPetTactic::Guard || !State.bStop || !State.GuardLocation.IsSet()
			|| RecallResults.Num() != 1 || RecallResults[0].Outcome != EPetCommandOutcome::Completed
			|| DistanceSq > FMath::Square(Settings.ArrivalRadius))
		{
			return FailAndCleanup(TEXT("Recall 종결 뒤 도착 또는 Guard·Stop 보존 실패"));
		}

		// Guard+Stop 상태에서 외부로 이동시켜 기존 Anchor 복귀를 관찰
		const FVector Start = Owner->GetActorLocation() + FVector(1200., -250., 0.);
		FVector Projected;
		if (!AI.ResolveReachablePoint(Start, Projected) || !Pet.TeleportTo(Start, Pet.GetActorRotation()))
		{
			return FailAndCleanup(TEXT("Guard 경계 바깥 시험 위치 설정 실패"));
		}
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 3)
	{
		bObservedGuardReturn |= AI.GetActiveExecutionKey().Action == EPetAIAction::Returning;
		if (!bObservedGuardReturn || AI.GetActiveExecutionKey().Action != EPetAIAction::Idle
			|| !State.GuardLocation.IsSet()
			|| FVector::DistSquared(Pet.GetNavAgentLocation(), State.GuardLocation.GetValue()) > FMath::Square(Settings.ArrivalRadius))
		{
			return {};
		}

		// Player를 Nav 투영 범위 밖으로 옮겨 명시 Recall 실패 1회 확인
		if (!Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0., 0., 1000.)))
		{
			return FailAndCleanup(TEXT("도달 불가 Recall 위치로 시험 Owner 이동 실패"));
		}
		FPetCommand Recall;
		Recall.Kind = EPetCommandKind::Recall;
		const TArray<FPetCommandDispatchResult> Receipt = ActiveManager->DispatchSelected(Recall);
		if (Receipt.Num() != 1 || Receipt[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("도달 불가 Recall 시험 수락 실패"));
		}
		RecallOrderSequence = Receipt[0].Result.OrderSequence;
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 4)
	{
		if (State.Tactic != EPetTactic::Guard || !State.bStop || !State.GuardLocation.IsSet()
			|| RecallResults.Num() != 2 || RecallResults[1].Outcome != EPetCommandOutcome::Failed
			|| RecallResults[1].Reason != EPetCommandReason::PathFailed)
		{
			return FailAndCleanup(TEXT("도달 불가 Recall의 단일 실패 결과 또는 Guard·Stop 보존 확인 실패"));
		}

		// Nav 밖의 Player를 Follow해 실패해도 공격 없이 복귀 제한을 유지
		FPetCommand Follow;
		Follow.Kind = EPetCommandKind::SetTactic;
		Follow.Tactic = EPetTactic::Follow;
		ActiveManager->DispatchSelected(Follow);
		FreeStopObservedAt = ElapsedSeconds;
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 5)
	{
		if (ElapsedSeconds - FreeStopObservedAt < 1.25f
			|| AI.GetActiveExecutionKey().Action != EPetAIAction::Idle)
		{
			return {};
		}

		const UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
		if (DistanceSq <= FMath::Square(Settings.ReturnStartRadius) || !PathFollowing
			|| PathFollowing->GetStatus() != EPathFollowingStatus::Idle
			|| (Pet.GetCombatComponent() && Pet.GetCombatComponent()->GetCurrentTarget()))
		{
			return FailAndCleanup(TEXT("자율 복귀 실패 대기 중 경로·공격 상태 불일치"));
		}

		// 사용자 명령을 추가하지 않고 Player만 Nav 영역으로 복구
		if (!Owner->SetActorLocation(Owner->GetActorLocation() + FVector(1000., 0., -1000.)))
		{
			return FailAndCleanup(TEXT("자율 복귀 재평가용 Player 위치 복구 실패"));
		}
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 6)
	{
		bObservedRecoveredReturn |= AI.GetActiveExecutionKey().Action == EPetAIAction::Returning;
		if (!bObservedRecoveredReturn || AI.GetActiveExecutionKey().Action != EPetAIAction::Idle
			|| DistanceSq > FMath::Square(Settings.ArrivalRadius))
		{
			return {};
		}

		FPetCommand Free;
		Free.Kind = EPetCommandKind::SetTactic;
		Free.Tactic = EPetTactic::Free;
		ActiveManager->DispatchSelected(Free);
		FreeStopLocation = Pet.GetActorLocation();
		FreeStopObservedAt = ElapsedSeconds;
		++ReturnCheck;
		return {};
	}
	if (ElapsedSeconds - FreeStopObservedAt < 0.5f)
	{
		return {};
	}
	if (State.Tactic != EPetTactic::Free || !State.bStop || RecallResults.Num() != 2
		|| AI.GetActiveExecutionKey().Action != EPetAIAction::Idle
		|| FVector::DistSquared(Pet.GetActorLocation(), FreeStopLocation) > FMath::Square(5.))
	{
		return FailAndCleanup(TEXT("Free+Stop 대기 또는 Recall 결과 고유성 확인 실패"));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("P04 네 슬롯 Follow·Guard 복귀·Recall 성공/실패·자율 복구·Free+Stop 검증 통과");
	LiveDetail = TEXT("모든 P04 Return 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickBoundaryScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	if (!IsValid(Owner) || !IsValid(ActiveManager) || !Data)
	{
		return FailAndCleanup(TEXT("T04a 경계 반복 시나리오 컨텍스트 무효"));
	}

	const FPetReturnSettings& Settings = Data->ReturnSettings;
	const TArray<TObjectPtr<APetCompanionCharacter>>& Pets = ActiveManager->GetPetList();
	if (Pets.Num() != 4)
	{
		return FailAndCleanup(TEXT("T04a 네 슬롯 Pet 수 불일치"));
	}

	// 단계 0: Owner를 ReturnStartRadius 바깥(+1200cm)으로 이동시켜 4마리 Returning 진입 유도
	if (ScenarioStep == 0)
	{
		if (!Owner->SetActorLocation(Owner->GetActorLocation() + FVector(1200., 0., 0.)))
		{
			return FailAndCleanup(TEXT("T04a 초기 Owner 이동 실패"));
		}
		LiveDetail = TEXT("단계 0: 4마리 Returning 진입 및 도착 반경 내 진행 경로 유지 확인 중");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 도착 반경 진입 시 진행 중인 경로 유지 관찰 및 4마리 정착 대기
	if (ScenarioStep == 1)
	{
		bool bAllSettled = true;
		for (APetCompanionCharacter* Member : Pets)
		{
			APetCompanionAIController* MemberAI = IsValid(Member) ? Cast<APetCompanionAIController>(Member->GetController()) : nullptr;
			if (!MemberAI)
			{
				return FailAndCleanup(TEXT("T04a 슬롯 AIController 무효"));
			}

			const double DistSq = FVector::DistSquared(Member->GetNavAgentLocation(), Owner->GetNavAgentLocation());
			const bool bIsReturning = MemberAI->GetActiveExecutionKey().Action == EPetAIAction::Returning;
			if (bIsReturning)
			{
				ObservedReturningPets.Add(Member->GetPetInstanceId());
				if (DistSq <= FMath::Square(Settings.ArrivalRadius) && MemberAI->GetActiveReturnMoveId().IsValid())
				{
					bObservedInFlightInsideArrival = true;
				}
			}

			if (!ObservedReturningPets.Contains(Member->GetPetInstanceId())
				|| bIsReturning
				|| DistSq > FMath::Square(Settings.ArrivalRadius))
			{
				bAllSettled = false;
			}
		}

		if (!bAllSettled)
		{
			return {};
		}

		if (!bObservedInFlightInsideArrival)
		{
			return FailAndCleanup(TEXT("T04a 도착 반경 진입 중 활성 대형 이동 유지 미관측"));
		}

		// 정착 기준선 DestinationRevision 기록 후 소폭(30cm) Owner 미세 이동 1차 수행
		BaselineRevisions.Reset();
		for (APetCompanionCharacter* Member : Pets)
		{
			if (const APetCompanionAIController* MemberAI = Cast<APetCompanionAIController>(Member->GetController()))
			{
				BaselineRevisions.Add(Member->GetPetInstanceId(), MemberAI->GetDestinationRevision());
			}
		}

		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(30., 0., 0.));
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("단계 2: 소폭 Owner 왕복 중 불필요한 재요청 0회 검증 중");
		++ScenarioStep;
		return {};
	}

	// 단계 2: 미세 왕복(30cm) 동안 Returning 재진입 및 DestinationRevision 증가 0회 확인
	if (ScenarioStep == 2)
	{
		for (APetCompanionCharacter* Member : Pets)
		{
			const APetCompanionAIController* MemberAI = Cast<APetCompanionAIController>(Member->GetController());
			const uint64* BaseRev = Member ? BaselineRevisions.Find(Member->GetPetInstanceId()) : nullptr;
			if (!MemberAI || !BaseRev)
			{
				return FailAndCleanup(TEXT("T04a 기준선 revision 조회 실패"));
			}
			if (MemberAI->GetActiveExecutionKey().Action == EPetAIAction::Returning
				|| MemberAI->GetDestinationRevision() != *BaseRev)
			{
				return FailAndCleanup(FString::Printf(
					TEXT("T04a 소폭 이동 중 불필요한 재요청 발생 Pet=%s 기준Rev=%llu 현재Rev=%llu"),
					*Member->GetName(), *BaseRev, MemberAI->GetDestinationRevision()));
			}
		}

		if (ElapsedSeconds - StepObservedAt < 0.6f)
		{
			return {};
		}

		// 반대 방향 미세 이동 2차 확인 후 2차 경계 이탈(+1000cm)
		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(-30., 0., 0.));
		StepObservedAt = ElapsedSeconds;
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 3)
	{
		for (APetCompanionCharacter* Member : Pets)
		{
			const APetCompanionAIController* MemberAI = Cast<APetCompanionAIController>(Member->GetController());
			const uint64* BaseRev = Member ? BaselineRevisions.Find(Member->GetPetInstanceId()) : nullptr;
			if (!MemberAI || !BaseRev
				|| MemberAI->GetActiveExecutionKey().Action == EPetAIAction::Returning
				|| MemberAI->GetDestinationRevision() != *BaseRev)
			{
				return FailAndCleanup(TEXT("T04a 2차 소폭 왕복 중 불필요한 재요청 발생"));
			}
		}

		if (ElapsedSeconds - StepObservedAt < 0.5f)
		{
			return {};
		}

		// ReturnStartRadius 바깥으로 재이동하여 정상 재복귀 확인
		ObservedReturningPets.Reset();
		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(-1100., 0., 0.));
		LiveDetail = TEXT("단계 3: 2차 경계 이탈 후 4마리 정상 재복귀 대기 중");
		++ScenarioStep;
		return {};
	}

	bool bAllReSettled = true;
	for (APetCompanionCharacter* Member : Pets)
	{
		const APetCompanionAIController* MemberAI = Cast<APetCompanionAIController>(Member->GetController());
		if (!MemberAI)
		{
			return FailAndCleanup(TEXT("T04a 재복귀 AIController 무효"));
		}
		if (MemberAI->GetActiveExecutionKey().Action == EPetAIAction::Returning)
		{
			ObservedReturningPets.Add(Member->GetPetInstanceId());
		}
		if (!ObservedReturningPets.Contains(Member->GetPetInstanceId())
			|| MemberAI->GetActiveExecutionKey().Action != EPetAIAction::Idle
			|| FVector::DistSquared(Member->GetNavAgentLocation(), Owner->GetNavAgentLocation()) > FMath::Square(Settings.ArrivalRadius))
		{
			bAllReSettled = false;
		}
	}

	if (!bAllReSettled)
	{
		return {};
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T04a 4마리 도착 반경 내 진행 경로 유지·미세 왕복 재요청 0회·재이탈 복귀 검증 통과");
	LiveDetail = TEXT("모든 T04a 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickTerrainScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	UWorld* ActiveWorld = World.Get();
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(ActiveWorld);
	if (!IsValid(Owner) || !IsValid(ActiveManager) || !Data || !Navigation)
	{
		return FailAndCleanup(TEXT("T04c/T04d 지형 시나리오 컨텍스트 무효"));
	}

	const FPetReturnSettings& Settings = Data->ReturnSettings;

	// 단계 0: 섬 A/B 양 끝점 투영 가능, 완전 경로 불가, 부분 경로 반환 검증 후 IslandB에서 Recall 발령
	if (ScenarioStep == 0)
	{
		const ANavigationData* NavData = Navigation->GetNavDataForProps(Pet.GetNavAgentPropertiesRef(), FixtureIslandALocation);
		FNavLocation ProjectedA;
		FNavLocation ProjectedB;
		if (!NavData
			|| !Navigation->ProjectPointToNavigation(FixtureIslandALocation, ProjectedA, FVector(150., 150., 200.), NavData)
			|| !Navigation->ProjectPointToNavigation(FixtureIslandBLocation, ProjectedB, FVector(150., 150., 200.), NavData))
		{
			return FailAndCleanup(TEXT("T04c 단절 섬 A/B Nav 투영 실패 (NavMesh 빌드 여부 확인 필요)"));
		}

		FPathFindingQuery CompleteQuery(&AI, *NavData, ProjectedA.Location, ProjectedB.Location, NavData->GetDefaultQueryFilter());
		CompleteQuery.SetAllowPartialPaths(false);
		const FPathFindingResult CompletePath = Navigation->FindPathSync(CompleteQuery);
		if (CompletePath.IsSuccessful() && !CompletePath.IsPartial())
		{
			return FailAndCleanup(TEXT("T04c 섬 A/B 사이에 완전 경로가 존재함 (두 섬의 NavMesh가 단절되어야 함)"));
		}

		FPathFindingQuery PartialQuery(&AI, *NavData, ProjectedA.Location, ProjectedB.Location, NavData->GetDefaultQueryFilter());
		PartialQuery.SetAllowPartialPaths(true);
		const FPathFindingResult PartialPath = Navigation->FindPathSync(PartialQuery);
		if (!PartialPath.IsPartial())
		{
			return FailAndCleanup(TEXT("T04c 단절 섬 부분 경로 질의가 IsPartial을 반환하지 않음"));
		}

		Pet.TeleportTo(ProjectedA.Location + FVector(0., 0., 90.), Pet.GetActorRotation());
		Owner->SetActorLocation(ProjectedB.Location + FVector(0., 0., 90.));

		FPetCommand Stop;
		Stop.Kind = EPetCommandKind::SetStop;
		Stop.bEnabled = true;
		ActiveManager->DispatchSelected(Stop);

		RecallResults.Reset();
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			for (const FPetCommandResult& Result : Results)
			{
				if (Result.OrderSequence == RecallOrderSequence
					&& (Result.Outcome == EPetCommandOutcome::Completed || Result.Outcome == EPetCommandOutcome::Failed))
				{
					RecallResults.Add(Result);
				}
			}
		});

		FPetCommand Recall;
		Recall.Kind = EPetCommandKind::Recall;
		const TArray<FPetCommandDispatchResult> Receipt = ActiveManager->DispatchSelected(Recall);
		if (Receipt.Num() != 1 || Receipt[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T04c 단절 섬 Recall 수락 실패"));
		}
		RecallOrderSequence = Receipt[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: 단절 섬 Recall 제한 재시도 후 PathFailed 1회 대기 중");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 단절 섬 Recall의 PathFailed 1회 확인 후 Owner를 섬 A로 복귀시켜 자율 복구 확인
	if (ScenarioStep == 1)
	{
		if (Pet.GetCommandState().Active.IsSet())
		{
			return {};
		}

		if (RecallResults.Num() != 1 || RecallResults[0].Outcome != EPetCommandOutcome::Failed
			|| RecallResults[0].Reason != EPetCommandReason::PathFailed)
		{
			return FailAndCleanup(TEXT("T04c 단절 섬 Recall 실패 결과(PathFailed 1회) 불일치"));
		}

		// 구 요청 ID 위조 완료 통지 주입 + Owner를 도달 가능한 섬 A 가장자리로 이동
		if (UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent())
		{
			PathFollowing->OnRequestFinished.Broadcast(FAIRequestID(987654), FPathFollowingResult(EPathFollowingResult::Aborted));
		}

		Owner->SetActorLocation(FixtureIslandALocation + FVector(200., 0., 0.));
		FPetCommand Follow;
		Follow.Kind = EPetCommandKind::SetTactic;
		Follow.Tactic = EPetTactic::Follow;
		ActiveManager->DispatchSelected(Follow);
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("단계 2: Owner 섬 A 복귀 후 자율 복구 및 T04d 협소 단차 검증 준비 중");
		++ScenarioStep;
		return {};
	}

	// 단계 2: T04d 협소 단차 중심점 폴백 및 무효 Guard Anchor 보존 검증
	if (ScenarioStep == 2)
	{
		if (ElapsedSeconds - StepObservedAt < 0.5f)
		{
			return {};
		}

		// NarrowLedge 중심점 투영 및 유효 Guard 등록 → 무효 Guard 거부 시 기존 Anchor 보존 확인
		FVector ProjectedLedge;
		Owner->SetActorLocation(FixtureNarrowLedgeLocation);
		Pet.TeleportTo(FixtureNarrowLedgeLocation, Pet.GetActorRotation());
		if (!AI.ResolveReachablePoint(FixtureNarrowLedgeLocation, ProjectedLedge))
		{
			return FailAndCleanup(TEXT("T04d 협소 단차(PetAI_P04Fixture_NarrowLedge) 중심점 Nav 투영 실패"));
		}

		FPetCommand Guard;
		Guard.Kind = EPetCommandKind::SetTactic;
		Guard.Tactic = EPetTactic::Guard;
		Guard.GuardLocation = ProjectedLedge;
		const TArray<FPetCommandDispatchResult> ValidGuard = ActiveManager->DispatchSelected(Guard);
		if (ValidGuard.Num() != 1 || ValidGuard[0].Result.Outcome != EPetCommandOutcome::Accepted
			|| !Pet.GetCommandState().GuardLocation.IsSet())
		{
			return FailAndCleanup(TEXT("T04d 협소 단차 중심점 Guard 등록 실패"));
		}
		const FVector SavedAnchor = Pet.GetCommandState().GuardLocation.GetValue();

		// 중심·오프셋 모두 무효인 외부 좌표로 Guard 지정 시 실패 및 기존 Anchor 보존
		Guard.GuardLocation = FixtureNarrowLedgeLocation + FVector(0., 0., 1000.);
		const TArray<FPetCommandDispatchResult> InvalidGuard = ActiveManager->DispatchSelected(Guard);
		if (InvalidGuard.Num() != 1 || InvalidGuard[0].Result.Reason != EPetCommandReason::PathFailed
			|| Pet.GetCommandState().GuardLocation.GetValue() != SavedAnchor)
		{
			return FailAndCleanup(TEXT("T04d 무효 Guard 지정 시 기존 Anchor 보존 실패"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T04c 단절 섬 부분 경로·Recall PathFailed·자율 복구 및 T04d 협소 단차 Guard 보존 검증 통과");
		LiveDetail = TEXT("모든 T04c/T04d 지형 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickRoamScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	if (!Data || !Data->RoamSettings.IsValid())
	{
		return FailAndCleanup(TEXT("T04f 배회 설정이 유효하지 않음"));
	}

	// 1. 정상 NavMesh 구역에서 도달 가능·MinRoamDistance 이상 후보 반환 확인
	const FVector Origin = Pet.GetNavAgentLocation();
	FVector RoamPoint = FVector::ZeroVector;
	int32 AttemptsUsed = 0;
	if (!AI.FindBoundedRoamPoint(RoamPoint, AttemptsUsed))
	{
		return FailAndCleanup(FString::Printf(TEXT("T04f 정상 NavMesh 구역 배회 후보 탐색 실패 (시도=%d)"), AttemptsUsed));
	}

	FVector VerifiedPoint = FVector::ZeroVector;
	const float Dist2D = FVector::Dist2D(Origin, RoamPoint);
	if (AttemptsUsed < 1 || AttemptsUsed > Data->RoamSettings.MaxRoamAttempts
		|| Dist2D < Data->RoamSettings.MinRoamDistance
		|| !AI.ResolveReachablePoint(RoamPoint, VerifiedPoint))
	{
		return FailAndCleanup(FString::Printf(
			TEXT("T04f 배회 후보 계약 위반 (시도=%d 거리=%.1f 최소=%.1f)"),
			AttemptsUsed, Dist2D, Data->RoamSettings.MinRoamDistance));
	}

	// 2. 불가능한 MinRoamDistance(맵 반경 초과) 설정에서 MaxRoamAttempts 상한으로 정확히 중단 확인
	UPetBaseDataAsset* MutablePilot = const_cast<UPetBaseDataAsset*>(Data);
	const FPetRoamSettings SavedRoam = MutablePilot->RoamSettings;
	MutablePilot->RoamSettings.RoamSearchRadius = 50000.f;
	MutablePilot->RoamSettings.MinRoamDistance = 49999.f;
	MutablePilot->RoamSettings.MaxRoamAttempts = 5;

	int32 BoundedAttempts = 0;
	FVector FailedRoam = FVector::ZeroVector;
	const bool bFoundImpossible = AI.FindBoundedRoamPoint(FailedRoam, BoundedAttempts);
	MutablePilot->RoamSettings = SavedRoam;

	if (bFoundImpossible || BoundedAttempts != 5)
	{
		return FailAndCleanup(FString::Printf(
			TEXT("T04f 배회 질의 상한 미준수 (성공=%d 시도=%d 기대시도=5)"),
			bFoundImpossible ? 1 : 0, BoundedAttempts));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = FString::Printf(TEXT("T04f 배회 후보 도달성(거리=%.1fcm, 시도=%d) 및 질의 상한(5회) 검증 통과"), Dist2D, AttemptsUsed);
	LiveDetail = TEXT("모든 T04f 배회 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickTargetRetentionScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T05a 시험 컨텍스트 무효"));
	}

	// 단계 0: 일반 공격 대상 유지 검증을 위해 AutoSkill 비활성화 후 적 A 스폰
	if (ScenarioStep == 0)
	{
		ActiveManager->SelectPetSlot(1);
		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		const FVector PetLoc = Pet.GetActorLocation();
		ABaseEnemyCharacter* EnemyA = SpawnPIECombatEnemy(ActiveWorld, PetLoc + FVector(320.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyA)
		{
			return FailAndCleanup(TEXT("T05a 적 A 스폰 실패"));
		}
		LiveDetail = TEXT("단계 1: 기존 적 A 획득 및 Attacking 진입 대기 중");
		++ScenarioStep;
		return {};
	}

	ABaseEnemyCharacter* EnemyA = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;

	// 단계 1: 적 A 공격 진입 확인 후 더 가까운 적 B 스폰
	if (ScenarioStep == 1)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Attacking || Combat->GetCurrentTarget() != EnemyA)
		{
			return {};
		}
		const FVector PetLoc = Pet.GetActorLocation();
		ABaseEnemyCharacter* EnemyB = SpawnPIECombatEnemy(ActiveWorld, PetLoc + FVector(160.f, 40.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyB)
		{
			return FailAndCleanup(TEXT("T05a 더 가까운 적 B 스폰 실패"));
		}
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("단계 2: 더 가까운 적 B 출현 중 기존 적 A 유지 확인");
		++ScenarioStep;
		return {};
	}

	ABaseEnemyCharacter* EnemyB = SpawnedTestActors.IsValidIndex(1) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[1].Get()) : nullptr;

	// 단계 2: 0.6초 동안 적 A 유지 검증 → 적 A 비활성화
	if (ScenarioStep == 2)
	{
		if (Combat->GetCurrentTarget() != EnemyA || AI.GetRetainedCombatTarget().Actor.Get() != EnemyA)
		{
			return FailAndCleanup(TEXT("T05a 더 가까운 적 B 출현 시 기존 유효 대상 A를 유지하지 못함"));
		}
		if (ElapsedSeconds - StepObservedAt < 0.6f)
		{
			return {};
		}
		IPoolable::Execute_DeactivateActor(EnemyA);
		LiveDetail = TEXT("단계 3: 적 A 비활성화 후 적 B 재선택 대기 중");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 적 B 재선택 확인 → 플레이어 원거리 이동 + Free 전술 전환 + 원거리 적 C 스폰
	if (ScenarioStep == 3)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Attacking || Combat->GetCurrentTarget() != EnemyB)
		{
			return {};
		}
		IPoolable::Execute_DeactivateActor(EnemyB);

		// 플레이어를 1800cm 원거리로 이동시켜 펫 중심 자체 탐지 확인
		Owner->SetActorLocation(Pet.GetActorLocation() + FVector(-1800.f, 0.f, 0.f));
		FPetCommand FreeCmd;
		FreeCmd.Kind = EPetCommandKind::SetTactic;
		FreeCmd.Tactic = EPetTactic::Free;
		ActiveManager->DispatchSelected(FreeCmd);

		ABaseEnemyCharacter* EnemyC = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(280.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyC)
		{
			return FailAndCleanup(TEXT("T05a 원거리 Free 적 C 스폰 실패"));
		}
		LiveDetail = TEXT("단계 4: 플레이어 원거리 Free 펫의 자체 탐지 및 적 C 교전 대기 중");
		++ScenarioStep;
		return {};
	}

	ABaseEnemyCharacter* EnemyC = SpawnedTestActors.IsValidIndex(2) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[2].Get()) : nullptr;
	if (AI.GetActiveExecutionKey().Action != EPetAIAction::Attacking || Combat->GetCurrentTarget() != EnemyC)
	{
		return {};
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T05a 더 가까운 적 출현 시 대상 유지·비활성화 후 재선택·원거리 펫 중심 탐지 검증 통과");
	LiveDetail = TEXT("모든 T05a 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickGuardCombatScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	const UPetBaseDataAsset* Data = Pet.GetPetBaseData();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat) || !Data)
	{
		return FailAndCleanup(TEXT("T05b 시험 컨텍스트 무효"));
	}

	const EPetAIAction CurrentAction = AI.GetActiveExecutionKey().Action;
	if (CurrentAction == EPetAIAction::Returning && LastObservedAction != EPetAIAction::Returning)
	{
		++ReturnTransitionCount;
	}
	LastObservedAction = CurrentAction;

	// 단계 0: Guard 설정 + 경계 외부 적 ProvenOutside 확인 + 동적 LOS 장애물 및 내부 적 배치
	if (ScenarioStep == 0)
	{
		const FVector GuardAnchor = Pet.GetActorLocation();
		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = GuardAnchor;
		ActiveManager->DispatchSelected(GuardCmd);

		// 경계 + 사거리 바깥의 적 → ProvenOutside 확인
		ABaseEnemyCharacter* EnemyOutside = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(1900.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyOutside)
		{
			return FailAndCleanup(TEXT("T05b Guard 외부 적 스폰 실패"));
		}
		FVector DummyLoc;
		bool bDummyInPos = false;
		const EPetAttackPointFailureReason OutsideReason = AI.FindNormalAttackPosition(
			FCombatTargetRef::Capture(EnemyOutside), DummyLoc, bDummyInPos);
		if (OutsideReason != EPetAttackPointFailureReason::ProvenOutside)
		{
			return FailAndCleanup(FString::Printf(TEXT("T05b 경계 외부 적 실패 사유 불일치 (실제=%d 기대=ProvenOutside)"), static_cast<int32>(OutsideReason)));
		}

		// Guard 내부 적과 동적 LOS 장애물(WorldStatic Cube) 스폰
		ABaseEnemyCharacter* EnemyInside = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(340.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyInside)
		{
			return FailAndCleanup(TEXT("T05b Guard 내부 적 스폰 실패"));
		}

		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		FActorSpawnParameters WallParams;
		WallParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AStaticMeshActor* Wall = ActiveWorld->SpawnActor<AStaticMeshActor>(GuardAnchor + FVector(170.f, 0.f, 0.f), FRotator::ZeroRotator, WallParams);
		if (!Wall || !Wall->GetStaticMeshComponent() || !CubeMesh)
		{
			return FailAndCleanup(TEXT("T05b 동적 LOS 장애물 스폰 실패"));
		}
		Wall->SetMobility(EComponentMobility::Movable);
		Wall->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
		Wall->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Wall->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
		Wall->GetStaticMeshComponent()->SetCollisionResponseToAllChannels(ECR_Block);
		Wall->SetActorScale3D(FVector(0.5f, 1.5f, 3.0f));
		Wall->GetStaticMeshComponent()->UpdateBounds();
		Wall->GetStaticMeshComponent()->RecreatePhysicsState();
		SpawnedTestActors.Add(Wall);

		if (AI.HasLineOfSightToEnemy(Pet.GetActorLocation(), *EnemyInside))
		{
			return FailAndCleanup(TEXT("T05b 동적 LOS 장애물이 직선 시야를 차단하지 못함"));
		}

		ReturnTransitionCount = 0;
		LiveDetail = TEXT("단계 1: 동적 LOS 장애물 우회 후 Guard 내부 유효 공격 지점 확보 대기 중");
		++ScenarioStep;
		return {};
	}

	ABaseEnemyCharacter* EnemyInside = SpawnedTestActors.IsValidIndex(1) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[1].Get()) : nullptr;

	// 단계 1: 벽 너머 발사 금지 확인 및 유효 LOS + Guard 내부 Attacking 진입 대기
	if (ScenarioStep == 1)
	{
		if (Combat->HasNormalAttackAuthority())
		{
			if (!IsValid(EnemyInside) || !AI.HasLineOfSightToEnemy(Pet.GetActorLocation(), *EnemyInside))
			{
				return FailAndCleanup(TEXT("T05b LOS 차단 상태에서 공격 권한이 부여됨"));
			}
			const FVector GuardAnchor = Pet.GetCommandState().GuardLocation.Get(Pet.GetActorLocation());
			if (FVector::Dist2D(Pet.GetActorLocation(), GuardAnchor) > Data->ReturnSettings.ReturnStartRadius)
			{
				return FailAndCleanup(TEXT("T05b Guard 경계 밖에서 자율 공격 권한이 부여됨"));
			}
			if (ReturnTransitionCount > 0)
			{
				return FailAndCleanup(FString::Printf(TEXT("T05b Guard 내부 전투 중 Return↔Attack 왕복 발생 (%d회)"), ReturnTransitionCount));
			}

			// 유효 공격 지점에서 발사 권한 확보 완료 → Stop 명령 발령
			FPetCommand StopCmd;
			StopCmd.Kind = EPetCommandKind::SetStop;
			StopCmd.bEnabled = true;
			ActiveManager->DispatchSelected(StopCmd);

			StepObservedAt = ElapsedSeconds;
			ObservedDamageSnapshot = EnemyInside->EnemyRewardPayload.TotalDamageReceiced;
			LiveDetail = TEXT("단계 2: Stop 이후 발사 권한 즉시 회수 및 신규 자율 발사 0회 확인 중");
			++ScenarioStep;
		}
		return {};
	}

	// 단계 2: Stop 이후 발사 권한 0, Idle 유지 확인
	if (Combat->HasNormalAttackAuthority() || AI.GetActiveExecutionKey().Action == EPetAIAction::Attacking)
	{
		return FailAndCleanup(TEXT("T05b Stop 이후 일반 공격 발사 권한이 잔류함"));
	}
	if (ElapsedSeconds - StepObservedAt < 0.6f)
	{
		return {};
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T05b Guard ProvenOutside 배제·동적 LOS 장애물 회피·왕복 0회·Stop 후 신규 발사 0회 검증 통과");
	LiveDetail = TEXT("모든 T05b 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickFreeRoamCombatScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T05e 시험 컨텍스트 무효"));
	}

	// 단계 0: Free 전술 설정 → Roaming 진입 대기
	if (ScenarioStep == 0)
	{
		FPetCommand FreeCmd;
		FreeCmd.Kind = EPetCommandKind::SetTactic;
		FreeCmd.Tactic = EPetTactic::Free;
		ActiveManager->DispatchSelected(FreeCmd);
		LiveDetail = TEXT("단계 1: Free 배회 시작 대기 중");
		++ScenarioStep;
		return {};
	}

	// 단계 1: Roaming 진입 및 활성 이동 확인 후 적 스폰(전투 선점)
	if (ScenarioStep == 1)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Roaming || !AI.GetActiveMoveId().IsValid())
		{
			return {};
		}
		ABaseEnemyCharacter* Enemy = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(260.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!Enemy)
		{
			return FailAndCleanup(TEXT("T05e 배회 선점용 적 스폰 실패"));
		}
		LiveDetail = TEXT("단계 2: 배회 중 적 탐지 → 배회 취소 및 교전 진입 대기 중");
		++ScenarioStep;
		return {};
	}

	ABaseEnemyCharacter* Enemy = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;

	// 단계 2: 전투 선점 확인 후 적 비활성화 → 배회 재개 대기
	if (ScenarioStep == 2)
	{
		const EPetAIAction Act = AI.GetActiveExecutionKey().Action;
		if ((Act != EPetAIAction::Attacking && Act != EPetAIAction::Approaching)
			|| AI.GetRetainedCombatTarget().Actor.Get() != Enemy)
		{
			return {};
		}
		IPoolable::Execute_DeactivateActor(Enemy);
		LiveDetail = TEXT("단계 3: 적 제거 후 Free 배회 재개 대기 중");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 배회 재개 확인 → Stop 발령
	if (ScenarioStep == 3)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Roaming)
		{
			return {};
		}
		FPetCommand StopCmd;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		ActiveManager->DispatchSelected(StopCmd);
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("단계 4: Stop 시 배회 회수 및 Idle 확인 중");
		++ScenarioStep;
		return {};
	}

	// 단계 4: Stop Idle 확인 → Owner 이동 후 Recall 우선 실행 확인
	if (ScenarioStep == 4)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Idle || AI.GetActiveMoveId().IsValid())
		{
			if (ElapsedSeconds - StepObservedAt > 1.5f)
			{
				return FailAndCleanup(TEXT("T05e Stop 이후 배회 이동이 취소되지 않거나 Idle로 전환되지 않음"));
			}
			return {};
		}

		Owner->SetActorLocation(Pet.GetActorLocation() + FVector(650.f, 0.f, 0.f));
		FPetCommand RecallCmd;
		RecallCmd.Kind = EPetCommandKind::Recall;
		ActiveManager->DispatchSelected(RecallCmd);
		LiveDetail = TEXT("단계 5: Recall 우선 실행(Returning) 대기 중");
		++ScenarioStep;
		return {};
	}

	// 단계 5: Recall 실행(Returning) 또는 완료 확인
	if (ScenarioStep == 5)
	{
		if (AI.GetActiveExecutionKey().Action == EPetAIAction::Returning)
		{
			LiveDetail = TEXT("단계 6: Recall 완료 대기 중");
			++ScenarioStep;
		}
		return {};
	}

	if (Pet.GetCommandState().Active.IsSet())
	{
		return {};
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T05e Free 배회 시작·전투 선점·전투 후 배회 재개·Stop Idle·Recall 우선 실행 검증 통과");
	LiveDetail = TEXT("모든 T05e 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

bool FPetAIWorldScenarioRunner::Cleanup()
{
	// 시험 결과 구독을 스폰·월드 정리 전에 회수
	if (APetCompanionCharacter* Pet = AlivePet.Get(); IsValid(Pet) && RecallResultHandle.IsValid())
	{
		Pet->OnPetCommandResults.Remove(RecallResultHandle);
	}
	RecallResultHandle.Reset();
	RecallOrderSequence = 0;
	RecallResults.Reset();
	ImmediateMoveId = 0;
	bInjectedStaleMove = false;
	bShiftedFollowAnchor = false;
	bObservedGuardReturn = false;
	bObservedRecoveredReturn = false;
	bObservedInFlightInsideArrival = false;

	// 대기 완료를 먼저 무효화한 뒤 시험 Owner의 EndPlay에서 요청 취소
	PendingSpawn.Reset();
	SpawnRequestId.Invalidate();
	bool bCleanupOk = true;
	if (UPetManagerComponent* ActiveManager = Manager.Get())
	{
		const TArray<TObjectPtr<APetCompanionCharacter>> RemainingPets = ActiveManager->GetPetList();
		for (APetCompanionCharacter* Pet : RemainingPets)
		{
			if (IsValid(Pet))
			{
				ActiveManager->RemovePet(Pet);
			}
		}
		if (ActiveManager->GetPetCount() != 0)
		{
			bCleanupOk = false;
		}
	}

	for (const TWeakObjectPtr<AActor>& Tracked : SpawnedTestActors)
	{
		if (AActor* Actor = Tracked.Get(); IsValid(Actor) && !Actor->IsActorBeingDestroyed())
		{
			Actor->Destroy();
		}
	}
	SpawnedTestActors.Reset();
	ObservedDamageSnapshot = 0.f;
	ReturnTransitionCount = 0;
	LastObservedAction = EPetAIAction::Idle;
	ObservedSkillCastCount = 0;
	LastObservedCastSkillId = NAME_None;

	if (APetCompanionCharacter* Pet = AlivePet.Get(); IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
		if (UPetCombatComponent* Combat = Pet->GetCombatComponent(); IsValid(Combat) && SkillCastResultHandle.IsValid())
		{
			Combat->OnActiveSkillCastEnded.Remove(SkillCastResultHandle);
		}
		Pet->Destroy();
	}
	SkillCastResultHandle.Reset();
	KeptSkillFixtures.Reset();
	if (APetCompanionCharacter* Pet = ZeroHPPet.Get(); IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
		Pet->Destroy();
	}
	if (APawn* Owner = OwnerPawn.Get(); IsValid(Owner) && !Owner->IsActorBeingDestroyed())
	{
		Owner->Destroy();
	}

	ReturnCheck = 0;
	ScenarioStep = 0;
	StepObservedAt = 0.f;
	ObservedReturningPets.Reset();
	BaselineRevisions.Reset();
	FreeStopObservedAt = 0.f;
	FreeStopLocation = FVector::ZeroVector;
	AlivePet.Reset();
	ZeroHPPet.Reset();
	Manager.Reset();
	OwnerPawn.Reset();
	World.Reset();
	PilotData.Reset();
	ZeroHPData.Reset();
	TempWeaponTable.Reset();
	TempWeaponFixture.Reset();

	if (OwnedWorld)
	{
		OwnedWorld->EndPlay(EEndPlayReason::EndPlayInEditor);
	}
	if (OwnedGameInstance)
	{
		OwnedGameInstance->Shutdown();
	}
	if (OwnedWorld && GEngine)
	{
		GEngine->DestroyWorldContext(OwnedWorld);
		OwnedWorld->DestroyWorld(false);
	}
	if (OwnedGameInstance)
	{
		OwnedGameInstance->RemoveFromRoot();
	}
	OwnedWorld = nullptr;
	OwnedGameInstance = nullptr;

	ExecutionId.Invalidate();
	bRunning = false;
	bLastCleanupSucceeded = bCleanupOk;
	return bCleanupOk;
}

static bool PopulateAndCompilePetStateTree(UStateTree* StateTree, bool bRuntimeTree, FString& OutError)
{
	if (!StateTree)
	{
		OutError = TEXT("대상 UStateTree가 무효함");
		return false;
	}

	// AI Component Schema 및 EditorData 구성
	UStateTreeEditorData* EditorData = NewObject<UStateTreeEditorData>(StateTree, NAME_None, RF_Transactional);
	EditorData->Schema = NewObject<UStateTreeAIComponentSchema>(EditorData, NAME_None, RF_Transactional);
	StateTree->EditorData = EditorData;

	// Root -> Alive -> Autonomous 계층 생성
	UStateTreeState& RootState = EditorData->AddRootState();
	RootState.SelectionBehavior = EStateTreeStateSelectionBehavior::TrySelectChildrenInOrder;

	UStateTreeState& AliveState = RootState.AddChildState(TEXT("Alive"), EStateTreeStateType::State);
	AliveState.SelectionBehavior = EStateTreeStateSelectionBehavior::TrySelectChildrenInOrder;
	AliveState.AddEnterCondition<FPetSTCondition_PetAlive>();

	UStateTreeState& AutonomousState = AliveState.AddChildState(TEXT("Autonomous"), EStateTreeStateType::State);
	AutonomousState.SelectionBehavior = EStateTreeStateSelectionBehavior::TrySelectChildrenInOrder;

	// Autonomous 공통 OnEvent 전이: 키 변경 시에만 재선택(동일 Leaf 재진입 포함)
	FStateTreeTransition& ReevalTransition = AutonomousState.AddTransition(
		EStateTreeTransitionTrigger::OnEvent,
		GetPetAIReevaluateEventTag(),
		EStateTreeTransitionType::GotoState,
		&AutonomousState);
	ReevalTransition.ReactivateTargetState = EStateTreeTransitionChangeTypeRules::ForceChanged;
	ReevalTransition.AddConditionWithOuter<FPetSTCondition_ExecutionKeyChanged>(&AutonomousState);

	if (bRuntimeTree)
	{
		UStateTreeState& CastingState = AutonomousState.AddChildState(TEXT("Casting"), EStateTreeStateType::State);
		CastingState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Casting;
		CastingState.AddTask<FPetSTTask_Casting>();
		CastingState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);

		UStateTreeState& ReturnState = AutonomousState.AddChildState(TEXT("Returning"), EStateTreeStateType::State);
		ReturnState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Returning;
		ReturnState.AddTask<FPetSTTask_Returning>();
		ReturnState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);

		UStateTreeState& ApproachState = AutonomousState.AddChildState(TEXT("Approaching"), EStateTreeStateType::State);
		ApproachState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Approaching;
		ApproachState.AddTask<FPetSTTask_Approaching>();
		ApproachState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);

		UStateTreeState& AttackState = AutonomousState.AddChildState(TEXT("Attacking"), EStateTreeStateType::State);
		AttackState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Attacking;
		AttackState.AddTask<FPetSTTask_Attacking>();
		AttackState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);

		UStateTreeState& RoamState = AutonomousState.AddChildState(TEXT("Roaming"), EStateTreeStateType::State);
		RoamState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Roaming;
		RoamState.AddTask<FPetSTTask_Roaming>();
		RoamState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);
	}
	else
	{
		// Probe 전이는 에디터 시험 트리에만 포함
		UStateTreeState& ProbeAState = AutonomousState.AddChildState(TEXT("ProbeA"), EStateTreeStateType::State);
		{
			TStateTreeEditorNode<FPetSTCondition_DesiredAction>& Cond = ProbeAState.AddEnterCondition<FPetSTCondition_DesiredAction>();
			Cond.GetInstanceData().RequiredAction = EPetAIAction::ProbeA;

			TStateTreeEditorNode<FPetSTTask_TransitionProbe>& Task = ProbeAState.AddTask<FPetSTTask_TransitionProbe>();
			Task.GetInstanceData().ProbeAction = EPetAIAction::ProbeA;

			ProbeAState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);
		}

		// Leaf 2: ProbeB
		UStateTreeState& ProbeBState = AutonomousState.AddChildState(TEXT("ProbeB"), EStateTreeStateType::State);
		{
			TStateTreeEditorNode<FPetSTCondition_DesiredAction>& Cond = ProbeBState.AddEnterCondition<FPetSTCondition_DesiredAction>();
			Cond.GetInstanceData().RequiredAction = EPetAIAction::ProbeB;

			TStateTreeEditorNode<FPetSTTask_TransitionProbe>& Task = ProbeBState.AddTask<FPetSTTask_TransitionProbe>();
			Task.GetInstanceData().ProbeAction = EPetAIAction::ProbeB;

			ProbeBState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);
		}
	}

	// Idle 기본 상태
	UStateTreeState& IdleState = AutonomousState.AddChildState(TEXT("Idle"), EStateTreeStateType::State);
	{
		TStateTreeEditorNode<FPetSTCondition_DesiredAction>& Cond = IdleState.AddEnterCondition<FPetSTCondition_DesiredAction>();
		Cond.GetInstanceData().RequiredAction = EPetAIAction::Idle;

		if (bRuntimeTree)
		{
			IdleState.AddTask<FPetSTTask_ReturnAwareIdle>();
		}
		else
		{
			IdleState.AddTask<FPetSTTask_Idle>();
		}
		IdleState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);
	}

	EditorData->ReparentStates();
	EditorData->UpdateBindings();

	// StateTree 컴파일 및 준비 상태 검증
	FStateTreeCompilerLog CompilerLog;
	FStateTreeCompiler Compiler(CompilerLog);
	if (!Compiler.Compile(*StateTree) || !StateTree->IsReadyToRun())
	{
		OutError = FString::Printf(TEXT("StateTree 컴파일 실패: %s"), *StateTree->GetName());
		return false;
	}

	return true;
}

static UStateTree* BuildCompiledPetStateTree(UObject* Outer, FName AssetName, bool bRuntimeTree, FString& OutError)
{
	UObject* ResolvedOuter = Outer ? Outer : GetTransientPackage();
	UStateTree* StateTree = NewObject<UStateTree>(ResolvedOuter, AssetName, RF_Public | RF_Standalone);
	if (!StateTree)
	{
		OutError = TEXT("UStateTree 생성 실패");
		return nullptr;
	}

	if (!PopulateAndCompilePetStateTree(StateTree, bRuntimeTree, OutError))
	{
		return nullptr;
	}

	return StateTree;
}

UStateTree* FPetAITestAssetBuilder::BuildCompiledTransitionProbeStateTree(UObject* Outer, FName AssetName, FString& OutError)
{
	return BuildCompiledPetStateTree(Outer, AssetName, false, OutError);
}

UStateTree* FPetAITestAssetBuilder::BuildCompiledRuntimeStateTree(UObject* Outer, FName AssetName, FString& OutError)
{
	return BuildCompiledPetStateTree(Outer, AssetName, true, OutError);
}

bool FPetAITestAssetBuilder::CreateAndSaveP03TestAssets(FString& OutError)
{
	// 기존 에셋이 있는 프로젝트의 Pilot 참조 및 레벨 배치 보호
	const bool bProbeExists = FPackageName::DoesPackageExist(ProbeStateTreePackagePath);
	const bool bPilotExists = FPackageName::DoesPackageExist(PilotDataPackagePath);
	const bool bBlueprintExists = FPackageName::DoesPackageExist(FunctionalTestBPPackagePath);
	const bool bMapExists = FPackageName::DoesPackageExist(FunctionalTestLevelPackagePath);
	if (bProbeExists || bPilotExists || bBlueprintExists || bMapExists)
	{
		if (bProbeExists && bPilotExists && bBlueprintExists && bMapExists)
		{
			return true;
		}
		OutError = TEXT("P03 에셋 일부만 존재하여 기존 에셋 보호를 위해 생성 중단");
		return false;
	}

	// 1. /Game/Tests/PetAI/ST_PetTransitionProbe 생성 및 저장
	UPackage* ProbePackage = CreatePackage(ProbeStateTreePackagePath);
	UStateTree* ProbeStateTree = BuildCompiledTransitionProbeStateTree(ProbePackage, TEXT("ST_PetTransitionProbe"), OutError);
	if (!ProbeStateTree || !SaveAssetPackage(ProbePackage, ProbeStateTree, OutError))
	{
		return false;
	}

	// 2. /Game/Data/Pets/DA_Pet_AI_Pilot 생성 및 저장 (DA_Pet_Test_01 기본값 복사)
	UPetBaseDataAsset* SourceDA = LoadObject<UPetBaseDataAsset>(nullptr, TEXT("/Game/Data/Pets/DA_Pet_Test_01.DA_Pet_Test_01"));
	if (!SourceDA)
	{
		OutError = TEXT("DA_Pet_Test_01 로드 실패");
		return false;
	}

	UPackage* PilotPackage = CreatePackage(PilotDataPackagePath);
	UPetBaseDataAsset* PilotDA = NewObject<UPetBaseDataAsset>(PilotPackage, TEXT("DA_Pet_AI_Pilot"), RF_Public | RF_Standalone);
	PilotDA->PetMesh = SourceDA->PetMesh;
	PilotDA->BaseStats = SourceDA->BaseStats;
	PilotDA->ElementResistances = SourceDA->ElementResistances;
	PilotDA->StartWeaponID = SourceDA->StartWeaponID;
	PilotDA->DefaultActiveSkill = SourceDA->DefaultActiveSkill;
	PilotDA->SpecialtyElementTag = SourceDA->SpecialtyElementTag;
	PilotDA->AIExecutorType = EPetAIExecutorType::StateTree;
	PilotDA->StateTree = ProbeStateTree;
	PilotDA->BehaviorTree.Reset();
	if (!SaveAssetPackage(PilotPackage, PilotDA, OutError))
	{
		return false;
	}

	// 3. /Game/Tests/PetAI/BP_FT_PetCommands Blueprint 생성 및 저장
	UPackage* BPPackage = CreatePackage(FunctionalTestBPPackagePath);
	UBlueprint* FunctionalBP = FindObject<UBlueprint>(BPPackage, TEXT("BP_FT_PetCommands"));
	if (!FunctionalBP)
	{
		FunctionalBP = FKismetEditorUtilities::CreateBlueprint(
			APetCommandsFunctionalTest::StaticClass(),
			BPPackage,
			TEXT("BP_FT_PetCommands"),
			BPTYPE_Normal,
			UBlueprint::StaticClass(),
			UBlueprintGeneratedClass::StaticClass());
	}
	if (!FunctionalBP)
	{
		OutError = TEXT("BP_FT_PetCommands 생성 실패");
		return false;
	}

	FKismetEditorUtilities::CompileBlueprint(FunctionalBP);
	if (APetCommandsFunctionalTest* CDO = FunctionalBP->GeneratedClass
		? Cast<APetCommandsFunctionalTest>(FunctionalBP->GeneratedClass->GetDefaultObject())
		: nullptr)
	{
		CDO->ScenarioId = TEXT("T03b_IdleDowned");
		CDO->PilotPetDataAsset = PilotDA;
		CDO->TimeLimit = 10.f;
		CDO->Author = TEXT("PetAIRework_P03");
		CDO->Description = TEXT("P03 T03b: StateTree Pilot Pet Idle 및 Downed 검증");
	}
	FBlueprintEditorUtils::MarkBlueprintAsModified(FunctionalBP);
	FKismetEditorUtilities::CompileBlueprint(FunctionalBP);
	if (!SaveAssetPackage(BPPackage, FunctionalBP, OutError))
	{
		return false;
	}

	// 4. /Game/Tests/PetAI/L_PetCommands 격리 레벨 생성·배치·저장
	UPackage* LevelPackage = CreatePackage(FunctionalTestLevelPackagePath);
	UWorld* TestWorld = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("L_PetCommands"), LevelPackage);
	if (!TestWorld)
	{
		OutError = TEXT("L_PetCommands 월드 생성 실패");
		return false;
	}
	TestWorld->SetFlags(RF_Public | RF_Standalone);

	// 바닥 및 NavMeshBoundsVolume 배치
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		FActorSpawnParameters FloorParams;
		FloorParams.Name = TEXT("TestFloor");
		AStaticMeshActor* Floor = TestWorld->SpawnActor<AStaticMeshActor>(FVector(0.f, 0.f, -50.f), FRotator::ZeroRotator, FloorParams);
		if (Floor && Floor->GetStaticMeshComponent())
		{
			Floor->GetStaticMeshComponent()->SetStaticMesh(PlaneMesh);
			Floor->SetActorScale3D(FVector(40.f, 40.f, 1.f));
		}
	}

	{
		FActorSpawnParameters NavParams;
		NavParams.Name = TEXT("TestNavBounds");
		ANavMeshBoundsVolume* NavBounds = TestWorld->SpawnActor<ANavMeshBoundsVolume>(FVector::ZeroVector, FRotator::ZeroRotator, NavParams);
		if (NavBounds)
		{
			NavBounds->SetActorScale3D(FVector(20.f, 20.f, 5.f));
		}
	}

	// BP_FT_PetCommands 인스턴스 배치
	FActorSpawnParameters TestParams;
	TestParams.Name = TEXT("FT_PetCommands_T03b");
	APetCommandsFunctionalTest* PlacedTest = TestWorld->SpawnActor<APetCommandsFunctionalTest>(
		FunctionalBP->GeneratedClass, FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, TestParams);
	if (!PlacedTest)
	{
		OutError = TEXT("L_PetCommands에 BP_FT_PetCommands 배치 실패");
		return false;
	}
	PlacedTest->SetActorLabel(TEXT("FT_PetCommands_T03b"));
	PlacedTest->TestLabel = TEXT("FT_PetCommands_T03b");
	PlacedTest->ScenarioId = TEXT("T03b_IdleDowned");
	PlacedTest->PilotPetDataAsset = PilotDA;

	const bool bSavedLevel = SaveAssetPackage(LevelPackage, TestWorld, OutError);
	TestWorld->DestroyWorld(false);
	if (!bSavedLevel)
	{
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[FPetAITestAssetBuilder] P03 시험 에셋 4종 생성·컴파일·저장 완료"));
	return true;
}

APetCommandsFunctionalTest::APetCommandsFunctionalTest(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	TimeLimit = 10.f;
	bIsEnabled = true;
}

void APetCommandsFunctionalTest::StartTest()
{
	Super::StartTest();
	LastFailure.Reset();

	FString Error;
	UPetBaseDataAsset* LoadedPilot = PilotPetDataAsset.LoadSynchronous();
	if (!Runner.StartScenario(GetWorld(), ScenarioId, LoadedPilot, TimeLimit, GetActorLocation(), Error))
	{
		const FPetAIScenarioStatus Status = Runner.GetStatus();
		if (Status.Stage == EPetAIScenarioStage::Skipped)
		{
			FinishTest(EFunctionalTestResult::Invalid, Error);
		}
		else
		{
			FinishTest(EFunctionalTestResult::Failed, Error);
		}
	}
}

FPetAIScenarioStatus APetCommandsFunctionalTest::GetScenarioStatus() const
{
	FPetAIScenarioStatus Status = Runner.GetStatus();
	if (!LastFailure.IsEmpty()
		&& Status.Stage != EPetAIScenarioStage::Skipped
		&& Status.Stage != EPetAIScenarioStage::Aborted
		&& Status.Stage != EPetAIScenarioStage::TimedOut)
	{
		Status.Stage = EPetAIScenarioStage::Failed;
		Status.Summary = LastFailure;
	}
	return Status;
}

void APetCommandsFunctionalTest::RequestAbort(const FString& Reason)
{
	const FPetAIScenarioResult AbortResult = Runner.AbortScenario(Reason);
	if (IsRunning())
	{
		FinishTest(EFunctionalTestResult::Failed, AbortResult.Summary);
	}
}

void APetCommandsFunctionalTest::ResetRunnerState()
{
	LastFailure.Reset();
	Runner.ResetStatus();
}

void APetCommandsFunctionalTest::FinishTest(EFunctionalTestResult TestResult, const FString& Message)
{
	if (IsRunning() && TestResult != EFunctionalTestResult::Succeeded)
	{
		LastFailure = Message.IsEmpty() ? LexToString(TestResult) : Message;
	}
	Super::FinishTest(TestResult, Message);
}

void APetCommandsFunctionalTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!IsRunning() || !Runner.IsRunning())
	{
		return;
	}

	const FPetAIScenarioResult StepResult = Runner.TickScenario(DeltaSeconds);
	if (StepResult.bFinished)
	{
		FinishTest(StepResult.bPassed ? EFunctionalTestResult::Succeeded : EFunctionalTestResult::Failed, StepResult.Summary);
	}
}

void APetCommandsFunctionalTest::CleanUp()
{
	Runner.Cleanup();
	Super::CleanUp();
}

void APetCommandsFunctionalTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Runner.Cleanup();
	Super::EndPlay(EndPlayReason);
}

bool FPetAITestAssetBuilder::CreateAndSaveP04TestAssets(FString& OutError)
{
	const TCHAR* TreePackageName = TEXT("/Game/AI/Pet/ST_PetCommand");
	const TCHAR* TreeObjectPath = TEXT("/Game/AI/Pet/ST_PetCommand.ST_PetCommand");
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!IsValid(Pilot) || !Pilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("P04 Pilot DA 미준비");
		return false;
	}
	if (Pilot->GetOutermost()->IsDirty())
	{
		OutError = TEXT("Pilot DA 미저장 변경 확인 필요");
		return false;
	}

	// 기존 저장 월드에서 P04 시험 위치 확인
	UWorld* TestWorld = LoadObject<UWorld>(nullptr,
		TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	if (!IsValid(TestWorld) || !TestWorld->PersistentLevel || TestWorld->GetOutermost()->IsDirty())
	{
		OutError = TEXT("P04 시험 레벨을 읽을 수 없거나 미저장 변경이 있음");
		return false;
	}

	// Probe 없는 Runtime StateTree 컴파일 및 Pilot 연결
	UStateTree* Tree = nullptr;
	if (FPackageName::DoesPackageExist(TreePackageName))
	{
		Tree = LoadObject<UStateTree>(nullptr, TreeObjectPath);
	}
	else
	{
		UPackage* TreePackage = CreatePackage(TreePackageName);
		Tree = BuildCompiledPetStateTree(TreePackage, TEXT("ST_PetCommand"), true, OutError);
		if (!Tree || !SaveAssetPackage(TreePackage, Tree, OutError))
		{
			return false;
		}
	}

	if (!IsValid(Tree) || !Tree->IsReadyToRun())
	{
		OutError = TEXT("ST_PetCommand 실행 데이터 미준비");
		return false;
	}

	if (Pilot->StateTree.Get() != Tree && Pilot->StateTree.ToSoftObjectPath() != FSoftObjectPath(Tree))
	{
		Pilot->Modify();
		Pilot->StateTree = Tree;
		if (!SaveAssetPackage(Pilot->GetOutermost(), Pilot, OutError))
		{
			return false;
		}
	}

	// 기존 P03 액터·볼륨을 유지한 채 시나리오 1개 추가
	const FName ActorName(TEXT("FT_PetCommands_T04_Return"));
	if (!FindObject<APetCommandsFunctionalTest>(TestWorld->PersistentLevel, *ActorName.ToString()))
	{
		FActorSpawnParameters Params;
		Params.Name = ActorName;
		Params.OverrideLevel = TestWorld->PersistentLevel;
		APetCommandsFunctionalTest* Test = TestWorld->SpawnActor<APetCommandsFunctionalTest>(
			APetCommandsFunctionalTest::StaticClass(), FVector(0., 0., 120.), FRotator::ZeroRotator, Params);
		if (!Test)
		{
			OutError = TEXT("P04 Functional Test 배치 실패");
			return false;
		}
		Test->SetActorLabel(ActorName.ToString());
		Test->TestLabel = ActorName.ToString();
		Test->ScenarioId = ReturnScenarioId;
		Test->PilotPetDataAsset = Pilot;
		Test->TimeLimit = 30.f;
		if (!SaveAssetPackage(TestWorld->GetOutermost(), TestWorld, OutError))
		{
			return false;
		}
	}

	return true;
}

bool FPetAITestAssetBuilder::CreateAndSaveP05TestAssets(FString& OutError)
{
	const TCHAR* TreePackageName = TEXT("/Game/AI/Pet/ST_PetCommand");
	const TCHAR* TreeObjectPath = TEXT("/Game/AI/Pet/ST_PetCommand.ST_PetCommand");
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!IsValid(Pilot) || !Pilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("P05 Pilot DA 미준비");
		return false;
	}

	UWorld* TestWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	if (!IsValid(TestWorld) || !TestWorld->PersistentLevel)
	{
		OutError = TEXT("P05 시험 레벨(L_PetCommands) 로드 실패");
		return false;
	}

	// 1. /Game/AI/Pet/ST_PetCommand를 P05 Leaf(Returning/Approaching/Attacking/Roaming/Idle)로 재컴파일·저장
	UStateTree* Tree = nullptr;
	if (FPackageName::DoesPackageExist(TreePackageName))
	{
		Tree = LoadObject<UStateTree>(nullptr, TreeObjectPath);
	}
	if (IsValid(Tree))
	{
		Tree->Modify();
		if (!PopulateAndCompilePetStateTree(Tree, true, OutError)
			|| !SaveAssetPackage(Tree->GetOutermost(), Tree, OutError))
		{
			return false;
		}
	}
	else
	{
		UPackage* TreePackage = CreatePackage(TreePackageName);
		Tree = BuildCompiledPetStateTree(TreePackage, TEXT("ST_PetCommand"), true, OutError);
		if (!Tree || !SaveAssetPackage(TreePackage, Tree, OutError))
		{
			return false;
		}
	}

	// 2. Pilot DA의 ST_PetCommand 참조 및 Return/Roam/Combat 설정 검증·저장
	bool bPilotDirty = false;
	if (Pilot->StateTree.ToSoftObjectPath() != FSoftObjectPath(Tree))
	{
		Pilot->Modify();
		Pilot->StateTree = Tree;
		bPilotDirty = true;
	}
	if (!Pilot->ReturnSettings.IsValid() || !Pilot->RoamSettings.IsValid() || !Pilot->CombatSettings.IsValid())
	{
		OutError = TEXT("DA_Pet_AI_Pilot Return/Roam/Combat 설정 유효성 실패");
		return false;
	}
	if (bPilotDirty && !SaveAssetPackage(Pilot->GetOutermost(), Pilot, OutError))
	{
		return false;
	}

	// 3. L_PetCommands에 P05 FunctionalTest 액터 3종 미배치 시에만 추가 (기존 P03/P04/Fixture 보존)
	struct FP05ActorSpec
	{
		FName Name;
		FName Scenario;
		FVector Location;
		float TimeLimit;
	};
	const FP05ActorSpec Specs[] = {
		{ TEXT("FT_PetCommands_T05a_TargetRetention"), TargetRetentionScenarioId, FVector(0., 0., 120.), 30.f },
		{ TEXT("FT_PetCommands_T05b_GuardCombat"), GuardCombatScenarioId, FVector(0., 0., 120.), 30.f },
		{ TEXT("FT_PetCommands_T05e_FreeRoam"), FreeRoamCombatScenarioId, FVector(0., 0., 120.), 30.f }
	};

	bool bLevelModified = false;
	for (const FP05ActorSpec& Spec : Specs)
	{
		if (FindObject<APetCommandsFunctionalTest>(TestWorld->PersistentLevel, *Spec.Name.ToString()))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.Name = Spec.Name;
		Params.OverrideLevel = TestWorld->PersistentLevel;
		APetCommandsFunctionalTest* Test = TestWorld->SpawnActor<APetCommandsFunctionalTest>(
			APetCommandsFunctionalTest::StaticClass(), Spec.Location, FRotator::ZeroRotator, Params);
		if (!Test)
		{
			OutError = FString::Printf(TEXT("P05 FunctionalTest 배치 실패: %s"), *Spec.Name.ToString());
			return false;
		}
		Test->SetActorLabel(Spec.Name.ToString());
		Test->TestLabel = Spec.Name.ToString();
		Test->ScenarioId = Spec.Scenario;
		Test->PilotPetDataAsset = Pilot;
		Test->TimeLimit = Spec.TimeLimit;
		bLevelModified = true;
	}

	if (bLevelModified && !SaveAssetPackage(TestWorld->GetOutermost(), TestWorld, OutError))
	{
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[FPetAITestAssetBuilder] P05 ST_PetCommand 재컴파일 및 L_PetCommands 배치 완료 (레벨변경=%d)"), bLevelModified ? 1 : 0);
	return true;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickCastProtectionScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T06b 시험 컨텍스트 무효"));
	}

	// 단계 0: 초기 기본 스킬 로드 완료 후 지연 시전 스킬(0.6s, 900cm) 로드 및 Guard 설정
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		UPetActiveSkillDataAsset* DelayedSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P06_T06b_Delayed"), 0.6f, 0.25f, 900.f, KeptSkillFixtures);
		UPetActiveSkillDataAsset* ShortRangeSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P06_T06b_ShortRange"), 0.4f, 0.5f, 260.f, KeptSkillFixtures);
		if (!DelayedSkill || !ShortRangeSkill)
		{
			return FailAndCleanup(TEXT("T06b 스킬 픽스처 복제 실패"));
		}

		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = Pet.GetActorLocation();
		ActiveManager->DispatchSelected(GuardCmd);

		Combat->SetActiveSkillOverride(DelayedSkill, TEXT("T06b_Delayed"));
		LiveDetail = TEXT("단계 0: 지연 시전 스킬 로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 스킬 로드 완료 후 적 스폰 및 수동 EnemySkill 발령
	if (ScenarioStep == 1)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P06_T06b_Delayed"))
		{
			return {};
		}

		ABaseEnemyCharacter* Enemy = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(300.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!Enemy)
		{
			return FailAndCleanup(TEXT("T06b 적 스폰 실패"));
		}

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(Enemy);
		SkillCmd.SkillId = TEXT("P06_T06b_Delayed");
		const auto Results = ActiveManager->DispatchSelected(SkillCmd);
		if (Results.Num() != 1 || Results[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06b 지연 시전 스킬 수락 실패"));
		}
		LiveDetail = TEXT("단계 1: Casting 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: Casting 진입 확인 후 Stop → Guard 변경 → Recall 순차 발령 (Deferred 검증)
	if (ScenarioStep == 2)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Casting || !Combat->IsCastingActiveSkill())
		{
			return {};
		}

		FPetCommand StopCmd;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		ActiveManager->DispatchSelected(StopCmd);

		FPetCommand NewGuardCmd;
		NewGuardCmd.Kind = EPetCommandKind::SetTactic;
		NewGuardCmd.Tactic = EPetTactic::Guard;
		NewGuardCmd.GuardLocation = Pet.GetActorLocation() + FVector(120.f, 0.f, 0.f);
		ActiveManager->DispatchSelected(NewGuardCmd);

		Owner->SetActorLocation(Pet.GetActorLocation() + FVector(-450.f, 0.f, 0.f));
		FPetCommand RecallCmd;
		RecallCmd.Kind = EPetCommandKind::Recall;
		const auto RecallRes = ActiveManager->DispatchSelected(RecallCmd);
		if (RecallRes.Num() != 1 || RecallRes[0].Result.Outcome != EPetCommandOutcome::Deferred)
		{
			return FailAndCleanup(TEXT("T06b 시전 중 Recall이 Deferred로 보류되지 않음"));
		}
		RecallOrderSequence = RecallRes[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: 시전 완료 후 보류 Recall 실행 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 시전 1회 정상 완료 후 Recall 완료 및 최신 설정(Guard+Stop) 보존 확인 → 접근 중 Recall 취소 단계 시작
	if (ScenarioStep == 3)
	{
		const bool bRecallCompleted = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bRecallCompleted)
		{
			return {};
		}
		if (ObservedSkillCastCount != 1)
		{
			return FailAndCleanup(FString::Printf(TEXT("T06b 시전 완료 횟수 불일치 (실제=%d 기대=1)"), ObservedSkillCastCount));
		}
		if (Pet.GetCommandState().Tactic != EPetTactic::Guard || !Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T06b 시전 중 최신 Guard+Stop 설정이 보존되지 않음"));
		}

		// 별도 실행: 시전 전 접근 중 Recall 취소 (시전=0, 쿨다운=0)
		Combat->SetActiveSkillOverride(KeptSkillFixtures[1].Get(), TEXT("T06b_ShortRange"));
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("단계 3: 접근 중 Recall 취소용 근거리 스킬 로드 및 쿨다운 만료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 4: 근거리 스킬 로드 + 쿨다운 만료 후 원거리 적 대상 접근 시작
	if (ScenarioStep == 4)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P06_T06b_ShortRange")
			|| Combat->GetActiveSkillCooldownRemaining() > 0.f)
		{
			return {};
		}

		ABaseEnemyCharacter* FarEnemy = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(780.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!FarEnemy)
		{
			return FailAndCleanup(TEXT("T06b 접근 취소용 원거리 적 스폰 실패"));
		}

		FPetCommand ApproachSkillCmd;
		ApproachSkillCmd.Kind = EPetCommandKind::EnemySkill;
		ApproachSkillCmd.Enemy = FCombatTargetRef::Capture(FarEnemy);
		ApproachSkillCmd.SkillId = TEXT("P06_T06b_ShortRange");
		const auto Res = ActiveManager->DispatchSelected(ApproachSkillCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06b 접근 스킬 수락 실패"));
		}
		LiveDetail = TEXT("단계 4: ActiveSkill Approaching 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 5: Approaching(ActiveSkill) 중 Recall 발령 → 시전=0, 쿨다운=0 확인
	if (ScenarioStep == 5)
	{
		const FPetAIExecutionKey ActiveKey = AI.GetActiveExecutionKey();
		if (ActiveKey.Action != EPetAIAction::Approaching || ActiveKey.ApproachPurpose != EPetAIApproachPurpose::ActiveSkill)
		{
			return {};
		}

		const int32 CastBeforeCancel = ObservedSkillCastCount;
		FPetCommand CancelRecall;
		CancelRecall.Kind = EPetCommandKind::Recall;
		const auto Res = ActiveManager->DispatchSelected(CancelRecall);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06b 접근 중 Recall 즉시 수락 실패"));
		}
		if (ObservedSkillCastCount != CastBeforeCancel || Combat->GetActiveSkillCooldownRemaining() > 0.f)
		{
			return FailAndCleanup(TEXT("T06b 접근 취소 시 시전 또는 쿨다운 소모 발생"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T06b 시전 보호 구간(Stop→Guard→Recall 보류·완료) 및 접근 중 Recall 취소(시전/쿨다운 0) 통과");
		LiveDetail = TEXT("모든 T06b 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickStopSkillTacticsScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T06e 시험 컨텍스트 무효"));
	}

	// 단계 0: 초기 기본 스킬 로드 완료 후 일반 공격 사거리와 다른 스킬 CastRangeCm(280cm) 로드 및 전투 허용 Guard 설정
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		UPetActiveSkillDataAsset* Skill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P06_T06e_Skill"), 0.25f, 0.3f, 280.f, KeptSkillFixtures);
		if (!Skill)
		{
			return FailAndCleanup(TEXT("T06e 스킬 복제 실패"));
		}

		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = Pet.GetActorLocation();
		ActiveManager->DispatchSelected(GuardCmd);

		Combat->SetActiveSkillOverride(Skill, TEXT("T06e_Skill"));
		LiveDetail = TEXT("단계 0: T06e 스킬 로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 전투 허용 Guard(!bStop)에서 경계 외부 적 대상 수동 스킬 → PathFailed + Guard 유지 + 쿨다운 0
	if (ScenarioStep == 1)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P06_T06e_Skill"))
		{
			return {};
		}

		ABaseEnemyCharacter* OutsideEnemy = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(1500.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!OutsideEnemy)
		{
			return FailAndCleanup(TEXT("T06e Guard 외부 적 스폰 실패"));
		}

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(OutsideEnemy);
		SkillCmd.SkillId = TEXT("P06_T06e_Skill");
		const auto Res = ActiveManager->DispatchSelected(SkillCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06e 전투 허용 Guard 스킬 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: 전투 허용 Guard 경계 외부 PathFailed 확인 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: PathFailed 확인 후 Guard+Stop(D02)에서 동일 외부 적 접근·시전·Follow 복귀 검증
	if (ScenarioStep == 2)
	{
		const bool bPathFailed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
		});
		if (!bPathFailed)
		{
			return {};
		}
		if (Pet.GetCommandState().Tactic != EPetTactic::Guard || Combat->GetActiveSkillCooldownRemaining() > 0.f || ObservedSkillCastCount != 0)
		{
			return FailAndCleanup(TEXT("T06e 전투 허용 Guard 실패 시 전술/쿨다운 보존 위반"));
		}

		// Guard + Stop 설정 후 D02 예외로 경계 외부 접근 시작
		FPetCommand StopCmd;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		ActiveManager->DispatchSelected(StopCmd);

		ABaseEnemyCharacter* OutsideEnemy = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;
		if (!OutsideEnemy)
		{
			return FailAndCleanup(TEXT("T06e 외부 적 참조 무효"));
		}

		FPetCommand D02Skill;
		D02Skill.Kind = EPetCommandKind::EnemySkill;
		D02Skill.Enemy = FCombatTargetRef::Capture(OutsideEnemy);
		D02Skill.SkillId = TEXT("P06_T06e_Skill");
		const auto Res = ActiveManager->DispatchSelected(D02Skill);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06e Guard+Stop D02 스킬 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: Guard+Stop 외부 접근(쿨다운 0·일반공격 0) 및 D02 완료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 접근 중 쿨다운/일반공격 권한 0 감시 → 완료 시 Follow + !bStop 확인
	if (ScenarioStep == 3)
	{
		if (AI.GetActiveExecutionKey().Action == EPetAIAction::Approaching)
		{
			if (Combat->GetActiveSkillCooldownRemaining() > 0.f || Combat->HasNormalAttackAuthority())
			{
				return FailAndCleanup(TEXT("T06e 접근 중 쿨다운 소모 또는 일반 공격 발사 권한 발생"));
			}
		}

		const bool bD02Completed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bD02Completed)
		{
			return {};
		}

		if (ObservedSkillCastCount != 1 || Pet.GetCommandState().Tactic != EPetTactic::Follow || Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T06e D02 완료 후 Follow 전환 또는 Stop 해제 실패"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T06e 전투 허용 Guard 경계 제한(D07) 및 Guard+Stop 외부 접근·시전·Follow 복귀(D02) 통과");
		LiveDetail = TEXT("모든 T06e 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickSkillApproachInvalidationScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T06g 시험 컨텍스트 무효"));
	}

	// 단계 0: 초기 기본 스킬 로드 완료 후 접근 스킬 A(260cm) 및 교체 스킬 B 준비 + Stop 상태 설정
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		UPetActiveSkillDataAsset* SkillA = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P06_T06g_SkillA"), 0.2f, 0.5f, 260.f, KeptSkillFixtures);
		UPetActiveSkillDataAsset* SkillB = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P06_T06g_SkillB"), 0.2f, 0.5f, 900.f, KeptSkillFixtures);
		if (!SkillA || !SkillB)
		{
			return FailAndCleanup(TEXT("T06g 스킬 복제 실패"));
		}

		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand StopCmd;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		ActiveManager->DispatchSelected(StopCmd);

		Combat->SetActiveSkillOverride(SkillA, TEXT("T06g_A"));
		LiveDetail = TEXT("단계 0: T06g 스킬 A 로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 스킬 A 로드 후 원거리 적 대상 접근 시작 → 접근 중 스킬 B로 교체
	if (ScenarioStep == 1)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P06_T06g_SkillA"))
		{
			return {};
		}

		ABaseEnemyCharacter* Enemy = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(850.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!Enemy)
		{
			return FailAndCleanup(TEXT("T06g 원거리 적 스폰 실패"));
		}

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(Enemy);
		SkillCmd.SkillId = TEXT("P06_T06g_SkillA");
		const auto Res = ActiveManager->DispatchSelected(SkillCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06g 스킬 A 접근 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: 스킬 A Approaching 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: 접근 중 스킬 B로 교체 → SkillUnavailable 확인 (다른 스킬 시전=0, 쿨다운=0)
	if (ScenarioStep == 2)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Approaching)
		{
			return {};
		}
		Combat->SetActiveSkillOverride(KeptSkillFixtures[1].Get(), TEXT("T06g_B"));
		LiveDetail = TEXT("단계 2: 접근 중 유효 스킬 교체 → SkillUnavailable 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: SkillUnavailable 확인 후 스킬 A 재적용 및 대상 세대 무효화 시험 준비
	if (ScenarioStep == 3)
	{
		const bool bUnavailable = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::SkillUnavailable;
		});
		if (!bUnavailable)
		{
			return {};
		}
		if (ObservedSkillCastCount != 0 || Combat->GetActiveSkillCooldownRemaining() > 0.f || !Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T06g 스킬 교체 실패 후 시전/쿨다운/Stop 보존 위반"));
		}

		Combat->SetActiveSkillOverride(KeptSkillFixtures[0].Get(), TEXT("T06g_A_Again"));
		LiveDetail = TEXT("단계 3: 대상 세대 무효화 시험용 스킬 A 재로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 4: 스킬 A 재로드 후 접근 시작 → 적 비활성화로 TargetLost 유도
	if (ScenarioStep == 4)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P06_T06g_SkillA"))
		{
			return {};
		}

		ABaseEnemyCharacter* Enemy = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;
		if (!Enemy)
		{
			return FailAndCleanup(TEXT("T06g 적 참조 무효"));
		}
		Enemy->SetActorLocation(Pet.GetActorLocation() + FVector(850.f, 0.f, 0.f));

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(Enemy);
		SkillCmd.SkillId = TEXT("P06_T06g_SkillA");
		const auto Res = ActiveManager->DispatchSelected(SkillCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T06g 대상 세대 시험 스킬 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 4: 대상 세대 무효화용 Approaching 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 5: 접근 중 적 비활성화 → TargetLost 확인
	if (ScenarioStep == 5)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Approaching)
		{
			return {};
		}
		if (ABaseEnemyCharacter* Enemy = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr)
		{
			Enemy->DeactivateActor_Implementation();
		}
		LiveDetail = TEXT("단계 5: TargetLost 종결 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 6: TargetLost 확인 후 완료
	if (ScenarioStep == 6)
	{
		const bool bTargetLost = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
		});
		if (!bTargetLost)
		{
			return {};
		}
		if (ObservedSkillCastCount != 0 || Combat->GetActiveSkillCooldownRemaining() > 0.f || !Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T06g 대상 상실 후 시전/쿨다운/Stop 보존 위반"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T06g 접근 중 유효 스킬 교체(SkillUnavailable)·대상 세대 상실(TargetLost)·시전/쿨다운 0 통과");
		LiveDetail = TEXT("모든 T06g 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

bool FPetAITestAssetBuilder::CreateAndSaveP06TestAssets(FString& OutError)
{
	const TCHAR* TreePackageName = TEXT("/Game/AI/Pet/ST_PetCommand");
	const TCHAR* TreeObjectPath = TEXT("/Game/AI/Pet/ST_PetCommand.ST_PetCommand");
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!IsValid(Pilot) || !Pilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("P06 Pilot DA 미준비");
		return false;
	}

	UWorld* TestWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	if (!IsValid(TestWorld) || !TestWorld->PersistentLevel)
	{
		OutError = TEXT("P06 시험 레벨(L_PetCommands) 로드 실패");
		return false;
	}

	// 1. /Game/AI/Pet/ST_PetCommand를 P06 Casting 최우선 Leaf 포함 구조로 재컴파일·저장
	UStateTree* Tree = nullptr;
	if (FPackageName::DoesPackageExist(TreePackageName))
	{
		Tree = LoadObject<UStateTree>(nullptr, TreeObjectPath);
	}
	if (IsValid(Tree))
	{
		Tree->Modify();
		if (!PopulateAndCompilePetStateTree(Tree, true, OutError)
			|| !SaveAssetPackage(Tree->GetOutermost(), Tree, OutError))
		{
			return false;
		}
	}
	else
	{
		UPackage* TreePackage = CreatePackage(TreePackageName);
		Tree = BuildCompiledPetStateTree(TreePackage, TEXT("ST_PetCommand"), true, OutError);
		if (!Tree || !SaveAssetPackage(TreePackage, Tree, OutError))
		{
			return false;
		}
	}

	// 2. L_PetCommands에 P06 FunctionalTest 액터 3종 미배치 시에만 추가 (기존 P03/P04/P05/Fixture 보존)
	struct FP06ActorSpec
	{
		FName Name;
		FName Scenario;
		FVector Location;
		float TimeLimit;
	};
	const FP06ActorSpec Specs[] = {
		{ TEXT("FT_PetCommands_T06b_CastProtection"), CastProtectionScenarioId, FVector(0., 0., 120.), 30.f },
		{ TEXT("FT_PetCommands_T06e_StopSkillTactics"), StopSkillTacticsScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T06g_SkillApproachInvalidation"), SkillApproachInvalidationScenarioId, FVector(0., 0., 120.), 30.f }
	};

	bool bLevelModified = false;
	for (const FP06ActorSpec& Spec : Specs)
	{
		if (FindObject<APetCommandsFunctionalTest>(TestWorld->PersistentLevel, *Spec.Name.ToString()))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.Name = Spec.Name;
		Params.OverrideLevel = TestWorld->PersistentLevel;
		APetCommandsFunctionalTest* Test = TestWorld->SpawnActor<APetCommandsFunctionalTest>(
			APetCommandsFunctionalTest::StaticClass(), Spec.Location, FRotator::ZeroRotator, Params);
		if (!Test)
		{
			OutError = FString::Printf(TEXT("P06 FunctionalTest 배치 실패: %s"), *Spec.Name.ToString());
			return false;
		}
		Test->SetActorLabel(Spec.Name.ToString());
		Test->TestLabel = Spec.Name.ToString();
		Test->ScenarioId = Spec.Scenario;
		Test->PilotPetDataAsset = Pilot;
		Test->TimeLimit = Spec.TimeLimit;
		bLevelModified = true;
	}

	if (bLevelModified && !SaveAssetPackage(TestWorld->GetOutermost(), TestWorld, OutError))
	{
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[FPetAITestAssetBuilder] P06 ST_PetCommand 재컴파일(Casting 포함) 및 L_PetCommands 배치 완료 (레벨변경=%d)"), bLevelModified ? 1 : 0);
	return true;
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04SetupAssetsTest,
	"BornToEndure.PetAI.P04.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04SetupAssetsTest::RunTest(const FString& Parameters)
{
	FString Error;
	if (!FPetAITestAssetBuilder::CreateAndSaveP04TestAssets(Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}

class FRunPetP04PIEScenario final : public IAutomationLatentCommand
{
public:
	FRunPetP04PIEScenario(FAutomationTestBase& InTest, FName InScenarioId, float InTimeoutSeconds = 35.f)
		: Test(InTest)
		, TargetScenarioId(InScenarioId)
		, TimeoutSeconds(InTimeoutSeconds)
	{
	}

	virtual bool Update() override
	{
		if (FPlatformTime::Seconds() - StartedAt > static_cast<double>(TimeoutSeconds) + 15.0)
		{
			Runner.AbortScenario(TEXT("PIE Automation 시간 초과"));
			Test.AddError(FString::Printf(TEXT("P04 PIE 시작 또는 Functional Test 시간 초과 (%s)"), *TargetScenarioId.ToString()));
			return true;
		}

		UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
		if (!World || !World->HasBegunPlay())
		{
			return false;
		}

		if (!bStarted)
		{
			APetCommandsFunctionalTest* MatchingActor = nullptr;
			APetCommandsFunctionalTest* FallbackActor = nullptr;
			for (TActorIterator<APetCommandsFunctionalTest> It(World); It; ++It)
			{
				if (It->ScenarioId == TargetScenarioId)
				{
					MatchingActor = *It;
					break;
				}
				if (It->ScenarioId == ReturnScenarioId)
				{
					FallbackActor = *It;
				}
			}

			// 해당 시나리오 액터가 아직 미배치된 경우 기존 Return 액터 기준 Anchor와 Pilot DA로 실행 가능
			APetCommandsFunctionalTest* SourceActor = MatchingActor ? MatchingActor : FallbackActor;
			UPetBaseDataAsset* PilotAsset = SourceActor
				? SourceActor->PilotPetDataAsset.LoadSynchronous()
				: LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
			const FVector Anchor = SourceActor ? SourceActor->GetActorLocation() : FVector(0., 0., 120.);
			const float Limit = SourceActor && SourceActor->TimeLimit > 0.f ? SourceActor->TimeLimit : TimeoutSeconds;

			FString Error;
			bStarted = Runner.StartScenario(World, TargetScenarioId, PilotAsset, Limit, Anchor, Error);
			if (!bStarted)
			{
				if (Runner.GetStatus().Stage == EPetAIScenarioStage::Skipped)
				{
					Test.AddWarning(Error);
				}
				else
				{
					Test.AddError(Error);
				}
				return true;
			}
			return false;
		}

		const FPetAIScenarioResult Result = Runner.TickScenario(World->GetDeltaSeconds());
		if (Result.bFinished)
		{
			if (Result.bPassed)
			{
				Test.AddInfo(Result.Summary);
			}
			else if (Result.bSkipped)
			{
				Test.AddWarning(Result.Summary);
			}
			else
			{
				Test.AddError(Result.Summary);
			}
		}
		return Result.bFinished;
	}

private:
	FAutomationTestBase& Test;
	FName TargetScenarioId;
	float TimeoutSeconds = 35.f;
	double StartedAt = FPlatformTime::Seconds();
	bool bStarted = false;
	FPetAIWorldScenarioRunner Runner;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04LateExitStateTest,
	"BornToEndure.PetAI.P04.T04e.LateExitState", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04LateExitStateTest::RunTest(const FString& Parameters)
{
	// 격리 월드에서 실제 APetCompanionAIController 생성 및 구 Leaf 늦은 StopReturn 차단 확인
	UGameInstance* GameInstance = NewObject<UGameInstance>(GEngine);
	if (!TestNotNull(TEXT("격리 GameInstance 생성"), GameInstance))
	{
		return false;
	}
	GameInstance->AddToRoot();
	GameInstance->InitializeStandalone();
	UWorld* TestWorld = GameInstance->GetWorld();
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!TestTrue(TEXT("격리 World GameMode 설정"), TestWorld && TestWorld->SetGameMode(URL)))
	{
		GameInstance->Shutdown();
		GameInstance->RemoveFromRoot();
		return false;
	}
	TestWorld->CreateAISystem();
	TestWorld->InitializeActorsForPlay(URL);
	TestWorld->BeginPlay();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APetCompanionAIController* AI = TestWorld->SpawnActor<APetCompanionAIController>(APetCompanionAIController::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	TestNotNull(TEXT("APetCompanionAIController 스폰"), AI);

	if (AI)
	{
		const uint64 Gen = AI->GetPossessGeneration();
		FPetAIExecutionKey OldKey;
		OldKey.Action = EPetAIAction::Returning;
		OldKey.ApproachPurpose = EPetAIApproachPurpose::Return;
		OldKey.LifeGeneration = 1;
		OldKey.DestinationRevision = 1;

		FPetAIExecutionKey NewKey = OldKey;
		NewKey.DestinationRevision = 2;

		// 신 키를 활성 키로 확정한 뒤 구 키 및 구 세대로 늦은 StopReturn/ClearActiveExecutionKey 호출
		TestTrue(TEXT("신규 실행 키 확정"), AI->CommitActiveExecutionKey(NewKey, Gen));
		AI->StopReturn(OldKey, Gen);
		AI->ClearActiveExecutionKey(OldKey, Gen);
		TestTrue(TEXT("구 키의 늦은 ExitState가 신 활성 키를 해제하지 않음"), AI->GetActiveExecutionKey() == NewKey);

		AI->StopReturn(NewKey, Gen + 1);
		AI->ClearActiveExecutionKey(NewKey, Gen + 1);
		TestTrue(TEXT("불일치 세대의 늦은 ExitState가 신 활성 키를 해제하지 않음"), AI->GetActiveExecutionKey() == NewKey);

		// 일치하는 키·세대로 종료할 때만 정상 해제
		AI->ClearActiveExecutionKey(NewKey, Gen);
		TestFalse(TEXT("일치하는 키·세대 종료 시 활성 키 정상 해제"), AI->GetActiveExecutionKey().IsValid());
	}

	TestWorld->EndPlay(EEndPlayReason::EndPlayInEditor);
	GameInstance->Shutdown();
	if (GEngine)
	{
		GEngine->DestroyWorldContext(TestWorld);
		TestWorld->DestroyWorld(false);
	}
	GameInstance->RemoveFromRoot();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04PIEReturnTest,
	"BornToEndure.PetAI.P04.PIE.Return", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04PIEReturnTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P04 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, ReturnScenarioId, 35.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04PIEBoundaryTest,
	"BornToEndure.PetAI.P04.PIE.Boundary", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04PIEBoundaryTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P04 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, BoundaryScenarioId, 35.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04PIERoamTest,
	"BornToEndure.PetAI.P04.PIE.Roam", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04PIERoamTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P04 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, RoamScenarioId, 25.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP04PIETerrainTest,
	"BornToEndure.PetAI.P04.PIE.Terrain", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP04PIETerrainTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P04 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, TerrainScenarioId, 35.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05SetupAssetsTest,
	"BornToEndure.PetAI.P05.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05SetupAssetsTest::RunTest(const FString& Parameters)
{
	FString Error;
	if (!FPetAITestAssetBuilder::CreateAndSaveP05TestAssets(Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05PIETargetRetentionTest,
	"BornToEndure.PetAI.P05.PIE.TargetRetention", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05PIETargetRetentionTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P05 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, TargetRetentionScenarioId, 30.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05PIEGuardCombatTest,
	"BornToEndure.PetAI.P05.PIE.GuardCombat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05PIEGuardCombatTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P05 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, GuardCombatScenarioId, 30.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP05PIEFreeRoamTest,
	"BornToEndure.PetAI.P05.PIE.FreeRoam", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP05PIEFreeRoamTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P05 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, FreeRoamCombatScenarioId, 30.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06SetupAssetsTest,
	"BornToEndure.PetAI.P06.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP06SetupAssetsTest::RunTest(const FString& Parameters)
{
	FString Error;
	if (!FPetAITestAssetBuilder::CreateAndSaveP06TestAssets(Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06PIECastProtectionTest,
	"BornToEndure.PetAI.P06.PIE.T06b_CastProtection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP06PIECastProtectionTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P06 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, CastProtectionScenarioId, 30.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06PIEStopSkillTacticsTest,
	"BornToEndure.PetAI.P06.PIE.T06e_StopSkillTactics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP06PIEStopSkillTacticsTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P06 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, StopSkillTacticsScenarioId, 35.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06PIESkillApproachInvalidationTest,
	"BornToEndure.PetAI.P06.PIE.T06g_SkillApproachInvalidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP06PIESkillApproachInvalidationTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P06 PIE 시험은 사용 중인 PIE 세션이 없는 Editor에서만 시작"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRunPetP04PIEScenario(*this, SkillApproachInvalidationScenarioId, 30.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
