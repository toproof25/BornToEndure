/**
 * @file PetAISkillExecutionTests.cpp
 * @brief P06 액티브 스킬 적격성, 0초·지연 시전 수명, 교체 격리, Stop 정책 및 공격 재개를 검증합니다.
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
#include "Components/StateTreeAIComponent.h"
#include "Containers/Ticker.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Data/CombatTypes.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/DamageEvents.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Item/Weapon/BaseWeapon.h"
#include "NiagaraSystem.h"
#include "PetAIWorldScenario.h"
#include "StateTree.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Tests/CombatExtensionFixture.h"
#include "TimerManager.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags P06TestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const TCHAR* P06PilotDataPath = TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot");
	const TCHAR* P06PowerShotPath = TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestPowerShot.DA_Skill_TestPowerShot");
	const TCHAR* P06HealingFieldPath = TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestHealingField.DA_Skill_TestHealingField");
	const TCHAR* P06SelfBuffPath = TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestSelfBuff.DA_Skill_TestSelfBuff");

	/** 격리 월드에서 StateTree Pilot Pet과 적·무기·스킬 픽스처를 구성하고 정리하는 헬퍼입니다. */
	struct FP06IsolatedSkillFixture
	{
		UGameInstance* GameInstance = nullptr;
		UWorld* World = nullptr;
		TWeakObjectPtr<APawn> OwnerPlayer;
		TWeakObjectPtr<UPetManagerComponent> Manager;
		TWeakObjectPtr<APetCompanionCharacter> Pet;
		TWeakObjectPtr<APetCompanionAIController> AI;
		TArray<TWeakObjectPtr<ABaseEnemyCharacter>> Enemies;
		TStrongObjectPtr<UPetBaseDataAsset> PilotCopy;
		TStrongObjectPtr<UStateTree> TempRuntimeTree;
		TStrongObjectPtr<UDataTable> TempWeaponTable;
		TStrongObjectPtr<UPetFireWeaponItemDataAsset> TempWeaponData;
		TArray<TStrongObjectPtr<UPetActiveSkillDataAsset>> KeptSkills;
		FDelegateHandle CastHandle;

		~FP06IsolatedSkillFixture()
		{
			Shutdown();
		}

		bool Initialize(FString& OutError)
		{
			UPetBaseDataAsset* SourcePilot = LoadObject<UPetBaseDataAsset>(nullptr, P06PilotDataPath);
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
			if (!Pool)
			{
				OutError = TEXT("UItemPoolSubsystem 조회 실패");
				return false;
			}

			PilotCopy.Reset(DuplicateObject<UPetBaseDataAsset>(SourcePilot, GetTransientPackage()));
			if (!PilotCopy.IsValid())
			{
				OutError = TEXT("Pilot DA 메모리 복제 실패");
				return false;
			}

			TempRuntimeTree.Reset(FPetAITestAssetBuilder::BuildCompiledRuntimeStateTree(
				GetTransientPackage(), TEXT("P06_InMemoryRuntimeST"), OutError));
			if (!TempRuntimeTree.IsValid())
			{
				return false;
			}
			PilotCopy->StateTree = TempRuntimeTree.Get();
			PilotCopy->DefaultActiveSkill.Reset();

			UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
				TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
			if (!PetClass)
			{
				OutError = TEXT("BP_PetCompanionCharacter2 로드 실패");
				return false;
			}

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
			if (FWeaponItemDataRow* Row = TempWeaponTable->FindRow<FWeaponItemDataRow>(PilotCopy->StartWeaponID, TEXT("P06Fixture")))
			{
				if (UPetFireWeaponItemDataAsset* SourceWeapon = Cast<UPetFireWeaponItemDataAsset>(Row->WeaponItemDataAsset.LoadSynchronous()))
				{
					TempWeaponData.Reset(DuplicateObject<UPetFireWeaponItemDataAsset>(SourceWeapon, GetTransientPackage()));
					TempWeaponData->OnHitEffects.Reset();
					Row->WeaponItemDataAsset = TempWeaponData.Get();
				}
			}
			Pool->InitializeItemPoolSubsystem(TempWeaponTable.Get(), 1);

			// 소유 Pawn과 Pet 스폰·준비 (동기 SpawnAndAddPet 사용)
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			APawn* SpawnedOwner = World->SpawnActor<APawn>(
				APawn::StaticClass(), FVector(0.f, 0.f, 100.f), FRotator::ZeroRotator, SpawnParams);
			if (!SpawnedOwner)
			{
				OutError = TEXT("Owner Pawn 스폰 실패");
				return false;
			}
			USceneComponent* OwnerRoot = NewObject<USceneComponent>(SpawnedOwner);
			SpawnedOwner->AddInstanceComponent(OwnerRoot);
			SpawnedOwner->SetRootComponent(OwnerRoot);
			OwnerRoot->RegisterComponent();
			SpawnedOwner->SetActorLocation(FVector(0.f, 0.f, 100.f));

			UPetManagerComponent* SpawnedManager = NewObject<UPetManagerComponent>(SpawnedOwner);
			SpawnedOwner->AddInstanceComponent(SpawnedManager);
			SpawnedManager->RegisterComponent();
			SpawnedManager->DefaultPetClass = PetClass;

			OwnerPlayer = SpawnedOwner;
			Manager = SpawnedManager;

			APetCompanionCharacter* SpawnedPet = Manager->SpawnAndAddPet(TEXT("Pet_01"), PilotCopy.Get());
			if (!IsValid(SpawnedPet))
			{
				OutError = TEXT("SpawnAndAddPet 실패");
				return false;
			}

			APetCompanionAIController* SpawnedAI = Cast<APetCompanionAIController>(SpawnedPet->GetController());
			if (!SpawnedAI)
			{
				OutError = TEXT("APetCompanionAIController 조회 실패");
				return false;
			}

			Pet = SpawnedPet;
			AI = SpawnedAI;
			if (UCharacterMovementComponent* Move = Pet->GetCharacterMovement())
			{
				Move->GravityScale = 0.f;
				Move->StopMovementImmediately();
			}
			TickWorld(0.05f, 2);
			return true;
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
			FEnemyDataRow Row{};
			Row.Health = Health;
			Enemy->ActivateActor_Implementation();
			if (!Enemy->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Enemy->MarkEnemyCombatReady())
			{
				Enemy->Destroy();
				return nullptr;
			}
			if (UCharacterMovementComponent* Move = Enemy->GetCharacterMovement())
			{
				Move->GravityScale = 0.f;
				Move->StopMovementImmediately();
			}
			if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
			{
				Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
				Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			}
			Enemies.Add(Enemy);
			return Enemy;
		}

		UPetActiveSkillDataAsset* MakeSkillCopy(const TCHAR* AssetPath, FName SkillId, float CastSeconds, float CooldownSeconds, float CastRangeCm)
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
			KeptSkills.Emplace(Copy);
			return Copy;
		}

		void TickWorld(float DeltaSeconds, int32 Steps = 1)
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

		bool IsSkillReady(FName ExpectedSkillId) const
		{
			const APetCompanionCharacter* P = Pet.Get();
			const UPetCombatComponent* Combat = P ? P->GetCombatComponent() : nullptr;
			if (!Combat || Combat->IsActiveSkillLoading())
			{
				return false;
			}
			const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
			return Eff && Eff->SkillId == ExpectedSkillId;
		}

		void Shutdown()
		{
			if (APetCompanionCharacter* P = Pet.Get(); IsValid(P) && CastHandle.IsValid())
			{
				if (UPetCombatComponent* Combat = P->GetCombatComponent())
				{
					Combat->OnActiveSkillCastEnded.Remove(CastHandle);
				}
			}
			CastHandle.Reset();

			if (World)
			{
				for (TWeakObjectPtr<ABaseEnemyCharacter>& Enemy : Enemies)
				{
					if (Enemy.IsValid())
					{
						Enemy->Destroy();
					}
				}
				Enemies.Reset();
				if (Pet.IsValid())
				{
					Pet->Destroy();
				}
				if (OwnerPlayer.IsValid())
				{
					OwnerPlayer->Destroy();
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
			TempRuntimeTree.Reset();
			TempWeaponTable.Reset();
			TempWeaponData.Reset();
			KeptSkills.Reset();
		}
	};

	bool WaitSkillStep(const TSharedPtr<FP06IsolatedSkillFixture>& Fixture, FName ExpectedSkillId, double Deadline)
	{
		if (!Fixture.IsValid() || !Fixture->Pet.IsValid())
		{
			return true;
		}
		if (Fixture->IsSkillReady(ExpectedSkillId))
		{
			return true;
		}
		if (FPlatformTime::Seconds() >= Deadline)
		{
			return true;
		}
		Fixture->TickWorld(0.02f, 1);
		return false;
	}
}

// ============================================================================
// T06e: Stop EnemySkill Policy Table (Parameterized Pure Policy Automation)
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06T06eStopSkillPolicyTableTest,
	"BornToEndure.PetAI.P06.T06e.StopSkillPolicyTable", P06TestFlags)

bool FPetP06T06eStopSkillPolicyTableTest::RunTest(const FString& Parameters)
{
	const EPetTactic Tactics[] = { EPetTactic::Follow, EPetTactic::Guard, EPetTactic::Free };
	const FGuid PetId = FGuid::NewGuid();

	for (const EPetTactic Tactic : Tactics)
	{
		FPetCommandState State;
		State.PetId = PetId;
		State.LifeGeneration = 1;
		State.Tactic = Tactic;
		if (Tactic == EPetTactic::Guard)
		{
			State.GuardLocation = FVector(100.f, 200.f, 0.f);
		}
		State.bStop = true;

		FPetCommandContext Ctx;
		Ctx.NowSeconds = 10.0;
		Ctx.bOwnedInWorld = true;
		Ctx.bReady = true;
		Ctx.bAlive = true;
		Ctx.Incoming.bTargetSpecified = true;
		Ctx.Incoming.bTargetCurrent = true;
		Ctx.Incoming.bSupportedTarget = true;
		Ctx.Incoming.bSkillAvailable = true;
		Ctx.Incoming.bNeedsMovement = true;

		FPetCommandEvent SubmitEv;
		SubmitEv.Signal = EPetCommandSignal::Submit;
		SubmitEv.LifeGeneration = 1;
		SubmitEv.Command.PetId = PetId;
		SubmitEv.Command.OrderSequence = 1;
		SubmitEv.Command.Kind = EPetCommandKind::EnemySkill;
		SubmitEv.Command.SkillId = TEXT("P06_TestEnemySkill");

		FPetCommandDecision D1 = ReducePetCommand(State, SubmitEv, Ctx);
		TestTrue(TEXT("Stop 상태 적 스킬 수락"), D1.NextState.Active.IsSet() && D1.NextState.Active->bIssuedUnderStop);
		TestEqual(TEXT("Guard+Stop에서만 경계 예외 적용"), D1.bBypassBoundary, Tactic == EPetTactic::Guard);

		FPetCommandEvent CastEv;
		CastEv.Signal = EPetCommandSignal::EnterStage;
		CastEv.Stage = EPetCommandStage::Casting;
		CastEv.LifeGeneration = 1;
		CastEv.ActionGeneration = D1.NextState.Active->ActionGeneration;
		CastEv.Command = SubmitEv.Command;
		FPetCommandDecision D2 = ReducePetCommand(D1.NextState, CastEv, Ctx);
		TestEqual(TEXT("Casting 단계 진입"), D2.NextState.Active->Stage, EPetCommandStage::Casting);

		FPetCommandEvent SuccessEv = CastEv;
		SuccessEv.Signal = EPetCommandSignal::Success;
		SuccessEv.Reason = EPetCommandReason::None;
		FPetCommandDecision D3 = ReducePetCommand(D2.NextState, SuccessEv, Ctx);
		TestEqual(TEXT("D02 정상 완료 후 Follow 전환"), D3.NextState.Tactic, EPetTactic::Follow);
		TestFalse(TEXT("D02 정상 완료 후 Stop 해제"), D3.NextState.bStop);
		TestTrue(TEXT("D02 정상 완료 후 자율 전투 허용"), D3.bAllowAutonomousCombat);

		FPetCommandEvent FailEv = CastEv;
		FailEv.Signal = EPetCommandSignal::Failure;
		FailEv.Reason = EPetCommandReason::PathFailed;
		FPetCommandDecision DFail = ReducePetCommand(D2.NextState, FailEv, Ctx);
		TestEqual(TEXT("D07 실패 시 기존 전술 보존"), DFail.NextState.Tactic, Tactic);
		TestTrue(TEXT("D07 실패 시 Stop 보존"), DFail.NextState.bStop);
		TestFalse(TEXT("D07 실패 시 자율 전투 차단 유지"), DFail.bAllowAutonomousCombat);

		FPetCommandEvent NewerStop;
		NewerStop.Signal = EPetCommandSignal::Submit;
		NewerStop.LifeGeneration = 1;
		NewerStop.Command.PetId = PetId;
		NewerStop.Command.OrderSequence = 2;
		NewerStop.Command.Kind = EPetCommandKind::SetStop;
		NewerStop.Command.bEnabled = true;
		FPetCommandDecision DNewStop = ReducePetCommand(D2.NextState, NewerStop, Ctx);
		FPetCommandDecision DAfterNewStop = ReducePetCommand(DNewStop.NextState, SuccessEv, Ctx);
		TestTrue(TEXT("시전 중 최신 Stop 설정 보존"), DAfterNewStop.NextState.bStop);
		TestEqual(TEXT("전술 미변경 시 Follow 전환만 적용"), DAfterNewStop.NextState.Tactic, EPetTactic::Follow);
	}

	// 전투 허용 Guard(!bStop)에서는 경계 예외 미적용
	{
		FPetCommandState GuardCombatState;
		GuardCombatState.PetId = PetId;
		GuardCombatState.LifeGeneration = 1;
		GuardCombatState.Tactic = EPetTactic::Guard;
		GuardCombatState.GuardLocation = FVector(100.f, 200.f, 0.f);
		GuardCombatState.bStop = false;

		FPetCommandContext Ctx;
		Ctx.NowSeconds = 10.0;
		Ctx.bOwnedInWorld = true;
		Ctx.bReady = true;
		Ctx.bAlive = true;
		Ctx.Incoming.bTargetSpecified = true;
		Ctx.Incoming.bTargetCurrent = true;
		Ctx.Incoming.bSupportedTarget = true;
		Ctx.Incoming.bSkillAvailable = true;
		Ctx.Incoming.bNeedsMovement = true;

		FPetCommandEvent SubmitEv;
		SubmitEv.Signal = EPetCommandSignal::Submit;
		SubmitEv.LifeGeneration = 1;
		SubmitEv.Command.PetId = PetId;
		SubmitEv.Command.OrderSequence = 1;
		SubmitEv.Command.Kind = EPetCommandKind::EnemySkill;
		SubmitEv.Command.SkillId = TEXT("P06_TestEnemySkill");

		const FPetCommandDecision D = ReducePetCommand(GuardCombatState, SubmitEv, Ctx);
		TestFalse(TEXT("전투 허용 Guard에서는 경계 예외 미적용"), D.bBypassBoundary);
	}

	// Focus 미지정(bTargetSpecified=false) → InvalidTarget 구분 검증
	{
		FPetCommandState State;
		State.PetId = PetId;
		State.LifeGeneration = 1;

		FPetCommandContext Ctx;
		Ctx.NowSeconds = 10.0;
		Ctx.bOwnedInWorld = true;
		Ctx.bReady = true;
		Ctx.bAlive = true;
		Ctx.Incoming.bTargetSpecified = false;
		Ctx.Incoming.bTargetCurrent = false;
		Ctx.Incoming.bSupportedTarget = true;
		Ctx.Incoming.bSkillAvailable = true;

		FPetCommandEvent SubmitEv;
		SubmitEv.Signal = EPetCommandSignal::Submit;
		SubmitEv.LifeGeneration = 1;
		SubmitEv.Command.PetId = PetId;
		SubmitEv.Command.OrderSequence = 1;
		SubmitEv.Command.Kind = EPetCommandKind::EnemySkill;
		SubmitEv.Command.SkillId = TEXT("P06_TestEnemySkill");

		const FPetCommandDecision D = ReducePetCommand(State, SubmitEv, Ctx);
		TestTrue(TEXT("미지정 Focus는 InvalidTarget 거부"),
			D.Results.Num() == 1 && D.Results[0].Outcome == EPetCommandOutcome::Rejected
			&& D.Results[0].Reason == EPetCommandReason::InvalidTarget);
	}

	return true;
}

// ============================================================================
// T06a: Focus Eligibility, Cooldown, OwnerPlayer, Self Conditions, AutoSkill
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06T06aFocusAndAutoSkillTest,
	"BornToEndure.PetAI.P06.T06a.FocusEligibilityAndAutoSkill", P06TestFlags)

bool FPetP06T06aFocusAndAutoSkillTest::RunTest(const FString& Parameters)
{
	TSharedPtr<FP06IsolatedSkillFixture> Fixture = MakeShared<FP06IsolatedSkillFixture>();
	FString Error;
	if (!TestTrue(TEXT("P06 격리 월드 픽스처 준비"), Fixture->Initialize(Error)))
	{
		AddError(Error);
		return false;
	}

	APetCompanionCharacter* Pet = Fixture->Pet.Get();
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	ABaseEnemyCharacter* EnemyA = Fixture->SpawnEnemy(Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f));
	UPetActiveSkillDataAsset* EnemySkill = Fixture->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06a_Enemy"), 0.f, 0.4f, 600.f);
	UPetActiveSkillDataAsset* OwnerPlayerSkill = Fixture->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06a_OwnerPlayer"), 0.f, 0.4f, 600.f);
	UPetActiveSkillDataAsset* HealSkill = Fixture->MakeSkillCopy(P06HealingFieldPath, TEXT("P06_T06a_Heal"), 0.f, 0.3f, 0.f);
	if (!TestNotNull(TEXT("적 A 스폰"), EnemyA)
		|| !TestNotNull(TEXT("EnemySkill 복제"), EnemySkill)
		|| !TestNotNull(TEXT("OwnerPlayerSkill 복제"), OwnerPlayerSkill)
		|| !TestNotNull(TEXT("HealSkill 복제"), HealSkill))
	{
		return false;
	}
	OwnerPlayerSkill->Target = EPetActiveSkillTarget::OwnerPlayer;
	const FSoftObjectPath MissingDependency(TEXT("/Game/Tests/Enemies/MissingSkillDependency.MissingSkillDependency"));
	UPetActiveSkillDataAsset* RequiredSkill = Fixture->MakeSkillCopy(
		P06PowerShotPath, TEXT("P02_RequiredDependency"), 0.f, 0.4f, 600.f);
	auto* OptionalPayload = EnemySkill->Effects[0].GetMutablePtr<FPetSkillProjectileEffect>();
	auto* RequiredPayload = RequiredSkill && RequiredSkill->Effects.Num() == 1
		? RequiredSkill->Effects[0].GetMutablePtr<FPetSkillProjectileEffect>() : nullptr;
	if (!TestNotNull(TEXT("선택 의존성 스킬 발사체"), OptionalPayload)
		|| !TestNotNull(TEXT("필수 의존성 스킬 발사체"), RequiredPayload))
	{
		return false;
	}
	OptionalPayload->Niagara = TSoftObjectPtr<UNiagaraSystem>(MissingDependency);
	const auto RequiredDefinition = MakeShared<TStrongObjectPtr<UStatusWeaponEffectDataAsset>>(NewObject<UStatusWeaponEffectDataAsset>());
	RequiredDefinition->Get()->StatusDefinition = TSoftObjectPtr<UCombatStatusEffectDataAsset>(MissingDependency);
	FWeaponEffectBinding& RequiredBinding = RequiredPayload->OnHitEffects.AddDefaulted_GetRef();
	RequiredBinding.BindingId = TEXT("RequiredDependency");
	RequiredBinding.EffectId = RequiredBinding.BindingId;
	RequiredBinding.EffectDefinition = RequiredDefinition->Get();

	TSharedPtr<int32> CastEndedCount = MakeShared<int32>(0);
	Fixture->CastHandle = Combat->OnActiveSkillCastEnded.AddLambda([CastEndedCount](const FPetActiveSkillCastResult&)
	{
		++(*CastEndedCount);
	});
	if (!TestTrue(TEXT("시험 Pet 슬롯 선택"), Fixture->Manager->SelectPetSlot(1)))
	{
		return false;
	}
	const auto Submit = [this, Fixture](const FPetCommand& Command)
	{
		const TArray<FPetCommandDispatchResult> Receipts = Fixture->Manager->DispatchSelected(Command);
		TestEqual(TEXT("선택 Pet 단일 명령 영수증"), Receipts.Num(), 1);
		return Receipts.Num() == 1 ? Receipts[0].Result : FPetCommandResult{};
	};

	FPetCommand StopCmd;
	StopCmd.Kind = EPetCommandKind::SetStop;
	StopCmd.bEnabled = true;
	Submit(StopCmd);

	// D02 완료 후 자율 AutoSkill 개입을 막아 수동 교체 검증만 격리
	FPetCommand AutoOff;
	AutoOff.Kind = EPetCommandKind::SetAutoSkill;
	AutoOff.bEnabled = false;
	Submit(AutoOff);

	// 초기 시너지 비동기 로드 완료 대기 후 오버라이드 적용
	const double InitDeadline = FPlatformTime::Seconds() + 0.25;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, EnemySkill, InitDeadline]()
	{
		if (FPlatformTime::Seconds() < InitDeadline)
		{
			Fixture->TickWorld(0.02f, 1);
			return false;
		}
		Fixture->Pet->GetCombatComponent()->SetActiveSkillOverride(EnemySkill, TEXT("T06a_Enemy"));
		return true;
	}));

	const double Deadline1 = FPlatformTime::Seconds() + 3.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, Deadline1]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06a_Enemy"), Deadline1);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, EnemyA, OwnerPlayerSkill, HealSkill, Submit, CastEndedCount, MissingDependency]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		UPetCombatComponent* C = P->GetCombatComponent();
		if (!TestTrue(TEXT("EnemySkill 로드 완료"), Fixture->IsSkillReady(TEXT("P06_T06a_Enemy"))))
		{
			return true;
		}

		TestNull(TEXT("선택 Niagara 참조는 해소되지 않음"), MissingDependency.ResolveObject());

		// 1. 미지정 Focus → InvalidTarget
		FPetCommand UnsetCmd;
		UnsetCmd.Kind = EPetCommandKind::EnemySkill;
		UnsetCmd.SkillId = TEXT("P06_T06a_Enemy");
		const FPetCommandResult UnsetRes = Submit(UnsetCmd);
		TestEqual(TEXT("미지정 Focus 거부"), UnsetRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("미지정 Focus 사유 InvalidTarget"), UnsetRes.Reason, EPetCommandReason::InvalidTarget);

		// 2. 캡처 후 재활성화된 적 → TargetLost
		const FCombatTargetRef StaleRef = FCombatTargetRef::Capture(EnemyA);
		EnemyA->DeactivateActor_Implementation();
		EnemyA->ActivateActor_Implementation();
		EnemyA->SetActorLocation(P->GetActorLocation() + FVector(220.f, 0.f, 0.f));
		FEnemyDataRow Row{};
		Row.Health = 5000.f;
		EnemyA->TryInitializeEnemy(Row, FWaveDifficultyValues());
		EnemyA->MarkEnemyCombatReady();
		if (UCapsuleComponent* Capsule = EnemyA->GetCapsuleComponent())
		{
			Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
			Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}

		FPetCommand StaleCmd = UnsetCmd;
		StaleCmd.Enemy = StaleRef;
		StaleCmd.SkillId = TEXT("P06_T06a_Enemy");
		const FPetCommandResult StaleRes = Submit(StaleCmd);
		TestEqual(TEXT("재활성화 적 거부"), StaleRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("재활성화 적 사유 TargetLost"), StaleRes.Reason, EPetCommandReason::TargetLost);

		// 3. 유효 적 스냅샷 → 수락 및 1회 시전, 쿨다운 중 재요청 거부
		FPetCommand ValidCmd = UnsetCmd;
		ValidCmd.Enemy = FCombatTargetRef::Capture(EnemyA);
		ValidCmd.SkillId = TEXT("P06_T06a_Enemy");
		const FPetCommandResult ValidRes = Submit(ValidCmd);
		TestEqual(TEXT("유효 적 스킬 수락"), ValidRes.Outcome, EPetCommandOutcome::Accepted);
		Fixture->TickWorld(0.05f, 4);
		TestEqual(TEXT("유효 적 스킬 1회 시전 완료"), *CastEndedCount, 1);
		TestTrue(TEXT("시전 후 쿨다운 시작"), C->GetActiveSkillCooldownRemaining() > 0.f);

		const FPetCommandResult CooldownRes = Submit(ValidCmd);
		TestEqual(TEXT("쿨다운 중 재요청 거부"), CooldownRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("쿨다운 중 거부 사유 SkillUnavailable"), CooldownRes.Reason, EPetCommandReason::SkillUnavailable);

		// 4. OwnerPlayer 대상 스킬 거부
		Fixture->TickWorld(0.1f, 6);
		C->SetActiveSkillOverride(OwnerPlayerSkill, TEXT("T06a_OwnerPlayer"));
		FPetCommand OwnerCmd = ValidCmd;
		OwnerCmd.Enemy = FCombatTargetRef::Capture(EnemyA);
		OwnerCmd.SkillId = TEXT("P06_T06a_OwnerPlayer");
		const FPetCommandResult OwnerRes = Submit(OwnerCmd);
		TestEqual(TEXT("OwnerPlayer 스킬 거부"), OwnerRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("OwnerPlayer 거부 사유 SkillUnavailable"), OwnerRes.Reason, EPetCommandReason::SkillUnavailable);

		// 5. HealSkill 로드 시작
		C->SetActiveSkillOverride(HealSkill, TEXT("T06a_Heal"));
		return true;
	}));

	const double Deadline2 = FPlatformTime::Seconds() + 5.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, Deadline2]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06a_Heal"), Deadline2);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, EnemySkill, Submit, CastEndedCount]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		UPetCombatComponent* C = P->GetCombatComponent();
		if (!TestTrue(TEXT("HealSkill 로드 완료"), Fixture->IsSkillReady(TEXT("P06_T06a_Heal"))))
		{
			return true;
		}

		// 만피 보장 후 Self 회복 거부 → 부상 적용 후 수락 및 1회 시전
		P->Heal(9999.f);
		FPetCommand HealFullCmd;
		HealFullCmd.Kind = EPetCommandKind::SupportSkill;
		HealFullCmd.SkillId = TEXT("P06_T06a_Heal");
		const FPetCommandResult FullRes = Submit(HealFullCmd);
		TestEqual(TEXT("만피 Self 회복 거부"), FullRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("만피 Self 회복 사유 SkillUnavailable"), FullRes.Reason, EPetCommandReason::SkillUnavailable);

		const float BeforeInjury = P->GetStatComponent()->GetCurrentHealth();
		const float Injury = P->TakeDamage(20.f, FDamageEvent(), nullptr, nullptr);
		TestTrue(TEXT("공통 피해 경로에서 부상 반영"),
			Injury > 0.f && P->IsPetAlive() && P->GetStatComponent()->GetCurrentHealth() == BeforeInjury - Injury);
		const int32 BeforeHeal = *CastEndedCount;
		const FPetCommandResult InjuredRes = Submit(HealFullCmd);
		TestEqual(TEXT("부상 시 Self 회복 수락"), InjuredRes.Outcome, EPetCommandOutcome::Accepted);
		Fixture->TickWorld(0.05f, 4);
		TestEqual(TEXT("부상 시 Self 회복 1회 시전"), *CastEndedCount, BeforeHeal + 1);

		// 6. AutoSkill 쿨다운 만료 재평가
		FPetCommand UnstopCmd;
		UnstopCmd.Kind = EPetCommandKind::SetStop;
		UnstopCmd.bEnabled = false;
		Submit(UnstopCmd);
		FPetCommand AutoOnCmd;
		AutoOnCmd.Kind = EPetCommandKind::SetAutoSkill;
		AutoOnCmd.bEnabled = true;
		Submit(AutoOnCmd);

		const int32 BeforeAuto = *CastEndedCount;
		Fixture->TickWorld(0.05f, 10);
		TestTrue(TEXT("AutoSkill 쿨다운 만료 후 자율 시전 발생"), *CastEndedCount >= BeforeAuto + 1);

		// 유효 스킬 교체(EnemySkill) → OnEffectiveActiveSkillChanged 재평가 준비
		C->SetActiveSkillOverride(EnemySkill, TEXT("T06a_AutoSwitch"));
		return true;
	}));

	const double Deadline3 = FPlatformTime::Seconds() + 7.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, Deadline3]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06a_Enemy"), Deadline3);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, CastEndedCount, RequiredSkill, Submit, AutoOff]()
	{
		const int32 BeforeSwitch = *CastEndedCount;
		Fixture->TickWorld(0.05f, 12);
		TestTrue(TEXT("유효 스킬 교체 후 AutoSkill 재평가 시전"), *CastEndedCount >= BeforeSwitch + 1);
		Submit(AutoOff);
		Fixture->TickWorld(0.05f, 12);
		Fixture->Pet->GetCombatComponent()->SetActiveSkillOverride(RequiredSkill, TEXT("P02_Required"));
		return true;
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, EnemySkill, RequiredDefinition, Submit, Deadline = 0.0]() mutable
	{
		UPetCombatComponent* C = Fixture->Pet->GetCombatComponent();
		if (Deadline == 0.0)
		{
			Deadline = FPlatformTime::Seconds() + 3.0;
		}
		if (C->IsActiveSkillLoading() && FPlatformTime::Seconds() < Deadline)
		{
			Fixture->TickWorld(0.02f, 1);
			return false;
		}
		TestFalse(TEXT("필수 의존성 후보 로드 종료"), C->IsActiveSkillLoading());
		TestTrue(TEXT("필수 의존성 미해소"), RequiredDefinition->Get()->StatusDefinition.Get() == nullptr);
		TestTrue(TEXT("필수 후보 실패 후 직전 스킬과 준비 상태 유지"),
			!C->IsActiveSkillLoadFailed() && Fixture->IsSkillReady(EnemySkill->SkillId) && C->GetEffectiveActiveSkill() == EnemySkill);

		// 실제 Manager 발령에서 독립 수신자를 지원하고 일반 Actor는 거부
		const FVector Origin = Fixture->Pet->GetActorLocation();
		ACombatExtensionReceiver* Receiver = Fixture->World->SpawnActor<ACombatExtensionReceiver>(
			Origin + FVector(0.f, 240.f, 0.f), FRotator::ZeroRotator);
		AActor* Prop = Fixture->World->SpawnActor<AActor>();
		if (TestNotNull(TEXT("명령용 독립 수신자"), Receiver) && TestNotNull(TEXT("명령 거부 대조 Actor"), Prop))
		{
			FPetCommand Command;
			Command.Kind = EPetCommandKind::Attack;
			Command.Enemy.Actor = Prop;
			TestEqual(TEXT("일반 Actor 공격 명령 거부"), Submit(Command).Reason, EPetCommandReason::UnsupportedTarget);
			Command.Enemy = FCombatTargetRef::Capture(Receiver);
			TestEqual(TEXT("독립 수신자 공격 도달"), Submit(Command).Outcome, EPetCommandOutcome::Accepted);
			Command.Kind = EPetCommandKind::EnemySkill;
			Command.SkillId = EnemySkill->SkillId;
			const FPetCommandResult SkillReceipt = Submit(Command);
			TestEqual(TEXT("독립 수신자 스킬 도달"), SkillReceipt.Outcome, EPetCommandOutcome::Accepted);
			TestEqual(TEXT("독립 수신자 스킬 거부 사유 없음"), SkillReceipt.Reason, EPetCommandReason::None);
		}
		Fixture->Shutdown();
		return true;
	}));

	return true;
}

// ============================================================================
// T06c: Abnormal Termination, Sync 0s Cast, Reentrancy, Downed/Removal Safety
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06T06cAbnormalTerminationTest,
	"BornToEndure.PetAI.P06.T06c.AbnormalTerminationAndSyncCast", P06TestFlags)

bool FPetP06T06cAbnormalTerminationTest::RunTest(const FString& Parameters)
{
	// 케이스 1~5를 독립 픽스처로 순차 실행
	TSharedPtr<FP06IsolatedSkillFixture> Fix1 = MakeShared<FP06IsolatedSkillFixture>();
	FString Error;
	if (!TestTrue(TEXT("T06c-1 격리 월드 준비"), Fix1->Initialize(Error)))
	{
		AddError(Error);
		return false;
	}
	ABaseEnemyCharacter* Enemy1 = Fix1->SpawnEnemy(Fix1->Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));
	UPetActiveSkillDataAsset* SyncSkill = Fix1->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06c_Sync"), 0.f, 0.5f, 600.f);
	UPetActiveSkillDataAsset* DelayedSkill = Fix1->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06c_Delayed"), 0.3f, 0.2f, 600.f);
	UPetActiveSkillDataAsset* BrokenSkill = Fix1->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06c_Broken"), 0.2f, 0.2f, 600.f);
	// T06c는 수동/직접 시전 수명만 격리 검증하므로 Stop + AutoSkill Off 설정
	{
		FPetCommand StopCmd;
		StopCmd.PetId = Fix1->Pet->GetPetInstanceId();
		StopCmd.OrderSequence = 1;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		Fix1->Pet->ReceivePetCommand(StopCmd);

		FPetCommand AutoOff;
		AutoOff.PetId = Fix1->Pet->GetPetInstanceId();
		AutoOff.OrderSequence = 2;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		Fix1->Pet->ReceivePetCommand(AutoOff);
	}

	const double InitD = FPlatformTime::Seconds() + 0.25;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fix1, SyncSkill, InitD]()
	{
		if (FPlatformTime::Seconds() < InitD)
		{
			Fix1->TickWorld(0.02f, 1);
			return false;
		}
		Fix1->Pet->GetCombatComponent()->SetActiveSkillOverride(SyncSkill, TEXT("T06c_Sync"));
		return true;
	}));

	const double D1 = FPlatformTime::Seconds() + 3.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fix1, D1]()
	{
		return WaitSkillStep(Fix1, TEXT("P06_T06c_Sync"), D1);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fix1, Enemy1, DelayedSkill]()
	{
		UPetCombatComponent* Combat = Fix1->Pet->GetCombatComponent();
		if (!TestTrue(TEXT("SyncSkill 로드"), Fix1->IsSkillReady(TEXT("P06_T06c_Sync"))))
		{
			return true;
		}

		// 1. 0초 동기 완료 + 종료 콜백 내 재진입 호출
		int32 NotifyCount = 0;
		bool bObservedSyncFlag = false;
		EPetActiveSkillCastEndReason ObservedReason = EPetActiveSkillCastEndReason::InvalidState;
		FDelegateHandle H = Combat->OnActiveSkillCastEnded.AddLambda(
			[Combat, Enemy1, &NotifyCount, &bObservedSyncFlag, &ObservedReason](const FPetActiveSkillCastResult& Res)
			{
				++NotifyCount;
				bObservedSyncFlag = Res.bWasSynchronous;
				ObservedReason = Res.EndReason;
				Combat->CancelActiveSkill();
				Combat->TryUseActiveSkill(FCombatTargetRef::Capture(Enemy1));
			});

		uint32 CastGen = 0;
		TOptional<FPetActiveSkillCastResult> Immediate;
		const bool bStarted = Combat->TryUseActiveSkillWithGeneration(FCombatTargetRef::Capture(Enemy1), CastGen, Immediate);
		Combat->OnActiveSkillCastEnded.Remove(H);

		TestTrue(TEXT("0초 동기 시전 시작 성공"), bStarted);
		TestTrue(TEXT("0초 동기 즉시 결과 반환"), Immediate.IsSet());
		TestTrue(TEXT("0초 동기 플래그 확인"), bObservedSyncFlag);
		TestEqual(TEXT("0초 동기 완료 사유"), ObservedReason, EPetActiveSkillCastEndReason::Completed);
		TestEqual(TEXT("종료 콜백 1회만 발행(재진입 중복 0)"), NotifyCount, 1);
		TestFalse(TEXT("시전 잔류 없음"), Combat->IsCastingActiveSkill());
		TestFalse(TEXT("권한 없는 일반 공격 재개 0"), Combat->HasNormalAttackAuthority());

		// 2. 지연 시전 스킬 로드 (대상 상실 / 효과 실패 / Downed / 제거 검증)
		Fix1->TickWorld(0.1f, 8);
		Combat->SetActiveSkillOverride(DelayedSkill, TEXT("T06c_Delayed"));
		return true;
	}));

	const double D2 = FPlatformTime::Seconds() + 5.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fix1, D2]()
	{
		return WaitSkillStep(Fix1, TEXT("P06_T06c_Delayed"), D2);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fix1, Enemy1, BrokenSkill]()
	{
		UPetCombatComponent* Combat = Fix1->Pet->GetCombatComponent();
		if (!TestTrue(TEXT("DelayedSkill 로드"), Fix1->IsSkillReady(TEXT("P06_T06c_Delayed"))))
		{
			return true;
		}

		// 2. 지연 시전 중 대상 상실 → TargetLost
		TArray<FPetActiveSkillCastResult> Results;
		FDelegateHandle H = Combat->OnActiveSkillCastEnded.AddLambda([&Results](const FPetActiveSkillCastResult& R) { Results.Add(R); });
		uint32 CastGen = 0;
		TOptional<FPetActiveSkillCastResult> Immediate;
		TestTrue(TEXT("지연 시전 시작"), Combat->TryUseActiveSkillWithGeneration(FCombatTargetRef::Capture(Enemy1), CastGen, Immediate));
		TestFalse(TEXT("지연 시전 즉시 완료 없음"), Immediate.IsSet());
		Enemy1->DeactivateActor_Implementation();
		Fix1->TickWorld(0.05f, 10);
		Combat->OnActiveSkillCastEnded.Remove(H);

		TestEqual(TEXT("대상 상실 종료 통지 1회"), Results.Num(), 1);
		if (Results.Num() == 1)
		{
			TestEqual(TEXT("대상 상실 사유 TargetLost"), Results[0].EndReason, EPetActiveSkillCastEndReason::TargetLost);
		}
		TestFalse(TEXT("대상 상실 후 시전 잔류 0"), Combat->IsCastingActiveSkill());

		// 3. 효과 실패(BrokenSkill) 준비
		Combat->SetActiveSkillOverride(BrokenSkill, TEXT("T06c_Broken"));
		return true;
	}));

	const double D3 = FPlatformTime::Seconds() + 7.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fix1, D3]()
	{
		return WaitSkillStep(Fix1, TEXT("P06_T06c_Broken"), D3);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fix1, BrokenSkill]()
	{
		UPetCombatComponent* Combat = Fix1->Pet->GetCombatComponent();
		if (!TestTrue(TEXT("BrokenSkill 로드"), Fix1->IsSkillReady(TEXT("P06_T06c_Broken"))))
		{
			return true;
		}
		ABaseEnemyCharacter* Enemy2 = Fix1->SpawnEnemy(Fix1->Pet->GetActorLocation() + FVector(200.f, 0.f, 0.f));

		TArray<FPetActiveSkillCastResult> Results;
		FDelegateHandle H = Combat->OnActiveSkillCastEnded.AddLambda([&Results](const FPetActiveSkillCastResult& R) { Results.Add(R); });
		uint32 CastGen = 0;
		TOptional<FPetActiveSkillCastResult> Immediate;
		TestTrue(TEXT("효과 실패 시험 시전 시작"), Combat->TryUseActiveSkillWithGeneration(FCombatTargetRef::Capture(Enemy2), CastGen, Immediate));
		if (FPetSkillProjectileEffect* Proj = BrokenSkill->Effects[0].GetMutablePtr<FPetSkillProjectileEffect>())
		{
			Proj->ProjectileClass = nullptr;
		}
		Fix1->TickWorld(0.05f, 8);
		Combat->OnActiveSkillCastEnded.Remove(H);

		TestEqual(TEXT("효과 실패 통지 1회"), Results.Num(), 1);
		if (Results.Num() == 1)
		{
			TestEqual(TEXT("효과 실패 사유 EffectFailed"), Results[0].EndReason, EPetActiveSkillCastEndReason::EffectFailed);
		}
		TestFalse(TEXT("효과 실패 후 시전 잔류 0"), Combat->IsCastingActiveSkill());

		// 4. Downed 중 시전 정리 (구독 해제·재시작 0)
		Fix1->TickWorld(0.05f, 8);
		BrokenSkill->CastSeconds = 0.3f;
		TestTrue(TEXT("Downed 시험 지연 시전 시작"), Combat->TryUseActiveSkillWithGeneration(FCombatTargetRef::Capture(Enemy2), CastGen, Immediate));
		FDamageEvent LethalDamage;
		Fix1->Pet->TakeDamage(99999.f, LethalDamage, nullptr, Enemy2);
		TestFalse(TEXT("Downed 후 생존 false"), Fix1->Pet->IsPetAlive());
		TestFalse(TEXT("Downed 후 시전 잔류 0"), Combat->IsCastingActiveSkill());
		TestFalse(TEXT("Downed 후 일반 공격 권한 0"), Combat->HasNormalAttackAuthority());
		Fix1->TickWorld(0.1f, 8);
		TestFalse(TEXT("Downed 이후 타이머 만료 시에도 시전 잔류 0"), Combat->IsCastingActiveSkill());

		// 5. 제거(RemovePet) 정리 검증
		Fix1->Manager->RemovePet(Fix1->Pet.Get());
		TestEqual(TEXT("제거 후 매니저 목록 0"), Fix1->Manager->GetPetCount(), 0);
		Fix1->Shutdown();
		return true;
	}));

	return true;
}

// ============================================================================
// T06d: Skill Replacement During Cast (Captured Effect Isolation)
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06T06dSkillReplacementDuringCastTest,
	"BornToEndure.PetAI.P06.T06d.SkillReplacementDuringCast", P06TestFlags)

bool FPetP06T06dSkillReplacementDuringCastTest::RunTest(const FString& Parameters)
{
	TSharedPtr<FP06IsolatedSkillFixture> Fixture = MakeShared<FP06IsolatedSkillFixture>();
	FString Error;
	if (!TestTrue(TEXT("T06d 격리 월드 준비"), Fixture->Initialize(Error)))
	{
		AddError(Error);
		return false;
	}

	APetCompanionCharacter* Pet = Fixture->Pet.Get();
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	ABaseEnemyCharacter* Enemy = Fixture->SpawnEnemy(Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f));
	UPetActiveSkillDataAsset* SkillA = Fixture->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06d_OverrideA"), 0.35f, 0.2f, 600.f);
	UPetActiveSkillDataAsset* SkillB = Fixture->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06d_OverrideB"), 0.f, 0.2f, 600.f);

	TSharedPtr<uint64> Seq = MakeShared<uint64>(1);
	TSharedPtr<TArray<FPetActiveSkillCastResult>> CastResults = MakeShared<TArray<FPetActiveSkillCastResult>>();
	Fixture->CastHandle = Combat->OnActiveSkillCastEnded.AddLambda([CastResults](const FPetActiveSkillCastResult& R)
	{
		CastResults->Add(R);
	});

	FPetCommand StopCmd;
	StopCmd.PetId = Pet->GetPetInstanceId();
	StopCmd.OrderSequence = (*Seq)++;
	StopCmd.Kind = EPetCommandKind::SetStop;
	StopCmd.bEnabled = true;
	Pet->ReceivePetCommand(StopCmd);

	// D02 완료 후 자율 AutoSkill 개입을 막아 수동 교체 검증만 격리
	FPetCommand AutoOff;
	AutoOff.PetId = Pet->GetPetInstanceId();
	AutoOff.OrderSequence = (*Seq)++;
	AutoOff.Kind = EPetCommandKind::SetAutoSkill;
	AutoOff.bEnabled = false;
	Pet->ReceivePetCommand(AutoOff);

	const double InitD = FPlatformTime::Seconds() + 0.25;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, SkillA, InitD]()
	{
		if (FPlatformTime::Seconds() < InitD)
		{
			Fixture->TickWorld(0.02f, 1);
			return false;
		}
		Fixture->Pet->GetCombatComponent()->SetActiveSkillOverride(SkillA, TEXT("T06d_A"));
		return true;
	}));
	const double D1 = FPlatformTime::Seconds() + 3.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, D1]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06d_OverrideA"), D1);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Enemy, SkillB, Seq]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		UPetCombatComponent* C = P->GetCombatComponent();
		if (!TestTrue(TEXT("OverrideA 로드"), Fixture->IsSkillReady(TEXT("P06_T06d_OverrideA"))))
		{
			return true;
		}

		// A 시전 시작
		FPetCommand CastA;
		CastA.PetId = P->GetPetInstanceId();
		CastA.OrderSequence = (*Seq)++;
		CastA.Kind = EPetCommandKind::EnemySkill;
		CastA.Enemy = FCombatTargetRef::Capture(Enemy);
		CastA.SkillId = TEXT("P06_T06d_OverrideA");
		TestEqual(TEXT("OverrideA 수동 시전 수락"), P->ReceivePetCommand(CastA).Outcome, EPetCommandOutcome::Accepted);
		Fixture->TickWorld(0.05f, 2);
		TestTrue(TEXT("OverrideA 시전 중 진입"), C->IsCastingActiveSkill());

		// A 시전 중 OverrideB로 교체
		C->SetActiveSkillOverride(SkillB, TEXT("T06d_B"));
		return true;
	}));

	const double D2 = FPlatformTime::Seconds() + 5.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, D2]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06d_OverrideB"), D2);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Enemy, Seq, CastResults]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		TestTrue(TEXT("OverrideB 로드 완료"), Fixture->IsSkillReady(TEXT("P06_T06d_OverrideB")));

		// A 시전 완료 대기 및 쿨다운 만료
		Fixture->TickWorld(0.05f, 12);
		TestEqual(TEXT("A 시전 완료 통지 1회"), CastResults->Num(), 1);
		if (CastResults->Num() == 1)
		{
			TestEqual(TEXT("완료된 스킬은 캡처된 OverrideA"), (*CastResults)[0].SkillId, FName(TEXT("P06_T06d_OverrideA")));
			TestEqual(TEXT("OverrideA 정상 완료"), (*CastResults)[0].EndReason, EPetActiveSkillCastEndReason::Completed);
		}

		Fixture->TickWorld(0.05f, 6);
		FPetCommand StaleA;
		StaleA.PetId = P->GetPetInstanceId();
		StaleA.OrderSequence = (*Seq)++;
		StaleA.Kind = EPetCommandKind::EnemySkill;
		StaleA.Enemy = FCombatTargetRef::Capture(Enemy);
		StaleA.SkillId = TEXT("P06_T06d_OverrideA");
		const FPetCommandResult StaleRes = P->ReceivePetCommand(StaleA);
		TestEqual(TEXT("교체 후 구 OverrideA 요청 거부"), StaleRes.Outcome, EPetCommandOutcome::Rejected);
		TestEqual(TEXT("구 OverrideA 거부 사유 SkillUnavailable"), StaleRes.Reason, EPetCommandReason::SkillUnavailable);

		FPetCommand ValidB;
		ValidB.PetId = P->GetPetInstanceId();
		ValidB.OrderSequence = (*Seq)++;
		ValidB.Kind = EPetCommandKind::EnemySkill;
		ValidB.Enemy = FCombatTargetRef::Capture(Enemy);
		ValidB.SkillId = TEXT("P06_T06d_OverrideB");
		TestEqual(TEXT("현재 유효 OverrideB 요청 수락"), P->ReceivePetCommand(ValidB).Outcome, EPetCommandOutcome::Accepted);

		Fixture->Shutdown();
		return true;
	}));

	return true;
}

// ============================================================================
// T06f: Self Skill D03 Retention & D08 Prior Attack Resume (Runtime + Policy Double)
// ============================================================================
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP06T06fSelfAndAttackResumeTest,
	"BornToEndure.PetAI.P06.T06f.SelfSkillAndAttackResume", P06TestFlags)

bool FPetP06T06fSelfAndAttackResumeTest::RunTest(const FString& Parameters)
{
	// 1. D08 직접 Attack 순번 정책 더블 (P07 런타임 대체)
	{
		const FGuid PetId = FGuid::NewGuid();
		FPetCommandState State;
		State.PetId = PetId;
		State.LifeGeneration = 1;

		FPetCommandContext Ctx;
		Ctx.NowSeconds = 10.0;
		Ctx.bOwnedInWorld = true;
		Ctx.bReady = true;
		Ctx.bAlive = true;
		Ctx.Incoming.bTargetSpecified = true;
		Ctx.Incoming.bTargetCurrent = true;
		Ctx.Incoming.bSupportedTarget = true;
		Ctx.Incoming.bSkillAvailable = true;

		FPetCommandEvent AttackEv;
		AttackEv.Signal = EPetCommandSignal::Submit;
		AttackEv.LifeGeneration = 1;
		AttackEv.Command.PetId = PetId;
		AttackEv.Command.OrderSequence = 1;
		AttackEv.Command.Kind = EPetCommandKind::Attack;
		FPetCommandDecision D1 = ReducePetCommand(State, AttackEv, Ctx);
		TestTrue(TEXT("직접 Attack 수락"), D1.NextState.Active.IsSet() && D1.NextState.Active->Command.OrderSequence == 1);

		FPetCommandEvent SkillEv;
		SkillEv.Signal = EPetCommandSignal::Submit;
		SkillEv.LifeGeneration = 1;
		SkillEv.Command.PetId = PetId;
		SkillEv.Command.OrderSequence = 2;
		SkillEv.Command.Kind = EPetCommandKind::EnemySkill;
		SkillEv.Command.SkillId = TEXT("P06_PolicyDoubleSkill");
		FPetCommandDecision D2 = ReducePetCommand(D1.NextState, SkillEv, Ctx);
		TestTrue(TEXT("Attack이 Resume으로 이동"), D2.NextState.Resume.IsSet() && D2.NextState.Resume->OrderSequence == 1);
		const bool bAttackTerminatedDuringSkill = D2.Results.ContainsByPredicate([](const FPetCommandResult& R)
		{
			return R.OrderSequence == 1;
		});
		TestFalse(TEXT("스킬 개입 시 기존 Attack 순번을 종결하지 않음"), bAttackTerminatedDuringSkill);

		FPetCommandEvent EndEv;
		EndEv.Signal = EPetCommandSignal::Success;
		EndEv.LifeGeneration = 1;
		EndEv.ActionGeneration = D2.NextState.Active->ActionGeneration;
		EndEv.Command = SkillEv.Command;
		Ctx.Resume.bTargetSpecified = true;
		Ctx.Resume.bTargetCurrent = true;
		Ctx.Resume.bSupportedTarget = true;
		Ctx.Resume.bTacticAllows = true;
		FPetCommandDecision D3Valid = ReducePetCommand(D2.NextState, EndEv, Ctx);
		TestTrue(TEXT("스킬 완료 후 유효 Attack(seq 1) 재개"),
			D3Valid.NextState.Active.IsSet() && D3Valid.NextState.Active->Command.OrderSequence == 1);

		EndEv.Signal = EPetCommandSignal::Failure;
		EndEv.Reason = EPetCommandReason::EffectFailed;
		Ctx.Resume.bTargetCurrent = false;
		FPetCommandDecision D3Lost = ReducePetCommand(D2.NextState, EndEv, Ctx);
		TestFalse(TEXT("대상 상실 시 Attack 재개 안 함"), D3Lost.NextState.Active.IsSet());
		const bool bAttackFailedTargetLost = D3Lost.Results.ContainsByPredicate([](const FPetCommandResult& R)
		{
			return R.OrderSequence == 1 && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
		});
		TestTrue(TEXT("대상 상실 시 기존 Attack TargetLost 1회 종결"), bAttackFailedTargetLost);
	}

	// 2. D03 Self 설정 유지 + D08 자율 공격 재개 (격리 월드)
	TSharedPtr<FP06IsolatedSkillFixture> Fixture = MakeShared<FP06IsolatedSkillFixture>();
	FString Error;
	if (!TestTrue(TEXT("T06f 격리 월드 준비"), Fixture->Initialize(Error)))
	{
		AddError(Error);
		return false;
	}

	APetCompanionCharacter* Pet = Fixture->Pet.Get();
	UPetCombatComponent* Combat = Pet->GetCombatComponent();
	ABaseEnemyCharacter* Enemy = Fixture->SpawnEnemy(Pet->GetActorLocation() + FVector(220.f, 0.f, 0.f));
	UPetActiveSkillDataAsset* SelfBuff = Fixture->MakeSkillCopy(P06SelfBuffPath, TEXT("P06_T06f_SelfBuff"), 0.f, 0.2f, 0.f);
	UPetActiveSkillDataAsset* EnemySkill = Fixture->MakeSkillCopy(P06PowerShotPath, TEXT("P06_T06f_Resume"), 0.25f, 0.5f, 600.f);
	TSharedPtr<uint64> Seq = MakeShared<uint64>(1);

	const double InitD = FPlatformTime::Seconds() + 0.25;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, SelfBuff, InitD]()
	{
		if (FPlatformTime::Seconds() < InitD)
		{
			Fixture->TickWorld(0.02f, 1);
			return false;
		}
		Fixture->Pet->GetCombatComponent()->SetActiveSkillOverride(SelfBuff, TEXT("T06f_SelfBuff"));
		return true;
	}));
	const double D1 = FPlatformTime::Seconds() + 3.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, D1]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06f_SelfBuff"), D1);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Enemy, EnemySkill, Seq]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		UPetCombatComponent* C = P->GetCombatComponent();
		if (!TestTrue(TEXT("SelfBuff 로드"), Fixture->IsSkillReady(TEXT("P06_T06f_SelfBuff"))))
		{
			return true;
		}

		// Free + Stop에서 Self 버프 완료 후 설정 보존(D03)
		FPetCommand FreeCmd;
		FreeCmd.PetId = P->GetPetInstanceId();
		FreeCmd.OrderSequence = (*Seq)++;
		FreeCmd.Kind = EPetCommandKind::SetTactic;
		FreeCmd.Tactic = EPetTactic::Free;
		P->ReceivePetCommand(FreeCmd);

		FPetCommand StopCmd;
		StopCmd.PetId = P->GetPetInstanceId();
		StopCmd.OrderSequence = (*Seq)++;
		StopCmd.Kind = EPetCommandKind::SetStop;
		StopCmd.bEnabled = true;
		P->ReceivePetCommand(StopCmd);

		FPetCommand BuffCmd;
		BuffCmd.PetId = P->GetPetInstanceId();
		BuffCmd.OrderSequence = (*Seq)++;
		BuffCmd.Kind = EPetCommandKind::SupportSkill;
		BuffCmd.Enemy = FCombatTargetRef::Capture(Enemy);
		BuffCmd.SkillId = TEXT("P06_T06f_SelfBuff");
		TestEqual(TEXT("Free+Stop에서 Self 버프 수락"), P->ReceivePetCommand(BuffCmd).Outcome, EPetCommandOutcome::Accepted);
		Fixture->TickWorld(0.05f, 6);

		TestEqual(TEXT("D03 Self 완료 후 Free 전술 유지"), P->GetCommandState().Tactic, EPetTactic::Free);
		TestTrue(TEXT("D03 Self 완료 후 Stop 유지"), P->GetCommandState().bStop);

		// D08 자율 공격 재개 검증 준비
		C->SetActiveSkillOverride(EnemySkill, TEXT("T06f_Resume"));
		return true;
	}));

	const double D2 = FPlatformTime::Seconds() + 5.0;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Fixture, D2]()
	{
		return WaitSkillStep(Fixture, TEXT("P06_T06f_Resume"), D2);
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Fixture, Enemy, Seq]()
	{
		APetCompanionCharacter* P = Fixture->Pet.Get();
		APetCompanionAIController* AI = Fixture->AI.Get();
		UPetCombatComponent* C = P->GetCombatComponent();
		if (!TestTrue(TEXT("Resume용 스킬 로드"), Fixture->IsSkillReady(TEXT("P06_T06f_Resume"))))
		{
			return true;
		}

		// Reset(Follow+!Stop) + AutoSkill Off → 일반 공격 진입
		FPetCommand ResetCmd;
		ResetCmd.PetId = P->GetPetInstanceId();
		ResetCmd.OrderSequence = (*Seq)++;
		ResetCmd.Kind = EPetCommandKind::Reset;
		P->ReceivePetCommand(ResetCmd);

		FPetCommand AutoOff;
		AutoOff.PetId = P->GetPetInstanceId();
		AutoOff.OrderSequence = (*Seq)++;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		P->ReceivePetCommand(AutoOff);

		Fixture->TickWorld(0.05f, 12);
		TestTrue(TEXT("수동 스킬 전 일반 공격 진입"), AI->GetActiveExecutionKey().Action == EPetAIAction::Attacking && C->HasNormalAttackAuthority());

		// 수동 스킬 발령 → 시전 중 일반 공격 권한 회수
		FPetCommand SkillCmd;
		SkillCmd.PetId = P->GetPetInstanceId();
		SkillCmd.OrderSequence = (*Seq)++;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(Enemy);
		SkillCmd.SkillId = TEXT("P06_T06f_Resume");
		TestEqual(TEXT("일반 공격 중 수동 스킬 수락"), P->ReceivePetCommand(SkillCmd).Outcome, EPetCommandOutcome::Accepted);
		Fixture->TickWorld(0.05f, 2);
		TestFalse(TEXT("시전 중 일반 공격 권한 회수"), C->HasNormalAttackAuthority());

		// 스킬 완료 후 동일 적 일반 공격 재개
		Fixture->TickWorld(0.05f, 12);
		TestTrue(TEXT("D08 스킬 완료 후 동일 적 일반 공격 재개"),
			AI->GetActiveExecutionKey().Action == EPetAIAction::Attacking
			&& C->HasNormalAttackAuthority()
			&& C->GetCurrentTarget() == Enemy);

		Fixture->Shutdown();
		return true;
	}));

	return true;
}

#endif
