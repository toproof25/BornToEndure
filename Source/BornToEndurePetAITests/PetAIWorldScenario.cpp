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
#include "Blueprint/UserWidget.h"
#include "BrainComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StateTreeAIComponent.h"
#include "Components/StateTreeAIComponentSchema.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Core/DefaultPlayerController.h"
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
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "EnhancedPlayerInput.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputKeyEventArgs.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "PetTestInteractionTarget.h"
#include "StateTree.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditorData.h"
#include "StateTreeState.h"
#include "StateTreeTransitionProbeTask.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "UI/LevelUpRewardWidget.h"
#include "UI/PlayerHUDWidget.h"
#include "TimerManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#if WITH_DEV_AUTOMATION_TESTS
void FPetP08InputTestAccess::EnablePetCommands(APetCompanionCharacter& Pet)
{
	Pet.bSupportsPetCommandsForTest = true;
}

void FPetP08InputTestAccess::SetPlayerHUDWidget(ADefaultPlayerController& PC, UPlayerHUDWidget* HUD)
{
	PC.PlayerHUDWidgetInstance = HUD;
}

void FPetP08InputTestAccess::SetStoreOpen(ADefaultPlayerController& PC, bool bOpen)
{
	PC.bStoreOpen = bOpen;
}

void FPetP08InputTestAccess::SetForceImGuiCapture(ADefaultPlayerController& PC, bool bCapture)
{
	PC.bForceImGuiKeyboardCaptureForTest = bCapture;
}

void FPetP08InputTestAccess::SetPetDetailVisible(UPlayerHUDWidget& HUD, bool bVisible)
{
	HUD.bIsPetDetailWidgetVisible = bVisible;
}

void FPetP08InputTestAccess::SetForceLevelUpOpen(UPlayerHUDWidget& HUD, bool bOpen)
{
	HUD.bForceLevelUpRewardOpenForTest = bOpen;
}

bool FPetP08InputTestAccess::VerifyPlayerCharacterBindings(const APlayerCharacter& PlayerCDO,
	const UInputMappingContext& MappingContext, FAutomationTestBase& Test)
{
	struct FExpectedBinding
	{
		FKey Key;
		const TCHAR* ActionName;
		const UInputAction* BoundAction;
	};
	const FExpectedBinding Expected[] = {
		{ EKeys::One, TEXT("IA_PetSelect1"), PlayerCDO.PetSelect1Action.Get() },
		{ EKeys::Two, TEXT("IA_PetSelect2"), PlayerCDO.PetSelect2Action.Get() },
		{ EKeys::Three, TEXT("IA_PetSelect3"), PlayerCDO.PetSelect3Action.Get() },
		{ EKeys::Four, TEXT("IA_PetSelect4"), PlayerCDO.PetSelect4Action.Get() },
		{ EKeys::Zero, TEXT("IA_PetSelectAll"), PlayerCDO.PetSelectAllAction.Get() },
		{ EKeys::Z, TEXT("IA_PetFollow"), PlayerCDO.PetFollowAction.Get() },
		{ EKeys::X, TEXT("IA_PetFree"), PlayerCDO.PetFreeAction.Get() },
		{ EKeys::C, TEXT("IA_PetGuard"), PlayerCDO.PetGuardAction.Get() },
		{ EKeys::V, TEXT("IA_PetStop"), PlayerCDO.PetStopAction.Get() },
		{ EKeys::B, TEXT("IA_PetAutoSkill"), PlayerCDO.PetAutoSkillAction.Get() },
		{ EKeys::T, TEXT("IA_PetSetFocus"), PlayerCDO.PetSetFocusAction.Get() },
		{ EKeys::Y, TEXT("IA_PetClearFocus"), PlayerCDO.PetClearFocusAction.Get() },
		{ EKeys::G, TEXT("IA_PetAttack"), PlayerCDO.PetAttackAction.Get() },
		{ EKeys::R, TEXT("IA_PetRecall"), PlayerCDO.PetRecallAction.Get() },
		{ EKeys::E, TEXT("IA_PetUseSkill"), PlayerCDO.PetUseSkillAction.Get() },
		{ EKeys::BackSpace, TEXT("IA_PetReset"), PlayerCDO.PetResetAction.Get() }
	};

	bool bPassed = true;
	for (const FExpectedBinding& Binding : Expected)
	{
		const FString ActionPath = FString::Printf(TEXT("/Game/EnhacedInput/InputAction/%s.%s"),
			Binding.ActionName, Binding.ActionName);
		const UInputAction* Action = LoadObject<UInputAction>(nullptr, *ActionPath);
		const FString Label = FString::Printf(TEXT("%s → %s"), *Binding.Key.ToString(), Binding.ActionName);
		if (!Test.TestNotNull(Label, Action))
		{
			bPassed = false;
			continue;
		}

		int32 ExactMappings = 0;
		int32 KeyMappings = 0;
		int32 ActionMappings = 0;
		for (const FEnhancedActionKeyMapping& Mapping : MappingContext.GetMappings())
		{
			KeyMappings += Mapping.Key == Binding.Key;
			ActionMappings += Mapping.Action == Action;
			ExactMappings += Mapping.Key == Binding.Key && Mapping.Action == Action;
		}
		bPassed &= Test.TestTrue(Label + TEXT(" CDO"), Binding.BoundAction == Action);
		bPassed &= Test.TestTrue(Label + TEXT(" Digital"), Action->ValueType == EInputActionValueType::Boolean);
		bPassed &= Test.TestEqual(Label + TEXT(" 정확한 매핑"), ExactMappings, 1);
		bPassed &= Test.TestEqual(Label + TEXT(" 키 충돌 없음"), KeyMappings, 1);
		bPassed &= Test.TestEqual(Label + TEXT(" 액션 중복 없음"), ActionMappings, 1);
	}
	return bPassed;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS
struct FPetAIEnemyTestAccess
{
	static void SetTestHitEffectIds(
		ABaseEnemyCharacter& Enemy, const FPrimaryAssetId& SoundId, const FPrimaryAssetId& NiagaraId)
	{
		Enemy.HitEnemySoundId = SoundId;
		Enemy.HitEnemyNiagaraId = NiagaraId;
	}

	static void DisableAttacks(ABaseEnemyCharacter& Enemy)
	{
		Enemy.AttackRangeCollision->SetGenerateOverlapEvents(false);
		Enemy.GetWorldTimerManager().ClearTimer(Enemy.AttackTimerHandle);
		Enemy.bCanAttack = false;
	}

	static float GetHealth(const ABaseEnemyCharacter& Enemy)
	{
		return Enemy.CurrentHealth;
	}
};
#endif

namespace
{
	enum class EScenarioState : uint8
	{
		Waiting,
		Active,
		Passed,
		Failed,
		TimedOut,
		Aborted,
		Skipped,
		Unknown,
		Count
	};

	EScenarioState ClassifyScenarioStage(EPetAIScenarioStage Stage)
	{
		switch (Stage)
		{
		case EPetAIScenarioStage::Waiting:
			return EScenarioState::Waiting;
		case EPetAIScenarioStage::Passed:
			return EScenarioState::Passed;
		case EPetAIScenarioStage::Failed:
			return EScenarioState::Failed;
		case EPetAIScenarioStage::TimedOut:
			return EScenarioState::TimedOut;
		case EPetAIScenarioStage::Aborted:
			return EScenarioState::Aborted;
		case EPetAIScenarioStage::Skipped:
			return EScenarioState::Skipped;
		case EPetAIScenarioStage::PreparingPilot:
		case EPetAIScenarioStage::PreparingZeroHP:
		case EPetAIScenarioStage::ObserveIdle:
		case EPetAIScenarioStage::VerifyReturn:
		case EPetAIScenarioStage::VerifyBoundary:
		case EPetAIScenarioStage::VerifyTerrain:
		case EPetAIScenarioStage::VerifyRoam:
		case EPetAIScenarioStage::VerifyTargetRetention:
		case EPetAIScenarioStage::VerifyGuardCombat:
		case EPetAIScenarioStage::VerifyFreeRoamCombat:
		case EPetAIScenarioStage::VerifyCastProtection:
		case EPetAIScenarioStage::VerifyStopSkillTactics:
		case EPetAIScenarioStage::VerifySkillApproachInvalidation:
		case EPetAIScenarioStage::VerifyDirectAttackTactics:
		case EPetAIScenarioStage::VerifyGuardDirectAttackBatch:
		case EPetAIScenarioStage::VerifyRecallReplacementAndSkill:
		case EPetAIScenarioStage::VerifyAttackDuringAutoReturn:
		case EPetAIScenarioStage::VerifyDirectInteractionPriority:
		case EPetAIScenarioStage::VerifyInteractionCancellation:
		case EPetAIScenarioStage::VerifySkillGuardInteractCrossover:
		case EPetAIScenarioStage::VerifyInputSelectionAndSkill:
		case EPetAIScenarioStage::VerifyGuardMarkerLifetime:
		case EPetAIScenarioStage::VerifyInputIsolationAndHUD:
		case EPetAIScenarioStage::VerifyFixtureReuseAndCleanupLatch:
		case EPetAIScenarioStage::VerifyBatchAbortCleanup:
		case EPetAIScenarioStage::VerifyFocusAttackIndependence:
		case EPetAIScenarioStage::VerifyEnhancedInputRoute:
		case EPetAIScenarioStage::VerifyFourPetIntegration:
		case EPetAIScenarioStage::VerifyDowned:
		case EPetAIScenarioStage::Cleanup:
			return EScenarioState::Active;
		default:
			return EScenarioState::Unknown;
		}
	}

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
	const FName DirectAttackTacticsScenarioId(TEXT("T07a_DirectAttackTactics"));
	const FName GuardDirectAttackBatchScenarioId(TEXT("T07b_GuardDirectAttackBatch"));
	const FName RecallReplacementAndSkillScenarioId(TEXT("T07d_RecallReplacementAndSkill"));
	const FName AttackDuringAutoReturnScenarioId(TEXT("T07e_AttackDuringAutoReturn"));
	const FName DirectInteractionPriorityScenarioId(TEXT("T07g_DirectInteractionPriority"));
	const FName InteractionCancellationScenarioId(TEXT("T07h_InteractionCancellation"));
	const FName SkillGuardInteractCrossoverScenarioId(TEXT("T07i_SkillGuardInteractCrossover"));
	const FName InputSelectionAndSkillScenarioId(TEXT("T08a_SelectionAndSkillKeys"));
	const FName GuardMarkerLifetimeScenarioId(TEXT("T08b_GuardMarkerLifecycle"));
	const FName InputIsolationAndHUDScenarioId(TEXT("T08c_InputIsolationAndHUD"));
	const FName FixtureReuseAndCleanupLatchScenarioId(TEXT("T08d_FixtureReuseAndCleanupLatch"));
	const FName BatchAbortCleanupScenarioId(TEXT("T08f_BatchAbortCleanup"));
	const FName FocusAttackIndependenceScenarioId(TEXT("T08g_FocusAttackIndependence"));
	const FName EnhancedInputRouteScenarioId(TEXT("T08c_EnhancedInputRoute"));
	const FName FourPetIntegrationScenarioId(TEXT("T09b_FourPetStateTreeIntegration"));
	const TCHAR* P06PIESkillPowerShotPath = TEXT("/Game/Data/Pets/ActiveSkills/Test/DA_Skill_TestPowerShot.DA_Skill_TestPowerShot");
	const TCHAR* FunctionalTestLevelPackagePath = TEXT("/Game/Tests/PetAI/L_PetCommands");
	const TCHAR* NativeScenarioTestPrefix = TEXT("Project.Functional Tests.Tests.PetAI.L_PetCommands.");

	const TCHAR* FixtureIslandALabel = TEXT("PetAI_P04Fixture_IslandA");
	const TCHAR* FixtureIslandBLabel = TEXT("PetAI_P04Fixture_IslandB");
	const TCHAR* FixtureNarrowLedgeLabel = TEXT("PetAI_P04Fixture_NarrowLedge");
	const TCHAR* FixtureP07InteractionTargetLabel = TEXT("PetAI_P07Fixture_InteractionTarget");

	bool IsP08InputControllerScenario(FName InScenarioId)
	{
		return InScenarioId == InputSelectionAndSkillScenarioId
			|| InScenarioId == GuardMarkerLifetimeScenarioId
			|| InScenarioId == InputIsolationAndHUDScenarioId
			|| InScenarioId == FocusAttackIndependenceScenarioId
			|| InScenarioId == EnhancedInputRouteScenarioId
			|| InScenarioId == FourPetIntegrationScenarioId;
	}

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
			|| InScenarioId == SkillApproachInvalidationScenarioId
			|| InScenarioId == DirectAttackTacticsScenarioId
			|| InScenarioId == GuardDirectAttackBatchScenarioId
			|| InScenarioId == RecallReplacementAndSkillScenarioId
			|| InScenarioId == AttackDuringAutoReturnScenarioId
			|| InScenarioId == DirectInteractionPriorityScenarioId
			|| InScenarioId == InteractionCancellationScenarioId
			|| InScenarioId == SkillGuardInteractCrossoverScenarioId
			|| InScenarioId == InputSelectionAndSkillScenarioId
			|| InScenarioId == GuardMarkerLifetimeScenarioId
			|| InScenarioId == InputIsolationAndHUDScenarioId
			|| InScenarioId == FixtureReuseAndCleanupLatchScenarioId
			|| InScenarioId == BatchAbortCleanupScenarioId
			|| InScenarioId == FocusAttackIndependenceScenarioId
			|| InScenarioId == EnhancedInputRouteScenarioId
			|| InScenarioId == FourPetIntegrationScenarioId;
	}

	void ExpectAutomationWarningOnce(const TCHAR* ExpectedSubstring)
	{
		if (!GIsAutomationTesting || !ExpectedSubstring || !*ExpectedSubstring)
		{
			return;
		}
		if (FAutomationTestBase* ActiveTest = FAutomationTestFramework::Get().GetCurrentTest())
		{
			ActiveTest->AddExpectedMessagePlain(
				ExpectedSubstring, ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		}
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

	ABaseEnemyCharacter* SpawnPIECombatEnemy(UWorld* InWorld, const FVector& Location,
		TArray<TWeakObjectPtr<AActor>>& OutTracked, float Health = 5000.f)
	{
		if (!IsValid(InWorld))
		{
			return nullptr;
		}

		// BeginPlay 사전 로드 전에 테스트용 피격 FX ID를 주입하기 위해 지연 스폰 사용
		const FTransform SpawnTransform(FRotator::ZeroRotator, Location);
		ABaseEnemyCharacter* Enemy = InWorld->SpawnActorDeferred<ABaseEnemyCharacter>(
			ABaseEnemyCharacter::StaticClass(), SpawnTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!IsValid(Enemy))
		{
			return nullptr;
		}
#if WITH_DEV_AUTOMATION_TESTS
		FPetAIEnemyTestAccess::SetTestHitEffectIds(
			*Enemy,
			FPrimaryAssetId(FPrimaryAssetType(TEXT("SoundDataAsset")), TEXT("DA_TestEnemyHitSound")),
			FPrimaryAssetId(FPrimaryAssetType(TEXT("NiagaraDataAsset")), TEXT("DA_TestEnemyHitNiagara")));
#endif
		Enemy->FinishSpawning(SpawnTransform);
		if (!IsValid(Enemy))
		{
			return nullptr;
		}
		if (UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent())
		{
			Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
			Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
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

	int32 GetRequiredPetCountForScenario(FName InScenarioId)
	{
		if (InScenarioId == ReturnScenarioId || InScenarioId == BoundaryScenarioId || InScenarioId == InputSelectionAndSkillScenarioId
			|| InScenarioId == EnhancedInputRouteScenarioId || InScenarioId == FourPetIntegrationScenarioId)
		{
			return 4;
		}
		if (InScenarioId == InteractionCancellationScenarioId
			|| InScenarioId == GuardMarkerLifetimeScenarioId
			|| InScenarioId == FocusAttackIndependenceScenarioId)
		{
			return 2;
		}
		return 1;
	}

	const FName IdleDownedScenarioId(TEXT("T03b_IdleDowned"));

	// 월드 참조를 소유하지 않으며 새 PIE에는 이전 월드의 정리 실패를 전달하지 않음
	TSet<TWeakObjectPtr<UWorld>> UnsafeScenarioWorlds;
	TSet<TWeakObjectPtr<UWorld>> RunningScenarioWorlds;

	bool ValidateScenarioWorld(UWorld* World, FString& OutError)
	{
		if (!IsValid(World) || World->bIsTearingDown || World->WorldType != EWorldType::PIE)
		{
			OutError = TEXT("유효한 PIE 월드가 필요함");
			return false;
		}
		const FString PackageName = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
		if (PackageName != FunctionalTestLevelPackagePath)
		{
			OutError = TEXT("L_PetCommands의 유효한 PIE 월드가 필요함");
			return false;
		}

		int32 PlayWorldCount = 0;
		const FWorldContext* ExpectedContext = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game))
			{
				++PlayWorldCount;
				if (Context.World() == World)
				{
					ExpectedContext = &Context;
				}
			}
		}
		if (PlayWorldCount != 1 || !ExpectedContext || ExpectedContext->PIEInstance == INDEX_NONE
			|| World->GetNetMode() != NM_Standalone || !GEditor
			|| GEditor->PlayWorld != World || GEditor->IsSimulateInEditorInProgress())
		{
			OutError = TEXT("단일 Standalone PIE 인스턴스가 필요함");
			return false;
		}

		if (UnsafeScenarioWorlds.Contains(World) || RunningScenarioWorlds.Contains(World))
		{
			OutError = UnsafeScenarioWorlds.Contains(World)
				? TEXT("이 PIE의 이전 정리가 실패함. PIE 종료 및 재시작 필요")
				: TEXT("이 PIE에 실행 중인 Pet 시나리오가 있음");
			return false;
		}
		return true;
	}

	bool MatchesScenarioLabel(const APetCommandsFunctionalTest& Actor)
	{
		static const TMap<FString, FName> LegacyLabels = {
			{ TEXT("T03b"), IdleDownedScenarioId },
			{ TEXT("T04_Return"), ReturnScenarioId },
			{ TEXT("T04_Boundary"), BoundaryScenarioId },
			{ TEXT("T04_Terrain"), TerrainScenarioId },
			{ TEXT("T04_Roam"), RoamScenarioId },
			{ TEXT("T05b_GuardCombat"), GuardCombatScenarioId },
			{ TEXT("T05e_FreeRoam"), FreeRoamCombatScenarioId }
		};
		FString Label = Actor.GetActorLabel();
		if (!Label.RemoveFromStart(TEXT("FT_PetCommands_"), ESearchCase::CaseSensitive))
		{
			return false;
		}
		const FName* ScenarioId = LegacyLabels.Find(Label);
		return (ScenarioId ? *ScenarioId : FName(*Label)) == Actor.ScenarioId;
	}

	const APetCommandsFunctionalTest* FindScenarioActor(UWorld& World, FName ScenarioId, FString& OutError)
	{
		const APetCommandsFunctionalTest* Match = nullptr;
		for (TActorIterator<APetCommandsFunctionalTest> It(&World); It; ++It)
		{
			if (It->ScenarioId != ScenarioId || It->GetLevel() != World.PersistentLevel)
			{
				continue;
			}
			if (Match)
			{
				OutError = FString::Printf(TEXT("ScenarioId가 중복된 배치 액터: %s"), *ScenarioId.ToString());
				return nullptr;
			}
			Match = *It;
		}
		if (!Match || !Match->IsEnabled())
		{
			OutError = FString::Printf(TEXT("유효한 배치 액터 없음: %s"), *ScenarioId.ToString());
			return nullptr;
		}
		if (!MatchesScenarioLabel(*Match))
		{
			OutError = FString::Printf(TEXT("배치 액터 라벨과 ScenarioId 불일치: %s / %s"),
				*Match->GetActorLabel(), *ScenarioId.ToString());
			return nullptr;
		}
		return Match;
	}

	AActor* FindUniqueFixtureActor(UWorld& World, const TCHAR* ExpectedLabel)
	{
		AActor* Match = nullptr;
		for (TActorIterator<AActor> It(&World); It; ++It)
		{
			AActor* Actor = *It;
			if (Actor->GetActorLabel().Equals(ExpectedLabel, ESearchCase::IgnoreCase)
				|| Actor->GetName().Equals(ExpectedLabel, ESearchCase::IgnoreCase))
			{
				if (Match)
				{
					return nullptr;
				}
				Match = Actor;
			}
		}
		return Match;
	}

	enum class EScenarioPreparation : uint8 { Ready, Waiting, Rejected };

	EScenarioPreparation CheckScenarioPreparation(UWorld* World, FName ScenarioId,
		const APetCommandsFunctionalTest* ExpectedActor, FString& OutReason)
	{
		// 엔진이 선택한 월드와 PersistentLevel의 유일한 시나리오 액터 확인
		if (!ValidateScenarioWorld(World, OutReason))
		{
			return EScenarioPreparation::Rejected;
		}
		const APetCommandsFunctionalTest* Actor = FindScenarioActor(*World, ScenarioId, OutReason);
		if (!Actor)
		{
			return EScenarioPreparation::Rejected;
		}
		if (ExpectedActor && Actor != ExpectedActor)
		{
			OutReason = TEXT("엔진이 선택한 액터와 배치 시나리오 액터가 다름");
			return EScenarioPreparation::Rejected;
		}
		if (ScenarioId != IdleDownedScenarioId && !IsPIENavScenario(ScenarioId))
		{
			OutReason = FString::Printf(TEXT("알 수 없는 ScenarioId: %s"), *ScenarioId.ToString());
			return EScenarioPreparation::Rejected;
		}
		if (Actor->PilotPetDataAsset.ToSoftObjectPath() != FSoftObjectPath(PilotDataAssetPath))
		{
			OutReason = TEXT("배치 액터의 Pilot DA가 지정된 L_PetCommands 픽스처와 다름");
			return EScenarioPreparation::Rejected;
		}

		// 게임 월드 초기화 및 시나리오가 사용하는 Nav 준비 상태 확인
		const UGameInstance* GameInstance = World->GetGameInstance();
		const APlayerController* Controller = World->GetFirstPlayerController();
		if (!World->HasBegunPlay() || !World->AreActorsInitialized()
			|| !GameInstance || !GameInstance->GetSubsystem<UItemPoolSubsystem>()
			|| !Controller || !Controller->GetPawnOrSpectator())
		{
			OutReason = TEXT("BeginPlay, GameInstance, ItemPoolSubsystem 또는 플레이어 Pawn 준비 대기");
			return EScenarioPreparation::Waiting;
		}
		if (IsPIENavScenario(ScenarioId))
		{
			UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
			if (!Navigation || !Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)
				|| UNavigationSystemV1::IsNavigationBeingBuilt(World))
			{
				OutReason = TEXT("NavData 또는 Navigation 빌드 준비 대기");
				return EScenarioPreparation::Waiting;
			}
		}

		OutReason.Reset();
		return EScenarioPreparation::Ready;
	}

	void LogScenarioAttempt(const TCHAR* Phase, const TCHAR* Route, const APetCommandsFunctionalTest* Actor,
		const UWorld* World, FName ScenarioId, FGuid ExecutionId, const FString& Detail)
	{
		const FWorldContext* Context = GEngine && World ? GEngine->GetWorldContextFromWorld(World) : nullptr;
		const FString NativeTestId = GIsAutomationTesting
			? FAutomationTestFramework::Get().GetCurrentTestFullPath() : FString();
		UE_LOG(LogTemp, Display,
			TEXT("[PetAIQ01] Phase=%s Route=%s TestId=\"%s\" ExecutionId=%s ScenarioId=%s Actor=%s Label=%s Package=%s World=%s WorldType=%d PIEInstance=%d %s"),
			Phase, Route, *NativeTestId, *ExecutionId.ToString(), *ScenarioId.ToString(), *GetPathNameSafe(Actor),
			Actor ? *Actor->GetActorLabel() : TEXT("None"),
			World ? *UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) : TEXT("None"),
			*GetPathNameSafe(World), World ? static_cast<int32>(World->WorldType) : INDEX_NONE,
			Context ? Context->PIEInstance : INDEX_NONE, *Detail);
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

void FPetAIWorldScenarioRunner::BeginAttempt(FName InScenarioId, float InTimeoutSeconds)
{
	check(!bRunning && !World.IsValid());
	ExecutionId = FGuid::NewGuid();
	ScenarioId = InScenarioId;
	TimeoutSeconds = InTimeoutSeconds;
	Stage = EPetAIScenarioStage::Waiting;
	bLastCleanupSucceeded = true;
	ElapsedSeconds = 0.f;
	Summary.Reset();
	LiveDetail.Reset();
}

bool FPetAIWorldScenarioRunner::StartScenario(UWorld* InWorld, UPetBaseDataAsset* InPilotData,
	const FVector& InAnchorLocation, FString& OutError)
{
	// 실제 PIE 준비를 재검증하고 대체 월드나 Pilot 데이터를 만들지 않음
	if (bRunning || !ExecutionId.IsValid())
	{
		OutError = TEXT("새 실행이 없거나 이미 실행 중인 시나리오가 있음");
		return false;
	}
	if (CheckScenarioPreparation(InWorld, ScenarioId, nullptr, OutError) != EScenarioPreparation::Ready)
	{
		return false;
	}
	UPetBaseDataAsset* ResolvedPilot = InPilotData;
	if (!IsValid(ResolvedPilot) || !ResolvedPilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("배치 액터의 유효한 StateTree Pilot DA 로드 실패");
		return false;
	}

	UClass* PetClass = LoadClass<APetCompanionCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_PetCompanionCharacter2.BP_PetCompanionCharacter2_C"));
	if (!PetClass)
	{
		OutError = TEXT("BP_PetCompanionCharacter2 클래스 로드 실패");
		return false;
	}

	// Terrain의 실제 픽스처와 투영을 스폰 전에 확인하고 기존 경로 단언은 러너에서 유지
	if (ScenarioId == TerrainScenarioId)
	{
		const AActor* IslandA = FindUniqueFixtureActor(*InWorld, FixtureIslandALabel);
		const AActor* IslandB = FindUniqueFixtureActor(*InWorld, FixtureIslandBLabel);
		const AActor* NarrowLedge = FindUniqueFixtureActor(*InWorld, FixtureNarrowLedgeLabel);
		if (!IslandA || !IslandB || !NarrowLedge)
		{
			OutError = FString::Printf(TEXT("Terrain 필수 픽스처 누락 또는 중복 A=%d B=%d Ledge=%d (%s, %s, %s)"),
				IslandA != nullptr, IslandB != nullptr, NarrowLedge != nullptr, FixtureIslandALabel, FixtureIslandBLabel, FixtureNarrowLedgeLabel);
			return false;
		}
		const FVector SpawnOffset(0., 0., 120.);
		FixtureIslandALocation = IslandA->GetActorLocation() + SpawnOffset;
		FixtureIslandBLocation = IslandB->GetActorLocation() + SpawnOffset;
		FixtureNarrowLedgeLocation = NarrowLedge->GetActorLocation() + SpawnOffset;
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(InWorld);
		FNavLocation Projected;
		const FVector Extent(150., 150., 200.);
		if (!Navigation->ProjectPointToNavigation(FixtureIslandALocation, Projected, Extent)
			|| !Navigation->ProjectPointToNavigation(FixtureIslandBLocation, Projected, Extent)
			|| !Navigation->ProjectPointToNavigation(FixtureNarrowLedgeLocation, Projected, Extent))
		{
			OutError = TEXT("Terrain 필수 픽스처의 Nav 투영 실패");
			return false;
		}
	}

	UItemPoolSubsystem* Items = InWorld->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>();
	if (!Items->GetWeaponItemDataRowByID(ResolvedPilot->StartWeaponID))
	{
		OutError = FString::Printf(TEXT("PIE 시작 무기 행 누락: %s"), *ResolvedPilot->StartWeaponID.ToString());
		return false;
	}

	// 소유 범위 등록 후 OwnerPawn과 PetManager 생성
	for (auto It = UnsafeScenarioWorlds.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	RunningScenarioWorlds.Add(InWorld);
	World = InWorld;
	PilotData.Reset(ResolvedPilot);
	ScenarioStep = 0;
	StepObservedAt = 0.f;
	BaselineRevisions.Reset();
	bObservedInFlightInsideArrival = false;
	LiveDetail = TEXT("시작 무기 및 Pilot Pet 준비 중");
	Stage = EPetAIScenarioStage::PreparingPilot;

	const FVector SpawnAnchor = ScenarioId == TerrainScenarioId ? FixtureIslandALocation : InAnchorLocation;
	FActorSpawnParameters OwnerParams;
	OwnerParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APawn* SpawnedOwner = nullptr;
	UPetManagerComponent* SpawnedManager = nullptr;
	if (IsP08InputControllerScenario(ScenarioId))
	{
		UClass* PlayerClass = LoadClass<APlayerCharacter>(nullptr,
			TEXT("/Game/Bluepinrts/BP_PlayerCharacter.BP_PlayerCharacter_C"));
		APlayerCharacter* SpawnedPlayer = PlayerClass
			? InWorld->SpawnActor<APlayerCharacter>(PlayerClass, SpawnAnchor, FRotator::ZeroRotator, OwnerParams)
			: InWorld->SpawnActor<APlayerCharacter>(APlayerCharacter::StaticClass(), SpawnAnchor, FRotator::ZeroRotator, OwnerParams);
		if ((ScenarioId == EnhancedInputRouteScenarioId && !PlayerClass)
			|| !IsValid(SpawnedPlayer) || !IsValid(SpawnedPlayer->GetPetManagerComp()))
		{
			Cleanup();
			OutError = TEXT("P08 시험용 PlayerCharacter 스폰 실패");
			return false;
		}
		ADefaultPlayerController* TestPC = InWorld->SpawnActor<ADefaultPlayerController>(
			ADefaultPlayerController::StaticClass(), SpawnAnchor, FRotator::ZeroRotator, OwnerParams);
		if (!IsValid(TestPC))
		{
			SpawnedPlayer->Destroy();
			Cleanup();
			OutError = TEXT("P08 시험용 DefaultPlayerController 스폰 실패");
			return false;
		}
		TestPC->Possess(SpawnedPlayer);
		P08TestController = TestPC;
		SpawnedTestActors.Add(TestPC);
		SpawnedOwner = SpawnedPlayer;
		SpawnedManager = SpawnedPlayer->GetPetManagerComp();
		SpawnedManager->DefaultPetClass = PetClass;
	}
	else
	{
		SpawnedOwner = InWorld->SpawnActor<APawn>(APawn::StaticClass(), SpawnAnchor, FRotator::ZeroRotator, OwnerParams);
		if (!IsValid(SpawnedOwner))
		{
			Cleanup();
			OutError = TEXT("시험용 OwnerPawn 스폰 실패");
			return false;
		}

		if (IsPIENavScenario(ScenarioId) && !SpawnedOwner->GetRootComponent())
		{
			USceneComponent* AnchorRoot = NewObject<USceneComponent>(SpawnedOwner);
			SpawnedOwner->AddInstanceComponent(AnchorRoot);
			SpawnedOwner->SetRootComponent(AnchorRoot);
			AnchorRoot->RegisterComponent();
			SpawnedOwner->SetActorLocation(SpawnAnchor);
		}

		SpawnedManager = NewObject<UPetManagerComponent>(SpawnedOwner);
		SpawnedOwner->AddInstanceComponent(SpawnedManager);
		SpawnedManager->RegisterComponent();
		SpawnedManager->DefaultPetClass = PetClass;
	}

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
		*ScenarioId.ToString(), *ExecutionId.ToString(), *InWorld->GetOutermost()->GetName(),
		InWorld->WorldType == EWorldType::PIE, *SpawnRequestId.ToString());
	return true;
}

bool FPetAIWorldScenarioRunner::RequestPetSpawn(UPetManagerComponent& ActiveManager, UPetBaseDataAsset& Data)
{
	// 콜백에 러너 주소를 남기지 않고 현재 요청의 완료 데이터만 전달
	PendingSpawn = MakeShared<FSpawnCompletion>();
	PendingSpawn->ExecutionId = ExecutionId;
	PendingSpawn->World = World;
	SpawnRequestId = ActiveManager.RequestSpawnAndAddPet(TEXT("Pet_01"), &Data,
		[WeakCompletion = TWeakPtr<FSpawnCompletion>(PendingSpawn)](FGuid RequestId, APetCompanionCharacter* Pet)
		{
			if (const TSharedPtr<FSpawnCompletion> Completion = WeakCompletion.Pin();
				Completion && Completion->World.IsValid() && (!Pet || Pet->GetWorld() == Completion->World.Get()))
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
}

void FPetAIWorldScenarioRunner::InjectCleanupFailureForTest()
{
	bLastCleanupSucceeded = false;
	if (World.IsValid())
	{
		UnsafeScenarioWorlds.Add(World);
	}
}

bool FPetAIWorldScenarioRunner::IsWorldCleanupFailed(const UWorld* InWorld)
{
	return IsValid(InWorld) && UnsafeScenarioWorlds.Contains(InWorld);
}

void FPetAIWorldScenarioRunner::ClearUnsafeWorldForTest(const UWorld* InWorld)
{
	for (auto It = UnsafeScenarioWorlds.CreateIterator(); It; ++It)
	{
		if (!It->IsValid() || It->Get() == InWorld)
		{
			It.RemoveCurrent();
		}
	}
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
	const EScenarioState State = ClassifyScenarioStage(TerminalStage);
	Result.bTimedOut = State == EScenarioState::TimedOut;
	Result.bSkipped = State == EScenarioState::Skipped;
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

	UWorld* ActiveWorld = World.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || ActiveWorld->bIsTearingDown || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("실행 중 월드 또는 Manager가 무효화됨"));
	}

	// 현재 실행의 비동기 스폰 결과 접수
	if (Stage == EPetAIScenarioStage::PreparingPilot || Stage == EPetAIScenarioStage::PreparingZeroHP)
	{
		if (!PendingSpawn || PendingSpawn->ExecutionId != ExecutionId || PendingSpawn->World != World
			|| PendingSpawn->RequestId != SpawnRequestId)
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

		if (ActiveManager->GetPetCount() < GetRequiredPetCountForScenario(ScenarioId))
		{
			if (!AlivePet.IsValid())
			{
				AlivePet = SpawnedPet;
			}
			else if (!SecondaryPet.IsValid())
			{
				SecondaryPet = SpawnedPet;
			}
			if (!RequestPetSpawn(*ActiveManager, *PilotData.Get()))
			{
				return FailAndCleanup(TEXT("다중 슬롯 시험의 추가 Pet 스폰 요청 거부"));
			}
			return {};
		}

		if (!AlivePet.IsValid())
		{
			AlivePet = SpawnedPet;
		}
		else if (!SecondaryPet.IsValid() && SpawnedPet != AlivePet.Get())
		{
			SecondaryPet = SpawnedPet;
		}
		InitialAliveLocation = AlivePet->GetActorLocation();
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
		else if (ScenarioId == DirectAttackTacticsScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyDirectAttackTactics;
		}
		else if (ScenarioId == GuardDirectAttackBatchScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyGuardDirectAttackBatch;
		}
		else if (ScenarioId == RecallReplacementAndSkillScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyRecallReplacementAndSkill;
		}
		else if (ScenarioId == AttackDuringAutoReturnScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyAttackDuringAutoReturn;
		}
		else if (ScenarioId == DirectInteractionPriorityScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyDirectInteractionPriority;
		}
		else if (ScenarioId == InteractionCancellationScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyInteractionCancellation;
		}
		else if (ScenarioId == SkillGuardInteractCrossoverScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifySkillGuardInteractCrossover;
		}
		else if (ScenarioId == InputSelectionAndSkillScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyInputSelectionAndSkill;
		}
		else if (ScenarioId == GuardMarkerLifetimeScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyGuardMarkerLifetime;
		}
		else if (ScenarioId == InputIsolationAndHUDScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyInputIsolationAndHUD;
		}
		else if (ScenarioId == FixtureReuseAndCleanupLatchScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyFixtureReuseAndCleanupLatch;
		}
		else if (ScenarioId == BatchAbortCleanupScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyBatchAbortCleanup;
		}
		else if (ScenarioId == FocusAttackIndependenceScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyFocusAttackIndependence;
		}
		else if (ScenarioId == EnhancedInputRouteScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyEnhancedInputRoute;
		}
		else if (ScenarioId == FourPetIntegrationScenarioId)
		{
			Stage = EPetAIScenarioStage::VerifyFourPetIntegration;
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
	if (Stage == EPetAIScenarioStage::VerifyDirectAttackTactics)
	{
		return TickDirectAttackTacticsScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyGuardDirectAttackBatch)
	{
		return TickGuardDirectAttackBatchScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyRecallReplacementAndSkill)
	{
		return TickRecallReplacementAndSkillScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyAttackDuringAutoReturn)
	{
		return TickAttackDuringAutoReturnScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyDirectInteractionPriority)
	{
		return TickDirectInteractionPriorityScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyInteractionCancellation)
	{
		return TickInteractionCancellationScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifySkillGuardInteractCrossover)
	{
		return TickSkillGuardInteractCrossoverScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyEnhancedInputRoute)
	{
		return TickEnhancedInputRouteScenario(*ActiveManager);
	}
	if (Stage == EPetAIScenarioStage::VerifyFourPetIntegration)
	{
		return TickFourPetIntegrationScenario(*ActiveManager);
	}
	if (Stage == EPetAIScenarioStage::VerifyInputSelectionAndSkill)
	{
		return TickInputSelectionAndSkillScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyGuardMarkerLifetime)
	{
		return TickGuardMarkerLifetimeScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyInputIsolationAndHUD)
	{
		return TickInputIsolationAndHUDScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyFixtureReuseAndCleanupLatch)
	{
		return TickFixtureReuseAndCleanupLatchScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyBatchAbortCleanup)
	{
		return TickBatchAbortCleanupScenario(*Pet, *AI);
	}
	if (Stage == EPetAIScenarioStage::VerifyFocusAttackIndependence)
	{
		return TickFocusAttackIndependenceScenario(*Pet, *AI);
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
		StationaryObservedAt = ElapsedSeconds;
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 5)
	{
		if (ElapsedSeconds - StationaryObservedAt < 1.25f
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
		StationaryStartLocation = Pet.GetActorLocation();
		StationaryObservedAt = ElapsedSeconds;
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck == 7)
	{
		if (ElapsedSeconds - StationaryObservedAt < 0.5f)
		{
			return {};
		}
		if (State.Tactic != EPetTactic::Free || !State.bStop || RecallResults.Num() != 2
			|| AI.GetActiveExecutionKey().Action != EPetAIAction::Idle
			|| FVector::DistSquared(Pet.GetActorLocation(), StationaryStartLocation) > FMath::Square(5.))
		{
			return FailAndCleanup(TEXT("Free+Stop 대기 또는 Recall 결과 고유성 확인 실패"));
		}

		// 다른 슬롯이 이 시나리오의 적에게 피해를 주지 않도록 정지시킵니다.
		ActiveManager->SelectAllPetSlots();
		FPetCommand Stop;
		Stop.Kind = EPetCommandKind::SetStop;
		Stop.bEnabled = true;
		ActiveManager->DispatchSelected(Stop);
		ActiveManager->SelectPetSlot(1);

		FPetCommand Guard;
		Guard.Kind = EPetCommandKind::SetTactic;
		Guard.Tactic = EPetTactic::Guard;
		Guard.GuardLocation = Pet.GetNavAgentLocation();
		const TArray<FPetCommandDispatchResult> Receipt = ActiveManager->DispatchSelected(Guard);
		if (Receipt.Num() != 1 || Receipt[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("Guard 재지정 시험의 첫 기준점 수락 실패"));
		}
		++ReturnCheck;
		return {};
	}
	if (ReturnCheck >= 8 && ReturnCheck <= 10)
	{
		const bool bNear = ReturnCheck == 8;
		const bool bReplacing = ReturnCheck == 10;
		if (ReturnCheck == 9)
		{
			const UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
			if (AI.GetActiveExecutionKey().Action != EPetAIAction::Idle || !PathFollowing
				|| PathFollowing->GetStatus() != EPathFollowingStatus::Idle
				|| FVector::DistSquared(Pet.GetActorLocation(), StationaryStartLocation) > FMath::Square(5.))
			{
				return FailAndCleanup(TEXT("복귀 시작 반경 안의 새 Guard 기준점에서 대기하지 않음"));
			}
			if (ElapsedSeconds - StationaryObservedAt < 0.5f)
			{
				return {};
			}
			ABaseEnemyCharacter* StopTarget = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get());
			if (!StopTarget || FPetAIEnemyTestAccess::GetHealth(*StopTarget) != 5000.f || Pet.GetCombatComponent()->GetCurrentTarget())
			{
				return FailAndCleanup(TEXT("Guard 반경 진입 후 Stop 상태에서 자율 전투가 시작됨"));
			}
			StopTarget->Destroy();
		}
		if (bReplacing)
		{
			const UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
			if (AI.GetActiveExecutionKey().Action != EPetAIAction::Returning || !PathFollowing
				|| PathFollowing->GetStatus() != EPathFollowingStatus::Moving)
			{
				return {};
			}
			ReplacedGuardMoveId = static_cast<uint32>(PathFollowing->GetCurrentRequestId());
		}

		// 투영 후 실제 거리로 안쪽과 바깥쪽을 구분합니다.
		const double RequestedDistance = bNear
			? FMath::Lerp(Settings.ArrivalRadius, Settings.ReturnStartRadius, 0.5f)
			: Settings.ReturnStartRadius + Settings.ArrivalRadius + (bReplacing ? 100.f : 0.f);
		const FVector Origin = Pet.GetNavAgentLocation();
		const FVector Directions[] = {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector};
		FVector Projected;
		bool bFoundPoint = false;
		for (const FVector& Direction : Directions)
		{
			if (AI.ResolveReachablePoint(Origin + RequestedDistance * Direction, Projected))
			{
				const double Distance = FVector::Dist2D(Origin, Projected);
				bFoundPoint = bNear ? Distance > Settings.ArrivalRadius && Distance <= Settings.ReturnStartRadius
					: Distance > Settings.ReturnStartRadius;
				if (bFoundPoint)
				{
					break;
				}
			}
		}
		if (!bFoundPoint)
		{
			return FailAndCleanup(TEXT("Guard 재지정 시험의 유효 Nav 기준점이 없음"));
		}

		const TOptional<FVector> PreviousAnchor = State.GuardLocation;
		FPetCommand Guard;
		Guard.Kind = EPetCommandKind::SetTactic;
		Guard.Tactic = EPetTactic::Guard;
		Guard.GuardLocation = Projected;
		const TArray<FPetCommandDispatchResult> Receipt = ActiveManager->DispatchSelected(Guard);
		const TOptional<FVector>& NewAnchor = Pet.GetCommandState().GuardLocation;
		if (Receipt.Num() != 1 || Receipt[0].Result.Outcome != EPetCommandOutcome::Accepted
			|| !NewAnchor.IsSet() || NewAnchor == PreviousAnchor)
		{
			return FailAndCleanup(TEXT("Guard 재지정 수락 또는 기준점 갱신 실패"));
		}
		const double ActualDistance = FVector::Dist2D(Origin, NewAnchor.GetValue());
		if (bNear ? (ActualDistance <= Settings.ArrivalRadius || ActualDistance > Settings.ReturnStartRadius)
			: ActualDistance <= Settings.ReturnStartRadius)
		{
			return FailAndCleanup(TEXT("수락한 Guard 기준점의 실제 거리가 시험 범위를 벗어남"));
		}

		LiveDetail = FString::Printf(TEXT("Guard %s: Accepted Anchor=%s DistanceCm=%.1f ReturnStartCm=%.1f"),
			bNear ? TEXT("inside") : TEXT("outside"), *NewAnchor->ToCompactString(), ActualDistance, Settings.ReturnStartRadius);
		if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
		{
			Test->AddInfo(LiveDetail);
		}
		if (bNear && !SpawnPIECombatEnemy(World.Get(), Pet.GetActorLocation() + FVector(140., 0., 0.), SpawnedTestActors))
		{
			return FailAndCleanup(TEXT("Guard+Stop 대기 시나리오 적 생성 실패"));
		}
		if (bReplacing)
		{
			const FVector EntryDirection = (NewAnchor.GetValue() - Origin).GetSafeNormal2D();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, EntryDirection);
			const FVector EnemyLocation = Pet.GetActorLocation()
				+ EntryDirection * (ActualDistance - Settings.ReturnStartRadius + 90.) + Side * 100.;
			if (!SpawnPIECombatEnemy(World.Get(), EnemyLocation, SpawnedTestActors))
			{
				return FailAndCleanup(TEXT("새 Guard 반경 안의 적 생성 실패"));
			}
			FPetCommand AutoSkill;
			AutoSkill.Kind = EPetCommandKind::SetAutoSkill;
			AutoSkill.bEnabled = false;
			ActiveManager->DispatchSelected(AutoSkill);
			FPetCommand Stop;
			Stop.Kind = EPetCommandKind::SetStop;
			Stop.bEnabled = false;
			ActiveManager->DispatchSelected(Stop);
			bInjectedStaleMove = false;
		}
		StationaryStartLocation = Pet.GetActorLocation();
		StationaryObservedAt = bReplacing ? -1.f : ElapsedSeconds;
		++ReturnCheck;
		return {};
	}

	ABaseEnemyCharacter* Target = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get());
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(Target) || !Combat || !State.GuardLocation.IsSet() || State.bStop)
	{
		return FailAndCleanup(TEXT("새 Guard 전투 전환 시험의 기준점·적·전투 상태 무효"));
	}

	const FVector Goal = State.GuardLocation.GetValue();
	const double DistanceToGuard = FVector::Dist2D(Pet.GetNavAgentLocation(), Goal);
	const FPetAIExecutionKey& Desired = AI.GetDesiredExecutionKey();
	if (DistanceToGuard > Settings.ReturnStartRadius)
	{
		if (Desired.Action != EPetAIAction::Returning || Desired.OrderSequence != State.LastTacticSequence
			|| Combat->GetCurrentTarget() || FPetAIEnemyTestAccess::GetHealth(*Target) != 5000.f)
		{
			return FailAndCleanup(TEXT("새 Guard 반경 밖에서 복귀 주문을 잃거나 자율 공격을 시작함"));
		}
		UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent();
		if (!bInjectedStaleMove && PathFollowing && PathFollowing->GetStatus() == EPathFollowingStatus::Moving
			&& static_cast<uint32>(PathFollowing->GetCurrentRequestId()) != ReplacedGuardMoveId)
		{
			const FAIRequestID RunningId = PathFollowing->GetCurrentRequestId();
			GuardEntryMoveId = static_cast<uint32>(RunningId);
			PathFollowing->OnRequestFinished.Broadcast(FAIRequestID(ReplacedGuardMoveId),
				FPathFollowingResult(EPathFollowingResult::Aborted, FPathFollowingResultFlags::OwnerFinished));
			bInjectedStaleMove = true;
			if (PathFollowing->GetCurrentRequestId() != RunningId)
			{
				return FailAndCleanup(TEXT("이전 Guard Abort 통지가 새 경로에 영향을 줌"));
			}
		}
		return {};
	}

	// 시나리오가 StateTree보다 먼저 Tick하면 첫 관측에서 한 프레임만 허용합니다.
	if (!bObservedGuardEntry)
	{
		if (Desired.Action == EPetAIAction::Returning && StationaryObservedAt < 0.f)
		{
			StationaryObservedAt = ElapsedSeconds;
			return {};
		}
		if (!bInjectedStaleMove || DistanceToGuard <= Settings.ArrivalRadius
			|| AI.GetActiveMoveId() == FAIRequestID(GuardEntryMoveId) || Desired.TargetActor.Get() != Target
			|| (Desired.Action != EPetAIAction::Attacking && Desired.Action != EPetAIAction::Approaching))
		{
			return FailAndCleanup(FString::Printf(TEXT("Guard 반경 첫 진입에서 전투 전환 실패 거리=%.1f Action=%d 이전 콜백=%d"),
				DistanceToGuard, static_cast<int32>(Desired.Action), bInjectedStaleMove));
		}
		bObservedGuardEntry = true;
		LiveDetail = FString::Printf(TEXT("Guard entry: StartRadiusCm=%.1f EntryDistanceCm=%.1f CenterArrivalCm=%.1f Target=%s"),
			Settings.ReturnStartRadius, DistanceToGuard, Settings.ArrivalRadius, *Target->GetName());
		if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
		{
			Test->AddInfo(LiveDetail);
		}
	}
	if (FPetAIEnemyTestAccess::GetHealth(*Target) >= 5000.f)
	{
		return {};
	}
	if (FAutomationTestBase* Test = FAutomationTestFramework::Get().GetCurrentTest())
	{
		Test->AddInfo(FString::Printf(TEXT("Guard target hit: HP=%.1f GuardDistanceCm=%.1f"),
			FPetAIEnemyTestAccess::GetHealth(*Target), DistanceToGuard));
	}
	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("P04 네 슬롯 Follow·Guard 복귀와 재지정·Recall 성공/실패·자율 복구·Free+Stop 검증 통과");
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

FPetAIScenarioResult FPetAIWorldScenarioRunner::PassAndCleanup(const FString& InSummary)
{
	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = InSummary;
	LiveDetail = InSummary;

	FPetAIScenarioResult Result;
	Result.bFinished = true;
	Result.bPassed = true;
	Result.bCleanupSucceeded = bCleanupOk;
	Result.Summary = Summary;
	return Result;
}

bool FPetAIWorldScenarioRunner::Cleanup()
{
	if (World.IsExplicitlyNull())
	{
		return bLastCleanupSucceeded;
	}

	// 시험 입력 및 결과 구독을 스폰·월드 정리 전에 회수
	const bool bInputRestored = ReleaseEnhancedInputFixture();
	if (APetCompanionCharacter* Removed = SecondaryPet.Get(); IsValid(Removed) && Integration.RemovedHandle.IsValid())
	{
		Removed->OnPetCommandResults.Remove(Integration.RemovedHandle);
	}
	if (UPetManagerComponent* ActiveManager = Manager.Get(); ActiveManager && Integration.ReplacementHandle.IsValid())
	{
		if (APetCompanionCharacter* Replacement = ActiveManager->GetPetInSlot(2))
		{
			Replacement->OnPetCommandResults.Remove(Integration.ReplacementHandle);
		}
	}
	Integration = {};
	if (APetCompanionCharacter* Pet = AlivePet.Get(); IsValid(Pet) && RecallResultHandle.IsValid())
	{
		Pet->OnPetCommandResults.Remove(RecallResultHandle);
	}
	if (APetCompanionCharacter* Pet2 = SecondaryPet.Get(); IsValid(Pet2) && SecondPetResultHandle.IsValid())
	{
		Pet2->OnPetCommandResults.Remove(SecondPetResultHandle);
	}
	if (APetCompanionCharacter* Pet = AlivePet.Get(); IsValid(Pet) && SkillCastResultHandle.IsValid())
	{
		if (UPetCombatComponent* Combat = Pet->GetCombatComponent(); IsValid(Combat))
		{
			Combat->OnActiveSkillCastEnded.Remove(SkillCastResultHandle);
		}
	}
	SkillCastResultHandle.Reset();
	RecallResultHandle.Reset();
	SecondPetResultHandle.Reset();
	RecallOrderSequence = 0;
	SecondaryOrderSequence = 0;
	RecallResults.Reset();
	SecondaryResults.Reset();
	SecondaryPet.Reset();
	P07HealthSnapshot = 0.f;
	P07IntSnapshot = 0;
	P07ExecIdSnapshot = 0;
	P07TokenSnapshot = 0;
	bP07FlagA = false;
	bP07FlagB = false;
	ImmediateMoveId = 0;
	bInjectedStaleMove = false;
	bShiftedFollowAnchor = false;
	ReplacedGuardMoveId = 0;
	GuardEntryMoveId = 0;
	bObservedGuardEntry = false;
	bObservedGuardReturn = false;
	bObservedRecoveredReturn = false;
	bObservedInFlightInsideArrival = false;

	if (UPlayerHUDWidget* HUD = P08TestHUD.Get(); IsValid(HUD))
	{
		HUD->NativeDestruct();
		HUD->RemoveFromParent();
	}
	P08TestHUD.Reset();
	if (ADefaultPlayerController* PC = P08TestController.Get(); IsValid(PC))
	{
		FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, nullptr);
		PC->UnPossess();
	}
	P08TestController.Reset();

	// 대기 완료를 먼저 무효화한 뒤 시험 Owner의 EndPlay에서 요청 취소
	PendingSpawn.Reset();
	SpawnRequestId.Invalidate();
	bool bCleanupOk = bLastCleanupSucceeded && bInputRestored;
	const auto DestroyTestActor = [&bCleanupOk](AActor* Actor)
	{
		if (IsValid(Actor) && !Actor->IsActorBeingDestroyed() && !Actor->Destroy())
		{
			bCleanupOk = false;
			UE_LOG(LogTemp, Error, TEXT("[FPetAIWorldScenarioRunner] 시험 액터 제거 실패 Actor=%s"), *Actor->GetPathName());
		}
	};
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
		DestroyTestActor(Tracked.Get());
	}
	SpawnedTestActors.Reset();
	ObservedDamageSnapshot = 0.f;
	ReturnTransitionCount = 0;
	LastObservedAction = EPetAIAction::Idle;
	ObservedSkillCastCount = 0;
	LastObservedCastSkillId = NAME_None;

	DestroyTestActor(AlivePet.Get());
	KeptSkillFixtures.Reset();
	DestroyTestActor(ZeroHPPet.Get());
	DestroyTestActor(OwnerPawn.Get());

	ReturnCheck = 0;
	ScenarioStep = 0;
	StepObservedAt = 0.f;
	ObservedReturningPets.Reset();
	BaselineRevisions.Reset();
	StationaryObservedAt = 0.f;
	StationaryStartLocation = FVector::ZeroVector;
	AlivePet.Reset();
	ZeroHPPet.Reset();
	Manager.Reset();
	OwnerPawn.Reset();
	PilotData.Reset();
	ZeroHPData.Reset();

	// 첫 실패를 같은 PIE의 모든 실행 경로에 적용하고 시도 ID는 진단용으로 보존
	if (!bCleanupOk && World.IsValid())
	{
		UnsafeScenarioWorlds.Add(World);
	}
	RunningScenarioWorlds.Remove(World);
	World.Reset();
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

		UStateTreeState& InteractingState = AutonomousState.AddChildState(TEXT("Interacting"), EStateTreeStateType::State);
		InteractingState.AddEnterCondition<FPetSTCondition_DesiredAction>().GetInstanceData().RequiredAction = EPetAIAction::Interacting;
		InteractingState.AddTask<FPetSTTask_Interacting>();
		InteractingState.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &AutonomousState);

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

bool APetCommandsFunctionalTest::IsEditorOnlyLoadedInPIE() const
{
	// Editor 전용 네이티브 및 BP 테스트 클래스에도 엔진이 PIE를 요청하도록 지정
	return true;
}

void APetCommandsFunctionalTest::BeginPlay()
{
	bPIEBeganUnderAutomation = GIsAutomationTesting && FAutomationTestFramework::Get().GetCurrentTestFullPath()
		.StartsWith(NativeScenarioTestPrefix, ESearchCase::CaseSensitive);
	Super::BeginPlay();
}

bool APetCommandsFunctionalTest::CanRunFromCurrentEntry(FString& OutReason) const
{
	if (!OwningAutomationTest)
	{
		OutReason = TEXT("활성 Automation 실행 요청이 없음");
		return false;
	}
	if (!bPIEBeganUnderAutomation)
	{
		OutReason = TEXT("이미 열려 있던 사용자 PIE에서는 네이티브 실행을 시작할 수 없음");
		return false;
	}
	const FString ExpectedTestId = NativeScenarioTestPrefix + GetActorLabel();
	if (!FAutomationTestFramework::Get().GetCurrentTestFullPath().Equals(ExpectedTestId, ESearchCase::CaseSensitive))
	{
		OutReason = FString::Printf(TEXT("선택한 네이티브 테스트와 배치 액터 라벨 불일치: %s"), *GetActorLabel());
		return false;
	}
	return true;
}

const TCHAR* APetCommandsFunctionalTest::GetAttemptRoute() const
{
	if (OwningAutomationTest)
	{
		return TEXT("Native");
	}
	return TEXT("Unowned");
}

void APetCommandsFunctionalTest::PrepareTest()
{
	LastFailure.Reset();
	PreparationReason.Reset();
	TerminalStage.Reset();
	Runner.BeginAttempt(ScenarioId, TimeLimit);

	FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
	OwningAutomationTest = GIsAutomationTesting ? Framework.GetCurrentTest() : nullptr;
	if (OwningAutomationTest)
	{
		AutomationTestEndHandle = Framework.OnTestEndEvent.AddUObject(this, &APetCommandsFunctionalTest::OnAutomationTestEnded);
	}

	LogScenarioAttempt(TEXT("Prepare"), GetAttemptRoute(),
		this, GetWorld(), ScenarioId, Runner.GetExecutionId(), FString());
	Super::PrepareTest();
}

bool APetCommandsFunctionalTest::IsReady_Implementation()
{
	// 일시적 준비 부족만 대기하고 잘못된 월드 또는 액터는 StartTest에서 오류로 확정
	return !CanRunFromCurrentEntry(PreparationReason)
		|| CheckScenarioPreparation(GetWorld(), ScenarioId, this, PreparationReason) != EScenarioPreparation::Waiting;
}

void APetCommandsFunctionalTest::StartTest()
{
	// Blueprint 시작 이벤트 전에 월드와 액터를 다시 확인
	FString Error;
	if (!CanRunFromCurrentEntry(Error) || CheckScenarioPreparation(GetWorld(), ScenarioId, this, Error) != EScenarioPreparation::Ready
		|| !Runner.StartScenario(GetWorld(), PilotPetDataAsset.LoadSynchronous(), GetActorLocation(), Error))
	{
		TerminalStage = EPetAIScenarioStage::Failed;
		FinishTest(EFunctionalTestResult::Failed, Error);
		return;
	}

	LogScenarioAttempt(TEXT("Start"), GetAttemptRoute(),
		this, GetWorld(), ScenarioId, Runner.GetExecutionId(), FString());
	Super::StartTest();
}

void APetCommandsFunctionalTest::OnTimeout()
{
	TerminalStage = EPetAIScenarioStage::TimedOut;
	FinishTest(EFunctionalTestResult::Failed, PreparationReason.IsEmpty()
		? TEXT("Functional Test 실행 제한 시간 초과")
		: FString::Printf(TEXT("Functional Test 준비 제한 시간 초과: %s"), *PreparationReason));
}

void APetCommandsFunctionalTest::RequestAbort(const FString& Reason)
{
	if (IsRunning())
	{
		TerminalStage = EPetAIScenarioStage::Aborted;
		FinishTest(EFunctionalTestResult::Failed, Reason);
	}
}

void APetCommandsFunctionalTest::FinishTest(EFunctionalTestResult TestResult, const FString& Message)
{
	if (!IsRunning())
	{
		return;
	}

	// 엔진이 성공을 확정하기 전에 콜백과 시험 소유 상태를 회수
	const TCHAR* Route = GetAttemptRoute();
	DetachAutomationTest();
	const FPetAIScenarioStatus ScenarioStatus = Runner.GetStatus();
	const bool bAssertionsPassed = ScenarioStatus.Stage == EPetAIScenarioStage::Passed;
	const bool bCleanupSucceeded = Runner.Cleanup();
	FString FinalMessage = Message;
	if (TestResult == EFunctionalTestResult::Succeeded && !bAssertionsPassed)
	{
		TestResult = EFunctionalTestResult::Failed;
		FinalMessage = TEXT("기존 시나리오 단언이 끝나기 전에 성공 요청이 발생함");
	}
	if (!bCleanupSucceeded)
	{
		TestResult = EFunctionalTestResult::Failed;
	}
	if (TestResult != EFunctionalTestResult::Succeeded)
	{
		LastFailure = FinalMessage.IsEmpty() ? LexToString(TestResult) : FinalMessage;
		if (!bCleanupSucceeded)
		{
			LastFailure += TEXT(" / 시험 소유 상태 정리 실패");
		}
		FinalMessage = LastFailure;
	}
	const EPetAIScenarioStage Stage = TerminalStage.Get(ScenarioStatus.Stage);
	const TCHAR* Outcome = Stage == EPetAIScenarioStage::Aborted ? TEXT("Aborted")
		: Stage == EPetAIScenarioStage::TimedOut ? TEXT("TimedOut")
		: TestResult == EFunctionalTestResult::Succeeded ? TEXT("Passed") : TEXT("Failed");
	if (TestResult != EFunctionalTestResult::Succeeded
		&& Stage != EPetAIScenarioStage::Aborted && Stage != EPetAIScenarioStage::TimedOut)
	{
		TerminalStage = EPetAIScenarioStage::Failed;
	}
	const TCHAR* Assertions = bAssertionsPassed ? TEXT("Passed")
		: ScenarioStatus.Stage == EPetAIScenarioStage::Waiting ? TEXT("NotRun")
		: ScenarioStatus.Stage == EPetAIScenarioStage::Failed ? TEXT("Failed") : TEXT("Incomplete");
	LogScenarioAttempt(TEXT("Terminal"), Route, this, GetWorld(), ScenarioId, Runner.GetExecutionId(),
		FString::Printf(TEXT("Outcome=%s Assertions=%s Cleanup=%s ElapsedSeconds=%.3f Detail=%s"),
			Outcome, Assertions, bCleanupSucceeded ? TEXT("Passed") : TEXT("Failed"), ScenarioStatus.ElapsedSeconds, *FinalMessage));
	Super::FinishTest(TestResult, FinalMessage);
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
	if (IsRunning())
	{
		RequestAbort(TEXT("Functional Testing Manager 정리 중 중단"));
	}
	Super::CleanUp();
}

void APetCommandsFunctionalTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RequestAbort(TEXT("PIE 월드 종료 중 중단"));
	DetachAutomationTest();
	Super::EndPlay(EndPlayReason);
}

void APetCommandsFunctionalTest::OnAutomationTestEnded(FAutomationTestBase* Test)
{
	if (Test == OwningAutomationTest)
	{
		RequestAbort(TEXT("Automation 실행 종료로 시나리오 중단"));
	}
}

void APetCommandsFunctionalTest::DetachAutomationTest()
{
	if (AutomationTestEndHandle.IsValid())
	{
		FAutomationTestFramework::Get().OnTestEndEvent.Remove(AutomationTestEndHandle);
		AutomationTestEndHandle.Reset();
	}
	OwningAutomationTest = nullptr;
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

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickDirectAttackTacticsScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("T07a 시험 컨텍스트 무효"));
	}

	const float ReturnRadius = PilotData->ReturnSettings.ReturnStartRadius;

	// 단계 0: Owner/Pet을 안전한 Nav 원점(-700,0,100)에 배치하고 자율 적 A + Follow 경계 외부 적 B 스폰 후 직접 AttackTarget B 발령
	if (ScenarioStep == 0)
	{
		ActiveManager->SelectPetSlot(1);
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		const FVector BaseLoc(-700.f, 0.f, 100.f);
		Owner->SetActorLocation(BaseLoc);
		Pet.SetActorLocation(BaseLoc);

		ABaseEnemyCharacter* EnemyA = SpawnPIECombatEnemy(ActiveWorld, BaseLoc + FVector(240.f, 220.f, 0.f), SpawnedTestActors, 5000.f);
		ABaseEnemyCharacter* EnemyB = SpawnPIECombatEnemy(ActiveWorld, BaseLoc + FVector(ReturnRadius + 300.f, 0.f, 0.f), SpawnedTestActors, 15.f);
		if (!EnemyA || !EnemyB)
		{
			return FailAndCleanup(TEXT("T07a 적 A/B 스폰 실패"));
		}

		const FCombatTargetRef RefB = FCombatTargetRef::Capture(EnemyB);
		P07TokenSnapshot = RefB.ActivationGeneration;
		FPetCommand AttackB;
		AttackB.Kind = EPetCommandKind::Attack;
		AttackB.Enemy = RefB;
		const auto Res = ActiveManager->DispatchSelected(AttackB);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07a Follow 경계 외부 직접 AttackTarget B 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		bP07FlagA = false;
		LiveDetail = TEXT("단계 0: Follow 경계 외부 적 B 직접 공격 진행 및 근접 적 C 유지 확인");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 접근/공격 중 근접 적 C 스폰 → 대상 B 유지 및 실제 처치 완료(Completed) 대기
	if (ScenarioStep == 1)
	{
		ABaseEnemyCharacter* EnemyB = SpawnedTestActors.IsValidIndex(1) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[1].Get()) : nullptr;
		if (!bP07FlagA && (AI.GetActiveExecutionKey().Action == EPetAIAction::Approaching || AI.GetActiveExecutionKey().Action == EPetAIAction::Attacking))
		{
			SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(150.f, -150.f, 0.f), SpawnedTestActors, 5000.f);
			bP07FlagA = true;
		}

		if (AI.GetActiveExecutionKey().Action == EPetAIAction::Attacking && EnemyB && EnemyB->IsCombatReady())
		{
			if (AI.GetActiveExecutionKey().TargetActor.Get() != EnemyB)
			{
				return FailAndCleanup(TEXT("T07a 더 가까운 적 C 출현 후 직접 공격 대상 B를 이탈함"));
			}
		}

		const bool bBCompleted = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bBCompleted)
		{
			return {};
		}

		// C·A를 정리하여 순수 Follow 경계 복귀 확인
		for (int32 i = 0; i < SpawnedTestActors.Num(); ++i)
		{
			if (AActor* A = SpawnedTestActors[i].Get(); IsValid(A) && !A->IsActorBeingDestroyed())
			{
				A->Destroy();
			}
		}
		SpawnedTestActors.Reset();
		LiveDetail = TEXT("단계 1: 적 B 처치 완료 → Follow 경계 내부 복귀 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: Follow 경계 내부 복귀 확인 → Free 전환 후 적 D 직접 공격 발령
	if (ScenarioStep == 2)
	{
		if (FVector::Dist2D(Pet.GetNavAgentLocation(), Owner->GetNavAgentLocation()) > ReturnRadius)
		{
			return {};
		}

		FPetCommand FreeCmd;
		FreeCmd.Kind = EPetCommandKind::SetTactic;
		FreeCmd.Tactic = EPetTactic::Free;
		ActiveManager->DispatchSelected(FreeCmd);

		ABaseEnemyCharacter* EnemyD = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(260.f, 0.f, 0.f), SpawnedTestActors, 15.f);
		if (!EnemyD)
		{
			return FailAndCleanup(TEXT("T07a Free 검증용 적 D 스폰 실패"));
		}

		FPetCommand AttackD;
		AttackD.Kind = EPetCommandKind::Attack;
		AttackD.Enemy = FCombatTargetRef::Capture(EnemyD);
		const auto Res = ActiveManager->DispatchSelected(AttackD);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07a Free 직접 AttackTarget D 수락 실패"));
		}
		SecondaryOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: Free 직접 AttackTarget D 처치 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 적 D 처치 완료 후 Free Roaming 재개 확인
	if (ScenarioStep == 3)
	{
		const bool bDCompleted = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bDCompleted)
		{
			return {};
		}
		LiveDetail = TEXT("단계 3: Free 적 D 처치 완료 → Roaming 재개 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 4)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Roaming)
		{
			return {};
		}

		// 기존 Follow/Free 처치 검증 후 수동 Enemy 탭의 동일한 표적을 사거리 밖에 생성
		UE_LOG(LogTemp, Display, TEXT("[T07a_DirectAttackTactics] 완료 OrderB=%llu GenB=%llu OrderD=%llu"),
			RecallOrderSequence, P07TokenSnapshot, SecondaryOrderSequence);
		const FVector BaseLoc(-700.f, 0.f, 100.f);
		Owner->SetActorLocation(BaseLoc);
		Pet.SetActorLocation(BaseLoc);

		FPetCommand Follow;
		Follow.Kind = EPetCommandKind::SetTactic;
		Follow.Tactic = EPetTactic::Follow;
		ActiveManager->DispatchSelected(Follow);
		FPetCommand Stop;
		Stop.Kind = EPetCommandKind::SetStop;
		Stop.bEnabled = true;
		ActiveManager->DispatchSelected(Stop);

		const float TargetDistance = FMath::Max(ReturnRadius + 300.f, Pet.GetAttackRange() + 200.f);
		const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(ActiveWorld);
		FNavLocation Ground;
		if (!Navigation || !Navigation->ProjectPointToNavigation(
			BaseLoc + FVector(TargetDistance, 0., 0.), Ground, FVector(120., 120., 250.)))
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적 NavMesh 지면 없음"));
		}
		ABaseEnemyCharacter* ManualTarget = ABaseEnemyCharacter::SpawnManualDebugTarget(*ActiveWorld, Ground.Location);
		if (!IsValid(ManualTarget))
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적 생성 실패"));
		}
		SpawnedTestActors.Add(ManualTarget);
		if (ManualTarget->GetManualDebugTargetHealth() != 99999.f
			|| FVector::Dist2D(Pet.GetActorLocation(), ManualTarget->GetActorLocation()) <= Pet.GetAttackRange())
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적 시작 체력 또는 사거리 조건 불일치"));
		}

		FPetCommand Attack;
		Attack.Kind = EPetCommandKind::Attack;
		Attack.Enemy = FCombatTargetRef::Capture(ManualTarget);
		const TArray<FPetCommandDispatchResult> Results = ActiveManager->DispatchSelected(Attack);
		if (Results.Num() != 1 || Results[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적 직접 공격 거부"));
		}
		RecallOrderSequence = Results[0].Result.OrderSequence;
		bP07FlagA = false;
		LiveDetail = TEXT("단계 4: 수동 테스트 적 접근 및 기본 공격 명중 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 5)
	{
		const ABaseEnemyCharacter* ManualTarget = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get());
		if (!IsValid(ManualTarget) || !ManualTarget->IsCombatReady())
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적 전투 상태 상실"));
		}
		if (const FPetCommandResult* Failure = RecallResults.FindByPredicate([this](const FPetCommandResult& Result)
			{ return Result.OrderSequence == RecallOrderSequence && Result.Outcome == EPetCommandOutcome::Failed; }))
		{
			return FailAndCleanup(FString::Printf(TEXT("T07a 수동 테스트 적 직접 공격 실패 사유=%d"),
				static_cast<int32>(Failure->Reason)));
		}
		const FPetAIExecutionKey& Execution = AI.GetActiveExecutionKey();
		bP07FlagA |= Execution.OrderSequence == RecallOrderSequence && Execution.TargetActor.Get() == ManualTarget
			&& Execution.Action == EPetAIAction::Approaching;
		if (ManualTarget->GetManualDebugTargetHitCount() == 0)
		{
			return {};
		}
		if (!bP07FlagA || ManualTarget->GetManualDebugTargetHealth() >= 99999.f)
		{
			return FailAndCleanup(TEXT("T07a 수동 테스트 적의 접근 또는 체력 감소 미관측"));
		}

		UE_LOG(LogTemp, Display, TEXT("[FPetAIWorldScenarioRunner] T07a 수동 테스트 적 명중 Order=%llu HP=%.1f 피격=%u"),
			RecallOrderSequence, ManualTarget->GetManualDebugTargetHealth(), ManualTarget->GetManualDebugTargetHitCount());
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07a Follow/Free 직접 공격·처치 및 수동 테스트 적 접근·명중 통과");
		LiveDetail = TEXT("모든 T07a 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickGuardDirectAttackBatchScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("T07b 시험 컨텍스트 무효"));
	}

	const float ReturnRadius = PilotData->ReturnSettings.ReturnStartRadius;
	const float GuardTol = PilotData->CombatSettings.IsValid() ? PilotData->CombatSettings.GuardBoundaryTolerance : 40.f;
	const float EffectiveRadius = FMath::Max(0.f, ReturnRadius - GuardTol);
	const float AttackRange = Pet.GetAttackRange();
	const FVector GuardAnchor(-800.f, 0.f, 100.f);

	// 단계 0: Guard 설정 및 내부 유효 사격 지점 적 1기 직접 공격 검증
	if (ScenarioStep == 0)
	{
		ActiveManager->SelectPetSlot(1);
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		Owner->SetActorLocation(GuardAnchor);
		Pet.SetActorLocation(GuardAnchor);

		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = GuardAnchor;
		const auto GuardRes = ActiveManager->DispatchSelected(GuardCmd);
		if (GuardRes.Num() != 1 || GuardRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b Guard 설정 실패"));
		}

		// 내부 유효 지점(Guard 내부 사격 가능)
		ABaseEnemyCharacter* InternalEnemy = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(FMath::Min(ReturnRadius * 0.7f, AttackRange + 140.f), 0.f, 0.f), SpawnedTestActors, 15.f);
		if (!InternalEnemy)
		{
			return FailAndCleanup(TEXT("T07b 내부 적 스폰 실패"));
		}

		FPetCommand AttackInternal;
		AttackInternal.Kind = EPetCommandKind::Attack;
		AttackInternal.Enemy = FCombatTargetRef::Capture(InternalEnemy);
		const auto Res = ActiveManager->DispatchSelected(AttackInternal);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b 내부 직접 Attack 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 0: Guard 내부 유효 지점 직접 공격 완료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 내부 적 처치 완료 및 1배치 확인 → 기하 불가(ProvenOutside) 적 발령
	if (ScenarioStep == 1)
	{
		const bool bInternalDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bInternalDone)
		{
			return {};
		}
		if (AI.GetLastDirectAttackBatchCount() != 1)
		{
			return FailAndCleanup(FString::Printf(TEXT("T07b 내부 직접 공격 배치 수 위반 (실제=%d 기대=1)"), AI.GetLastDirectAttackBatchCount()));
		}

		// 기하 불가 거리(ReturnRadius + AttackRange + 250cm)
		const float ProvenOutsideDist = ReturnRadius + AttackRange + 250.f;
		ABaseEnemyCharacter* FarEnemy = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(ProvenOutsideDist, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!FarEnemy)
		{
			return FailAndCleanup(TEXT("T07b ProvenOutside 적 스폰 실패"));
		}

		P07IntSnapshot = AI.GetTotalDirectAttackBatchCount();
		FPetCommand AttackFar;
		AttackFar.Kind = EPetCommandKind::Attack;
		AttackFar.Enemy = FCombatTargetRef::Capture(FarEnemy);
		const auto Res = ActiveManager->DispatchSelected(AttackFar);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b ProvenOutside 직접 Attack 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: ProvenOutside PathFailed 및 Guard 보존 확인 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: ProvenOutside 검증 → 후보 소진(SearchExhausted != ProvenOutside) 적 발령
	if (ScenarioStep == 2)
	{
		const bool bFailed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
		});
		if (!bFailed)
		{
			return {};
		}
		if (AI.GetLastDirectAttackFailureReason() != EPetAttackPointFailureReason::ProvenOutside
			|| AI.GetLastDirectAttackBatchCount() != 1
			|| AI.GetTotalDirectAttackBatchCount() != P07IntSnapshot + 1
			|| Pet.GetCommandState().Tactic != EPetTactic::Guard
			|| !Pet.GetCommandState().GuardLocation.IsSet())
		{
			return FailAndCleanup(FString::Printf(TEXT("T07b ProvenOutside 검증 실패 사유=%d 배치=%d 누적=%d"),
				static_cast<int32>(AI.GetLastDirectAttackFailureReason()),
				AI.GetLastDirectAttackBatchCount(), AI.GetTotalDirectAttackBatchCount()));
		}

		// 기하 겹침 영역(<= ReturnRadius + AttackRange)이면서 방사형 샘플 반경(SampleRadius)으로는 EffectiveRadius 내부 후보가 없는 경계대
		const float SampleRadius = FMath::Clamp(AttackRange * 0.85f, 60.f, FMath::Max(60.f, AttackRange - 20.f));
		const float ExhaustDist = FMath::Min(ReturnRadius + AttackRange - 5.f, EffectiveRadius + SampleRadius + 20.f);
		if (ExhaustDist <= EffectiveRadius + SampleRadius || ExhaustDist > ReturnRadius + AttackRange)
		{
			return FailAndCleanup(TEXT("T07b SearchExhausted 경계대 계산 실패"));
		}

		Pet.SetActorLocation(GuardAnchor);
		ABaseEnemyCharacter* ExhaustEnemy = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(ExhaustDist, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!ExhaustEnemy)
		{
			return FailAndCleanup(TEXT("T07b SearchExhausted 적 스폰 실패"));
		}

		P07IntSnapshot = AI.GetTotalDirectAttackBatchCount();
		FPetCommand AttackExhaust;
		AttackExhaust.Kind = EPetCommandKind::Attack;
		AttackExhaust.Enemy = FCombatTargetRef::Capture(ExhaustEnemy);
		const auto Res = ActiveManager->DispatchSelected(AttackExhaust);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b SearchExhausted 직접 Attack 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: SearchExhausted(ProvenOutside 아님) 및 백오프·신규 주문 1배치 검증 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: SearchExhausted 확인 + 백오프 억제·사거리 변화 해제 확인 + 신규 명시 주문 1배치 부여 확인
	if (ScenarioStep == 3)
	{
		const bool bFailed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
		});
		if (!bFailed)
		{
			return {};
		}
		if (AI.GetLastDirectAttackFailureReason() != EPetAttackPointFailureReason::SearchExhausted
			|| AI.GetLastDirectAttackBatchCount() != 1
			|| AI.GetTotalDirectAttackBatchCount() != P07IntSnapshot + 1
			|| Pet.GetCommandState().Tactic != EPetTactic::Guard
			|| !Pet.GetCommandState().GuardLocation.IsSet())
		{
			return FailAndCleanup(FString::Printf(TEXT("T07b SearchExhausted 검증 실패 사유=%d 배치=%d"),
				static_cast<int32>(AI.GetLastDirectAttackFailureReason()), AI.GetLastDirectAttackBatchCount()));
		}

		ABaseEnemyCharacter* ExhaustEnemy = SpawnedTestActors.Num() > 0 ? Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get()) : nullptr;
		if (!ExhaustEnemy)
		{
			return FailAndCleanup(TEXT("T07b SearchExhausted 적 참조 무효"));
		}
		const FCombatTargetRef ExhaustRef = FCombatTargetRef::Capture(ExhaustEnemy);
		const double Now = ActiveWorld->GetTimeSeconds();
		const FVector SavedGuardLoc = Pet.GetCommandState().GuardLocation.GetValue();
		if (!AI.GetFailedTargetBackoff().IsSuppressed(ExhaustRef, Now, SavedGuardLoc, AttackRange, ExhaustEnemy->GetActorLocation(), true))
		{
			return FailAndCleanup(TEXT("T07b 실패 후 동일 세대 자율 재탐색 백오프 미적용"));
		}
		if (AI.GetFailedTargetBackoff().IsSuppressed(ExhaustRef, Now, SavedGuardLoc, AttackRange + 150.f, ExhaustEnemy->GetActorLocation(), true))
		{
			return FailAndCleanup(TEXT("T07b 사거리 변경 시 백오프가 해제되지 않음"));
		}

		// 백오프 중에도 신규 명시 Attack 주문은 1회 새 배치를 부여
		P07IntSnapshot = AI.GetTotalDirectAttackBatchCount();
		FPetCommand ExplicitRetry;
		ExplicitRetry.Kind = EPetCommandKind::Attack;
		ExplicitRetry.Enemy = ExhaustRef;
		const auto Res = ActiveManager->DispatchSelected(ExplicitRetry);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b 신규 명시 Attack 수락 실패"));
		}
		SecondaryOrderSequence = Res[0].Result.OrderSequence;
		P07TokenSnapshot = ExhaustRef.ActivationGeneration;
		LiveDetail = TEXT("단계 3: 신규 명시 Attack 1배치 부여 및 종결 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 4)
	{
		const bool bRetryFailed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
		});
		if (!bRetryFailed)
		{
			return {};
		}
		if (AI.GetTotalDirectAttackBatchCount() != P07IntSnapshot + 1
			|| AI.GetLastDirectAttackBatchCount() != 1
			|| Pet.GetCommandState().Tactic != EPetTactic::Guard
			|| !Pet.GetCommandState().GuardLocation.IsSet())
		{
			return FailAndCleanup(TEXT("T07b 신규 명시 Attack 1배치 또는 Guard 보존 실패"));
		}

		// 이전 세대의 접근 이동이 시작된 뒤 같은 Actor를 새 세대로 재활성화
		FPetCommand Stop;
		Stop.Kind = EPetCommandKind::SetStop;
		Stop.bEnabled = true;
		ActiveManager->DispatchSelected(Stop);
		if (!Pet.TeleportTo(GuardAnchor - FVector(EffectiveRadius * 0.66f, 0., 0.), Pet.GetActorRotation()))
		{
			return FailAndCleanup(TEXT("T07b 세대 변경 시험의 접근 시작점 배치 실패"));
		}
		ABaseEnemyCharacter* MovingTarget = SpawnPIECombatEnemy(ActiveWorld,
			GuardAnchor + FVector(EffectiveRadius * 0.79f, 150., 0.), SpawnedTestActors);
		if (!MovingTarget)
		{
			return FailAndCleanup(TEXT("T07b 이동 중 재활성화할 적 생성 실패"));
		}
		FPetCommand Attack;
		Attack.Kind = EPetCommandKind::Attack;
		Attack.Enemy = FCombatTargetRef::Capture(MovingTarget);
		const auto Results = ActiveManager->DispatchSelected(Attack);
		if (Results.Num() != 1 || Results[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07b 새 세대 검증용 공격 수락 실패"));
		}
		RecallOrderSequence = Results[0].Result.OrderSequence;
		P07TokenSnapshot = Attack.Enemy.ActivationGeneration;
		P07IntSnapshot = AI.GetTotalDirectAttackBatchCount();
		LiveDetail = TEXT("T07b Guard의 실제 Approaching 이동 시작 대기");
		++ScenarioStep;
		return {};
	}

	auto* MovingTarget = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get());
	if (!MovingTarget)
	{
		return FailAndCleanup(TEXT("T07b 세대 검사 대상 소실"));
	}
	if (ScenarioStep == 5)
	{
		const auto& Key = AI.GetActiveExecutionKey();
		if (Key.OrderSequence != RecallOrderSequence || Key.Action != EPetAIAction::Approaching || !AI.GetActiveMoveId().IsValid())
		{
			return {};
		}
		if (AI.GetTotalDirectAttackBatchCount() > P07IntSnapshot + 1)
		{
			return FailAndCleanup(TEXT("T07b 세대 검사 주문의 중복 후보 탐색"));
		}
		MovingTarget->DeactivateActor_Implementation();
		MovingTarget->ActivateActor_Implementation();
		FEnemyDataRow Row{};
		Row.Health = 5000.f;
		Row.MovementSpeed = 0.f;
		if (!MovingTarget->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !MovingTarget->MarkEnemyCombatReady()
			|| MovingTarget->GetActivationGeneration() == P07TokenSnapshot)
		{
			return FailAndCleanup(TEXT("T07b 이동 중 적의 새 세대 초기화 실패"));
		}
		StepObservedAt = ElapsedSeconds;
		LiveDetail = TEXT("T07b 오래된 이동의 TargetLost 종결 및 새 세대 무피해 대기");
		++ScenarioStep;
		return {};
	}

	if (ElapsedSeconds - StepObservedAt < 1.0f)
	{
		return {};
	}
	const int32 LostCount = RecallResults.FilterByPredicate([this](const FPetCommandResult& Result)
	{
		return Result.OrderSequence == RecallOrderSequence && Result.Outcome == EPetCommandOutcome::Failed
			&& Result.Reason == EPetCommandReason::TargetLost;
	}).Num();
	if (LostCount != 1 || AI.GetActiveExecutionKey().OrderSequence == RecallOrderSequence
		|| FPetAIEnemyTestAccess::GetHealth(*MovingTarget) != 5000.f
		|| Pet.GetCommandState().Tactic != EPetTactic::Guard || !Pet.GetCommandState().GuardLocation.IsSet())
	{
		return FailAndCleanup(TEXT("T07b 이전 이동의 종결·새 세대 무피해·Guard 보존 실패"));
	}
	return PassAndCleanup(TEXT("Guard=Preserved Outside=ProvenOutside Exhausted=SearchExhausted Batch=1 OldApproach=TargetLost NewGenerationDamage=0"));
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickRecallReplacementAndSkillScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat))
	{
		return FailAndCleanup(TEXT("T07d 시험 컨텍스트 무효"));
	}

	// 단계 0: 스킬 로드 + Stop + Owner 원거리 배치 + 명시 Recall 발령
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		UPetActiveSkillDataAsset* Skill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P07_T07d_Skill"), 0.25f, 0.2f, 900.f, KeptSkillFixtures);
		if (!Skill)
		{
			return FailAndCleanup(TEXT("T07d 스킬 복제 실패"));
		}

		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});
		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand StopOn;
		StopOn.Kind = EPetCommandKind::SetStop;
		StopOn.bEnabled = true;
		ActiveManager->DispatchSelected(StopOn);

		Combat->SetActiveSkillOverride(Skill, TEXT("T07d_Skill"));
		LiveDetail = TEXT("단계 0: T07d 스킬 로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 스킬 로드 후 Recall 발령 → Focus 변경 독립성 확인 → AttackTarget A로 Recall 대체
	if (ScenarioStep == 1)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P07_T07d_Skill"))
		{
			return {};
		}

		Pet.SetActorLocation(FVector(200.f, 0.f, 100.f));
		Owner->SetActorLocation(FVector(-650.f, 0.f, 100.f));
		ABaseEnemyCharacter* EnemyA = SpawnPIECombatEnemy(ActiveWorld, FVector(420.f, 0.f, 100.f), SpawnedTestActors, 15.f);
		ABaseEnemyCharacter* EnemyB = SpawnPIECombatEnemy(ActiveWorld, FVector(420.f, 220.f, 100.f), SpawnedTestActors, 5000.f);
		if (!EnemyA || !EnemyB)
		{
			return FailAndCleanup(TEXT("T07d 적 A/B 스폰 실패"));
		}

		FPetCommand RecallCmd;
		RecallCmd.Kind = EPetCommandKind::Recall;
		const auto RecallRes = ActiveManager->DispatchSelected(RecallCmd);
		if (RecallRes.Num() != 1 || RecallRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07d Recall 수락 실패"));
		}
		RecallOrderSequence = RecallRes[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: Recall Returning 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: Returning 중 Focus 변경(전환 0) → AttackTarget A 대체 → 즉시 UseSkill B 발령
	if (ScenarioStep == 2)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Returning)
		{
			return {};
		}

		ABaseEnemyCharacter* EnemyA = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;
		ABaseEnemyCharacter* EnemyB = SpawnedTestActors.IsValidIndex(1) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[1].Get()) : nullptr;
		if (!EnemyA || !EnemyB)
		{
			return FailAndCleanup(TEXT("T07d 적 A/B 참조 무효"));
		}

		// Focus 변경만으로 Recall/이동 전환 0회 검증
		FActorSpawnParameters PCParams;
		PCParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADefaultPlayerController* FocusPC = ActiveWorld->SpawnActor<ADefaultPlayerController>(PCParams);
		if (!FocusPC)
		{
			return FailAndCleanup(TEXT("T07d ADefaultPlayerController 스폰 실패"));
		}
		SpawnedTestActors.Add(FocusPC);
		const FPetAIExecutionKey KeyBeforeFocus = AI.GetDesiredExecutionKey();
		FocusPC->SetFocusTarget(EnemyA);
		FocusPC->SetFocusTarget(EnemyB);
		FocusPC->ClearFocusTarget();
		if (AI.GetDesiredExecutionKey() != KeyBeforeFocus
			|| !Pet.GetCommandState().Active.IsSet()
			|| Pet.GetCommandState().Active->Command.OrderSequence != RecallOrderSequence)
		{
			return FailAndCleanup(TEXT("T07d Focus 변경만으로 Recall 실행이 변경됨"));
		}

		// AttackTarget A로 Recall 대체
		FPetCommand AttackA;
		AttackA.Kind = EPetCommandKind::Attack;
		AttackA.Enemy = FCombatTargetRef::Capture(EnemyA);
		const auto AttackRes = ActiveManager->DispatchSelected(AttackA);
		if (AttackRes.Num() != 1 || AttackRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07d AttackTarget A 수락 실패"));
		}
		SecondaryOrderSequence = AttackRes[0].Result.OrderSequence;
		const bool bRecallSuperseded = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Superseded && R.Reason == EPetCommandReason::Replaced;
		});
		if (!bRecallSuperseded)
		{
			return FailAndCleanup(TEXT("T07d AttackTarget A가 기존 Recall을 Superseded(Replaced)로 대체하지 않음"));
		}

		// UseSkill B 발령 → AttackTarget A를 Resume에 보류하고 스킬 완료 후 D02/D08 평가
		FPetCommand SkillB;
		SkillB.Kind = EPetCommandKind::EnemySkill;
		SkillB.Enemy = FCombatTargetRef::Capture(EnemyB);
		SkillB.SkillId = TEXT("P07_T07d_Skill");
		const auto SkillRes = ActiveManager->DispatchSelected(SkillB);
		if (SkillRes.Num() != 1 || SkillRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07d UseSkill B 수락 실패"));
		}
		P07ExecIdSnapshot = SkillRes[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: UseSkill B 완료 후 AttackTarget A 재개·처치 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 스킬 B 완료 → AttackTarget A 재개(중복 Accepted 0) 및 처치 완료 확인 → D01 별도 실행 시작
	if (ScenarioStep == 3)
	{
		const bool bSkillDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == P07ExecIdSnapshot && R.Outcome == EPetCommandOutcome::Completed;
		});
		const bool bAttackADone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bSkillDone || !bAttackADone)
		{
			return {};
		}

		// Attack A에 Accepted가 정확히 1회만 기록되었는지 확인(D08 재개 시 중복 Accepted 0)
		int32 AttackAAcceptCount = 0;
		for (const FPetCommandResult& R : RecallResults)
		{
			if (R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Accepted)
			{
				++AttackAAcceptCount;
			}
		}
		if (AttackAAcceptCount != 1)
		{
			return FailAndCleanup(FString::Printf(TEXT("T07d D08 재개 시 Accepted 중복 발생 (%d회)"), AttackAAcceptCount));
		}

		// 별도 실행(D01): Stop=true에서 단독 직접 AttackTarget C 완료 후 Stop 유지
		FPetCommand StopAgain;
		StopAgain.Kind = EPetCommandKind::SetStop;
		StopAgain.bEnabled = true;
		ActiveManager->DispatchSelected(StopAgain);

		ABaseEnemyCharacter* EnemyC = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(240.f, 0.f, 0.f), SpawnedTestActors, 15.f);
		if (!EnemyC)
		{
			return FailAndCleanup(TEXT("T07d D01 시험용 적 C 스폰 실패"));
		}
		FPetCommand AttackC;
		AttackC.Kind = EPetCommandKind::Attack;
		AttackC.Enemy = FCombatTargetRef::Capture(EnemyC);
		const auto ResC = ActiveManager->DispatchSelected(AttackC);
		if (ResC.Num() != 1 || ResC[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07d D01 AttackTarget C 수락 실패"));
		}
		RecallOrderSequence = ResC[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 3: D01 단독 직접 AttackTarget C 완료 및 Stop 유지 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 4)
	{
		const bool bCDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bCDone)
		{
			return {};
		}
		if (!Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T07d D01 단독 직접 Attack 완료 후 Stop이 해제됨"));
		}

		UE_LOG(LogTemp, Display, TEXT("[T07d_RecallReplacementAndSkill] 완료 SkillSeq=%llu AttackASeq=%llu D01Seq=%llu 시전=%d"),
			P07ExecIdSnapshot, SecondaryOrderSequence, RecallOrderSequence, ObservedSkillCastCount);
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07d Focus 독립성·Recall 대체·D08 스킬 후 공격 재개·D01 Stop 유지 통과");
		LiveDetail = TEXT("모든 T07d 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickAttackDuringAutoReturnScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("T07e 시험 컨텍스트 무효"));
	}

	const float ReturnRadius = PilotData->ReturnSettings.ReturnStartRadius;

	// 단계 0: Follow Pet을 경계 외부에 두어 자율 Returning 진입 유도
	if (ScenarioStep == 0)
	{
		ActiveManager->SelectPetSlot(1);
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		Pet.SetActorLocation(FVector(300.f, 0.f, 100.f));
		Owner->SetActorLocation(FVector(300.f - ReturnRadius - 450.f, 0.f, 100.f));
		LiveDetail = TEXT("단계 0: Follow 자율 Returning 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 자율 Returning 중 MoveId 캡처 → AttackTarget B 발령 → 이전 이동 취소 확인 → 구 MoveId 완료 주입
	if (ScenarioStep == 1)
	{
		const FAIRequestID ReturnMoveId = AI.GetActiveMoveId();
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Returning
			|| AI.GetActiveExecutionKey().OrderSequence != 0
			|| !ReturnMoveId.IsValid())
		{
			return {};
		}

		ImmediateMoveId = static_cast<uint32>(ReturnMoveId);
		ABaseEnemyCharacter* EnemyB = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(320.f, 0.f, 0.f), SpawnedTestActors, 15.f);
		if (!EnemyB)
		{
			return FailAndCleanup(TEXT("T07e 적 B 스폰 실패"));
		}

		const FCombatTargetRef RefB = FCombatTargetRef::Capture(EnemyB);
		P07TokenSnapshot = RefB.ActivationGeneration;
		FPetCommand AttackB;
		AttackB.Kind = EPetCommandKind::Attack;
		AttackB.Enemy = RefB;
		const auto Res = ActiveManager->DispatchSelected(AttackB);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07e 자율 Returning 중 AttackTarget B 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		if (AI.GetActiveMoveId() == ReturnMoveId)
		{
			return FailAndCleanup(TEXT("T07e AttackTarget B 수락 직후 이전 자율 복귀 이동이 취소되지 않음"));
		}

		// 구 복귀 이동 완료 통지를 강제 주입해도 신규 공격에 영향 없음
		if (UPathFollowingComponent* PathFollowing = AI.GetPathFollowingComponent())
		{
			PathFollowing->OnRequestFinished.Broadcast(FAIRequestID(ImmediateMoveId), FPathFollowingResult(EPathFollowingResult::Success));
		}
		LiveDetail = TEXT("단계 1: 구 이동 완료 통지 무시 및 적 B 처치 완료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: 적 B 처치 완료 확인 → Follow 경계 재평가 및 복귀 대기
	if (ScenarioStep == 2)
	{
		const bool bBDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bBDone)
		{
			return {};
		}
		LiveDetail = TEXT("단계 2: 적 B 처치 완료 → Follow 경계 내부 복귀 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 3)
	{
		if (FVector::Dist2D(Pet.GetNavAgentLocation(), Owner->GetNavAgentLocation()) > ReturnRadius)
		{
			return {};
		}

		UE_LOG(LogTemp, Display, TEXT("[T07e_AttackDuringAutoReturn] 완료 PriorAbortMoveId=%u OrderB=%llu GenB=%llu"),
			ImmediateMoveId, RecallOrderSequence, P07TokenSnapshot);
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07e 자율 Returning 중 AttackTarget 대체·구 이동 무효화·처치 후 Follow 복귀 통과");
		LiveDetail = TEXT("모든 T07e 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickDirectInteractionPriorityScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	UPetStatComponent* Stat = Pet.GetStatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat) || !IsValid(Stat) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("T07g 시험 컨텍스트 무효"));
	}

	const float ReturnRadius = PilotData->ReturnSettings.ReturnStartRadius;
	const FVector GuardAnchor(-600.f, 0.f, 100.f);

	// 단계 0: Guard + Stop + AutoSkill ON + 근접 적 + Guard 경계 외부 시험 대상 스폰 후 InteractTarget 발령
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& Results)
		{
			RecallResults.Append(Results);
		});
		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});

		Owner->SetActorLocation(GuardAnchor);
		Pet.SetActorLocation(GuardAnchor);

		FPetCommand AutoOn;
		AutoOn.Kind = EPetCommandKind::SetAutoSkill;
		AutoOn.bEnabled = true;
		ActiveManager->DispatchSelected(AutoOn);

		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = GuardAnchor;
		ActiveManager->DispatchSelected(GuardCmd);

		FPetCommand StopOn;
		StopOn.Kind = EPetCommandKind::SetStop;
		StopOn.bEnabled = true;
		ActiveManager->DispatchSelected(StopOn);

		ABaseEnemyCharacter* NearbyEnemy = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(180.f, 120.f, 0.f), SpawnedTestActors, 5000.f);
		FActorSpawnParameters TargetParams;
		TargetParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APetTestInteractionTarget* Target = ActiveWorld->SpawnActor<APetTestInteractionTarget>(
			APetTestInteractionTarget::StaticClass(), GuardAnchor + FVector(ReturnRadius + 250.f, 0.f, 0.f), FRotator::ZeroRotator, TargetParams);
		if (!NearbyEnemy || !Target)
		{
			return FailAndCleanup(TEXT("T07g 근접 적 또는 시험 상호작용 대상 스폰 실패"));
		}
		SpawnedTestActors.Add(Target);
		Target->SetInteractionRangeCm(150.f);
		Target->SetAutoCompleteDelay(0.25f);
		Target->SetCancellableAfterStart(true);

		P07HealthSnapshot = Stat->GetCurrentHealth();
		bP07FlagA = false;
		P07TokenSnapshot = Target->GetLifetimeToken();

		FPetCommand InteractCmd;
		InteractCmd.Kind = EPetCommandKind::Interact;
		InteractCmd.InteractionTarget = Target;
		InteractCmd.InteractionLifetime = Target->GetLifetimeToken();
		const auto Res = ActiveManager->DispatchSelected(InteractCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07g Guard 경계 외부 InteractTarget 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 0: D06 경계 우회 접근·피격 반영·자율전투/자동스킬 0 감시 및 1회 완료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: 접근·실행 중 자동 스킬/자율 발사 권한 0 감시, 접근 중 피격 정상 적용, 1회 완료 및 D05 보존 확인
	if (ScenarioStep == 1)
	{
		if (ObservedSkillCastCount != 0 || Combat->HasNormalAttackAuthority())
		{
			return FailAndCleanup(TEXT("T07g 직접 상호작용 중 자동 스킬 또는 자율 공격 발사 권한 발생"));
		}

		if (!bP07FlagA && AI.GetActiveExecutionKey().Action == EPetAIAction::Approaching
			&& AI.GetActiveExecutionKey().ApproachPurpose == EPetAIApproachPurpose::Interaction)
		{
			ABaseEnemyCharacter* NearbyEnemy = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;
			const float AppliedDamage = Pet.TakeDamage(15.f, FDamageEvent(), nullptr, NearbyEnemy);
			if (AppliedDamage <= 0.f || Stat->GetCurrentHealth() >= P07HealthSnapshot)
			{
				return FailAndCleanup(TEXT("T07g 상호작용 접근 중 피격 피해가 정상 반영되지 않음"));
			}
			bP07FlagA = true;
		}

		const bool bDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bDone)
		{
			return {};
		}

		APetTestInteractionTarget* Target = SpawnedTestActors.IsValidIndex(1) ? Cast<APetTestInteractionTarget>(SpawnedTestActors[1].Get()) : nullptr;
		if (!bP07FlagA || !Target || Target->GetStartSuccessCount() != 1 || Target->HasActiveReservation())
		{
			return FailAndCleanup(TEXT("T07g 접근 피격, 1회 시작/완료 또는 예약 해제 검증 실패"));
		}
		if (Pet.GetCommandState().Tactic != EPetTactic::Guard
			|| !Pet.GetCommandState().GuardLocation.IsSet()
			|| !Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T07g D05 완료 후 기존 Guard+Stop 설정이 보존되지 않음"));
		}

		UE_LOG(LogTemp, Display, TEXT("[T07g_DirectInteractionPriority] 완료 Order=%llu Token=%llu 시작=%d 자동스킬=%d"),
			RecallOrderSequence, P07TokenSnapshot, Target->GetStartSuccessCount(), ObservedSkillCastCount);
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07g D06 경계 우회·접근 피격 정상 반영·자율 공격/자동 스킬 0·1회 완료·D05 Guard+Stop 보존 통과");
		LiveDetail = TEXT("모든 T07g 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickInteractionCancellationScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	APetCompanionCharacter* Pet2 = SecondaryPet.Get();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Pet2))
	{
		return FailAndCleanup(TEXT("T07h 시험 컨텍스트 또는 2번째 Pet 무효"));
	}

	auto IssueInteractToSlot = [ActiveManager](int32 Slot, APetTestInteractionTarget* Target) -> FPetCommandResult
	{
		ActiveManager->SelectPetSlot(Slot);
		FPetCommand Cmd;
		Cmd.Kind = EPetCommandKind::Interact;
		Cmd.InteractionTarget = Target;
		Cmd.InteractionLifetime = Target->GetLifetimeToken();
		const auto Res = ActiveManager->DispatchSelected(Cmd);
		return Res.Num() == 1 ? Res[0].Result : FPetCommandResult{};
	};

	// 단계 0: 2마리 Pet 배치 + 원거리 시험 대상 스폰 → Pet1 접근 시작(접근 중 대체 예약 해제 검증)
	if (ScenarioStep == 0)
	{
		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& R) { RecallResults.Append(R); });
		SecondPetResultHandle = Pet2->OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& R) { SecondaryResults.Append(R); });

		ActiveManager->SelectAllPetSlots();
		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand StopOn;
		StopOn.Kind = EPetCommandKind::SetStop;
		StopOn.bEnabled = true;
		ActiveManager->DispatchSelected(StopOn);

		Owner->SetActorLocation(FVector(-400.f, 0.f, 100.f));
		Pet.SetActorLocation(FVector(-300.f, -80.f, 100.f));
		Pet2->SetActorLocation(FVector(-300.f, 80.f, 100.f));

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APetTestInteractionTarget* Target = ActiveWorld->SpawnActor<APetTestInteractionTarget>(
			APetTestInteractionTarget::StaticClass(), FVector(350.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
		if (!Target)
		{
			return FailAndCleanup(TEXT("T07h 시험 대상 스폰 실패"));
		}
		SpawnedTestActors.Add(Target);
		Target->SetInteractionRangeCm(160.f);
		Target->SetCancellableAfterStart(true);
		Target->SetAutoCompleteDelay(0.f);
		Target->SetAutoCompleteSynchronously(false);

		const FPetCommandResult Res = IssueInteractToSlot(1, Target);
		if (Res.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07h 접근 대체용 InteractTarget 수락 실패"));
		}
		RecallOrderSequence = Res.OrderSequence;
		LiveDetail = TEXT("단계 0: Pet1 접근 중 Recall 대체 → 예약 해제 대기");
		++ScenarioStep;
		return {};
	}

	APetTestInteractionTarget* Target = SpawnedTestActors.IsValidIndex(0) ? Cast<APetTestInteractionTarget>(SpawnedTestActors[0].Get()) : nullptr;
	if (!Target)
	{
		return FailAndCleanup(TEXT("T07h 시험 대상 참조 무효"));
	}

	// 단계 1: 접근 중 Recall로 대체 → 예약 해제 확인 → 취소 가능 시작 진입용 재발령
	if (ScenarioStep == 1)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Approaching
			|| AI.GetActiveExecutionKey().ApproachPurpose != EPetAIApproachPurpose::Interaction
			|| !Target->HasActiveReservation())
		{
			return {};
		}

		ActiveManager->SelectPetSlot(1);
		FPetCommand RecallCmd;
		RecallCmd.Kind = EPetCommandKind::Recall;
		ActiveManager->DispatchSelected(RecallCmd);
		if (Target->HasActiveReservation())
		{
			return FailAndCleanup(TEXT("T07h 접근 대체 직후 예약이 해제되지 않음"));
		}

		// Pet1을 대상 인근으로 이동 후 취소 가능 실행 시작 검증
		Pet.SetActorLocation(Target->GetActorLocation() + FVector(-70.f, 0.f, 0.f));
		const FPetCommandResult Res = IssueInteractToSlot(1, Target);
		if (Res.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07h 취소 가능 시작 수락 실패"));
		}
		RecallOrderSequence = Res.OrderSequence;
		LiveDetail = TEXT("단계 1: 취소 가능 Interacting 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: 취소 가능 실행 확인 후 취소 → 취소 확인·예약 해제 검증 → 취소 불가 시작 발령
	if (ScenarioStep == 2)
	{
		if (!Target->IsExecutionInProgress() || AI.GetActiveExecutionKey().Action != EPetAIAction::Interacting)
		{
			return {};
		}

		ActiveManager->SelectPetSlot(1);
		FPetCommand CancelCmd;
		CancelCmd.Kind = EPetCommandKind::SetStop;
		CancelCmd.bEnabled = true;
		ActiveManager->DispatchSelected(CancelCmd);
		if (Target->IsExecutionInProgress() || Target->HasActiveReservation() || Target->GetCancelSuccessCount() != 1)
		{
			return FailAndCleanup(TEXT("T07h 취소 가능 구간 취소 확인 또는 예약 해제 실패"));
		}

		// 취소 불가 보호 구간 시작
		Target->SetCancellableAfterStart(false);
		const FPetCommandResult Res = IssueInteractToSlot(1, Target);
		if (Res.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07h 취소 불가 시작 수락 실패"));
		}
		RecallOrderSequence = Res.OrderSequence;
		LiveDetail = TEXT("단계 2: 취소 불가 CommittedInteraction 진입 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: CommittedInteraction 중 Recall 보류 → Pet1 Downed(예약 유지) → Pet2 거부 확인
	if (ScenarioStep == 3)
	{
		if (!Target->IsExecutionInProgress()
			|| !Pet.GetCommandState().Active.IsSet()
			|| Pet.GetCommandState().Active->Stage != EPetCommandStage::CommittedInteraction)
		{
			return {};
		}

		P07ExecIdSnapshot = Target->GetActiveExecutionId();
		P07TokenSnapshot = Target->GetLifetimeToken();

		ActiveManager->SelectPetSlot(1);
		FPetCommand DeferredRecall;
		DeferredRecall.Kind = EPetCommandKind::Recall;
		const auto DefRes = ActiveManager->DispatchSelected(DeferredRecall);
		if (DefRes.Num() != 1 || DefRes[0].Result.Outcome != EPetCommandOutcome::Deferred)
		{
			return FailAndCleanup(TEXT("T07h 취소 불가 구간 중 Recall이 Deferred되지 않음"));
		}

		// Pet1 Downed: Pet1 권한은 즉시 회수, 대상 예약은 유지
		Pet.TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
		if (Pet.IsPetAlive() || AI.GetActiveInteractionExecutionId() != 0
			|| !Target->HasActiveReservation() || !Target->IsExecutionInProgress())
		{
			return FailAndCleanup(TEXT("T07h Downed 시 Pet 권한 회수 또는 대상 예약 유지 조건 위반"));
		}

		// Pet2 접근·예약 시도 → 거부(Failed) 대기
		const FPetCommandResult Pet2Denied = IssueInteractToSlot(2, Target);
		if (Pet2Denied.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07h Pet2 예약 시도 명령 수락 실패"));
		}
		SecondaryOrderSequence = Pet2Denied.OrderSequence;
		LiveDetail = TEXT("단계 3: 예약 점유 중 Pet2 거부 확인 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 4: Pet2 거부 확인 → 대상 실제 종료(예약 1회 해제 + 지연 콜백) → Pet2 재시도 성공 대기
	if (ScenarioStep == 4)
	{
		const bool bPet2Failed = SecondaryResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Failed;
		});
		if (!bPet2Failed)
		{
			return {};
		}
		if (Target->GetReserveDeniedCount() < 1)
		{
			return FailAndCleanup(TEXT("T07h 대상 예약 거부 카운트 미증가"));
		}

		const int32 ReleasesBefore = Target->GetReservationReleaseCount();
		if (!Target->CompleteActiveExecution(EPetInteractionResultKind::Succeeded, EPetCommandReason::None)
			|| Target->HasActiveReservation()
			|| Target->GetReservationReleaseCount() != ReleasesBefore + 1)
		{
			return FailAndCleanup(TEXT("T07h 대상 실제 종료 및 예약 1회 해제 실패"));
		}

		// 구 실행 ID 지연 콜백 주입 → Pet2 무영향
		Target->InjectLateCallback(P07ExecIdSnapshot, P07TokenSnapshot, Pet.GetPetInstanceId(), EPetInteractionResultKind::Succeeded);

		// 이제 Pet2가 실제 Nav 접근 후 상호작용 완료
		Target->SetAutoCompleteDelay(0.15f);
		const FPetCommandResult Pet2Ok = IssueInteractToSlot(2, Target);
		if (Pet2Ok.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07h 실제 종료 후 Pet2 재시도 수락 실패"));
		}
		SecondaryOrderSequence = Pet2Ok.OrderSequence;
		LiveDetail = TEXT("단계 4: 실제 종료 후 Pet2 접근·상호작용 완료 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 5)
	{
		const bool bPet2Done = SecondaryResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bPet2Done)
		{
			return {};
		}
		if (Target->HasActiveReservation() || !Pet2->GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T07h Pet2 완료 후 예약 잔류 또는 Stop 보존 실패"));
		}

		UE_LOG(LogTemp, Display, TEXT("[T07h_InteractionCancellation] 완료 시작=%d 취소=%d 거부=%d 해제=%d Pet2Seq=%llu"),
			Target->GetStartSuccessCount(), Target->GetCancelSuccessCount(),
			Target->GetReserveDeniedCount(), Target->GetReservationReleaseCount(), SecondaryOrderSequence);
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07h 접근 대체·취소 가능/불가 보호·Downed 예약 유지·실제 종료 후 2번 Pet 성공 통과");
		LiveDetail = TEXT("모든 T07h 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickSkillGuardInteractCrossoverScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	UPetCombatComponent* Combat = Pet.GetCombatComponent();
	if (!IsValid(ActiveWorld) || !IsValid(Owner) || !IsValid(ActiveManager) || !IsValid(Combat) || !PilotData.IsValid())
	{
		return FailAndCleanup(TEXT("T07i 시험 컨텍스트 무효"));
	}

	const float ReturnRadius = PilotData->ReturnSettings.ReturnStartRadius;
	const FVector GuardAnchor(-500.f, 0.f, 100.f);

	// 단계 0: Guard+Stop, 지연 스킬(0.45s, 900cm)과 단거리 스킬(0.2s, 260cm) 준비
	if (ScenarioStep == 0)
	{
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		ActiveManager->SelectPetSlot(1);
		UPetActiveSkillDataAsset* DelayedSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P07_T07i_Delayed"), 0.45f, 0.15f, 900.f, KeptSkillFixtures);
		UPetActiveSkillDataAsset* ShortSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P07_T07i_Short"), 0.2f, 0.15f, 260.f, KeptSkillFixtures);
		if (!DelayedSkill || !ShortSkill)
		{
			return FailAndCleanup(TEXT("T07i 스킬 복제 실패"));
		}

		RecallResultHandle = Pet.OnPetCommandResults.AddLambda([this](const TArray<FPetCommandResult>& R) { RecallResults.Append(R); });
		SkillCastResultHandle = Combat->OnActiveSkillCastEnded.AddLambda([this](const FPetActiveSkillCastResult& R)
		{
			++ObservedSkillCastCount;
			LastObservedCastSkillId = R.SkillId;
		});

		Owner->SetActorLocation(GuardAnchor);
		Pet.SetActorLocation(GuardAnchor);

		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		AutoOff.bEnabled = false;
		ActiveManager->DispatchSelected(AutoOff);

		FPetCommand GuardCmd;
		GuardCmd.Kind = EPetCommandKind::SetTactic;
		GuardCmd.Tactic = EPetTactic::Guard;
		GuardCmd.GuardLocation = GuardAnchor;
		ActiveManager->DispatchSelected(GuardCmd);

		FPetCommand StopOn;
		StopOn.Kind = EPetCommandKind::SetStop;
		StopOn.bEnabled = true;
		ActiveManager->DispatchSelected(StopOn);

		Combat->SetActiveSkillOverride(DelayedSkill, TEXT("T07i_Delayed"));
		LiveDetail = TEXT("단계 0: T07i 지연 스킬 로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 1: Guard+Stop 시전 시작 → 시전 중 InteractTarget 발령(Deferred + D02 Follow 전환 억제)
	if (ScenarioStep == 1)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P07_T07i_Delayed"))
		{
			return {};
		}

		ABaseEnemyCharacter* EnemySkill = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(300.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		FActorSpawnParameters TParams;
		TParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		APetTestInteractionTarget* Target = ActiveWorld->SpawnActor<APetTestInteractionTarget>(
			APetTestInteractionTarget::StaticClass(), GuardAnchor + FVector(120.f, 120.f, 0.f), FRotator::ZeroRotator, TParams);
		if (!EnemySkill || !Target)
		{
			return FailAndCleanup(TEXT("T07i 적 또는 시험 대상 스폰 실패"));
		}
		SpawnedTestActors.Add(Target);
		Target->SetInteractionRangeCm(160.f);
		Target->SetAutoCompleteSynchronously(true);

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(EnemySkill);
		SkillCmd.SkillId = TEXT("P07_T07i_Delayed");
		const auto Res = ActiveManager->DispatchSelected(SkillCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07i 보호 시전 스킬 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 1: Casting 진입 후 InteractTarget 보류 발령 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 2: Casting 진입 시 InteractTarget 보류 발령
	if (ScenarioStep == 2)
	{
		if (AI.GetActiveExecutionKey().Action != EPetAIAction::Casting || !Combat->IsCastingActiveSkill())
		{
			return {};
		}

		APetTestInteractionTarget* Target = SpawnedTestActors.IsValidIndex(1) ? Cast<APetTestInteractionTarget>(SpawnedTestActors[1].Get()) : nullptr;
		if (!Target)
		{
			return FailAndCleanup(TEXT("T07i 시험 대상 참조 무효"));
		}

		FPetCommand InteractCmd;
		InteractCmd.Kind = EPetCommandKind::Interact;
		InteractCmd.InteractionTarget = Target;
		InteractCmd.InteractionLifetime = Target->GetLifetimeToken();
		const auto Res = ActiveManager->DispatchSelected(InteractCmd);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Deferred)
		{
			return FailAndCleanup(TEXT("T07i 시전 중 InteractTarget이 Deferred로 보류되지 않음"));
		}
		SecondaryOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 2: 시전 완료 후 보류 InteractTarget 완료 및 Guard+Stop 보존 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 3: 보류 InteractTarget 완료 및 D02 억제(Guard+Stop 보존) 확인 → 스킬 접근 실패(D07) 준비
	if (ScenarioStep == 3)
	{
		const bool bInteractDone = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Completed;
		});
		if (!bInteractDone)
		{
			return {};
		}
		if (Pet.GetCommandState().Tactic != EPetTactic::Guard || !Pet.GetCommandState().bStop)
		{
			return FailAndCleanup(TEXT("T07i 보류 InteractTarget 완료 후 D02 억제 또는 Guard+Stop 보존 실패"));
		}

		// 단거리 스킬로 전환 후 전투 허용 Guard(!bStop)에서 경계 외부 적 스킬 접근 실패(D07 Guard 보존) 검증
		FPetCommand StopOff;
		StopOff.Kind = EPetCommandKind::SetStop;
		StopOff.bEnabled = false;
		ActiveManager->DispatchSelected(StopOff);

		Combat->SetActiveSkillOverride(KeptSkillFixtures[1].Get(), TEXT("T07i_Short"));
		LiveDetail = TEXT("단계 3: D07 접근 실패용 단거리 스킬 로드·쿨다운 만료 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 4: 단거리 스킬 접근 실패(PathFailed, Guard 보존) 발령
	if (ScenarioStep == 4)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P07_T07i_Short")
			|| Combat->GetActiveSkillCooldownRemaining() > 0.f)
		{
			return {};
		}

		ABaseEnemyCharacter* OutsideEnemy = SpawnPIECombatEnemy(ActiveWorld, GuardAnchor + FVector(ReturnRadius + 600.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!OutsideEnemy)
		{
			return FailAndCleanup(TEXT("T07i 외부 적 스폰 실패"));
		}

		FPetCommand FailSkill;
		FailSkill.Kind = EPetCommandKind::EnemySkill;
		FailSkill.Enemy = FCombatTargetRef::Capture(OutsideEnemy);
		FailSkill.SkillId = TEXT("P07_T07i_Short");
		const auto Res = ActiveManager->DispatchSelected(FailSkill);
		if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07i D07 스킬 수락 실패"));
		}
		RecallOrderSequence = Res[0].Result.OrderSequence;
		LiveDetail = TEXT("단계 4: D07 스킬 PathFailed 및 Guard 보존 확인 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 5: D07 확인 후 지연 스킬로 복귀하여 스킬 중 무효화된 기존 Attack 재개 실패(TargetLost) 검증 준비
	if (ScenarioStep == 5)
	{
		const bool bPathFailed = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == RecallOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::PathFailed;
		});
		if (!bPathFailed)
		{
			return {};
		}
		if (Pet.GetCommandState().Tactic != EPetTactic::Guard || !Pet.GetCommandState().GuardLocation.IsSet())
		{
			return FailAndCleanup(TEXT("T07i D07 스킬 실패 후 Guard 보존 위반"));
		}

		FPetCommand StopOn;
		StopOn.Kind = EPetCommandKind::SetStop;
		StopOn.bEnabled = true;
		ActiveManager->DispatchSelected(StopOn);

		Combat->SetActiveSkillOverride(KeptSkillFixtures[0].Get(), TEXT("T07i_Delayed_Resume"));
		LiveDetail = TEXT("단계 5: D08 무효 공격 재개 검증용 지연 스킬 재로드 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 6: AttackTarget(EnemyInvalid) 발령 → 즉시 EnemySkill(EnemySkill) 발령
	if (ScenarioStep == 6)
	{
		const UPetActiveSkillDataAsset* Eff = Combat->GetEffectiveActiveSkill();
		if (Combat->IsActiveSkillLoading() || !Eff || Eff->SkillId != TEXT("P07_T07i_Delayed")
			|| Combat->GetActiveSkillCooldownRemaining() > 0.f)
		{
			return {};
		}

		ABaseEnemyCharacter* EnemySkill = SpawnedTestActors.IsValidIndex(0) ? Cast<ABaseEnemyCharacter>(SpawnedTestActors[0].Get()) : nullptr;
		ABaseEnemyCharacter* EnemyInvalid = SpawnPIECombatEnemy(ActiveWorld, Pet.GetActorLocation() + FVector(240.f, -120.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemySkill || !EnemyInvalid)
		{
			return FailAndCleanup(TEXT("T07i 재개 검증 적 스폰 실패"));
		}

		FPetCommand AttackInvalid;
		AttackInvalid.Kind = EPetCommandKind::Attack;
		AttackInvalid.Enemy = FCombatTargetRef::Capture(EnemyInvalid);
		const auto AtkRes = ActiveManager->DispatchSelected(AttackInvalid);
		if (AtkRes.Num() != 1 || AtkRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07i 선행 AttackTarget 수락 실패"));
		}
		SecondaryOrderSequence = AtkRes[0].Result.OrderSequence;

		FPetCommand SkillCmd;
		SkillCmd.Kind = EPetCommandKind::EnemySkill;
		SkillCmd.Enemy = FCombatTargetRef::Capture(EnemySkill);
		SkillCmd.SkillId = TEXT("P07_T07i_Delayed");
		const auto SkillRes = ActiveManager->DispatchSelected(SkillCmd);
		if (SkillRes.Num() != 1 || SkillRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T07i 중단용 EnemySkill 수락 실패"));
		}
		RecallOrderSequence = SkillRes[0].Result.OrderSequence;
		bP07FlagA = false;
		LiveDetail = TEXT("단계 6: 시전 중 선행 공격 대상 무효화 → 재개 시 TargetLost 대기");
		++ScenarioStep;
		return {};
	}

	// 단계 7: 시전 진입 시 EnemyInvalid 비활성화 → 스킬 완료 후 선행 Attack TargetLost 확인
	if (ScenarioStep == 7)
	{
		if (!bP07FlagA && AI.GetActiveExecutionKey().Action == EPetAIAction::Casting)
		{
			if (ABaseEnemyCharacter* EnemyInvalid = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get()))
			{
				EnemyInvalid->DeactivateActor_Implementation();
			}
			bP07FlagA = true;
		}

		const bool bResumeTargetLost = RecallResults.ContainsByPredicate([this](const FPetCommandResult& R)
		{
			return R.OrderSequence == SecondaryOrderSequence && R.Outcome == EPetCommandOutcome::Failed && R.Reason == EPetCommandReason::TargetLost;
		});
		if (!bResumeTargetLost)
		{
			return {};
		}

		UE_LOG(LogTemp, Display, TEXT("[T07i_SkillGuardInteractCrossover] 완료 SkillSeq=%llu InvalidAttackSeq=%llu 시전=%d"),
			RecallOrderSequence, SecondaryOrderSequence, ObservedSkillCastCount);
		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T07i 시전 중 Interact 보류·D02 억제·D07 Guard 보존·무효 공격 재개 TargetLost 통과");
		LiveDetail = TEXT("모든 T07i 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

bool FPetAITestAssetBuilder::CreateAndSaveP07TestAssets(FString& OutError)
{
	const TCHAR* TreePackageName = TEXT("/Game/AI/Pet/ST_PetCommand");
	const TCHAR* TreeObjectPath = TEXT("/Game/AI/Pet/ST_PetCommand.ST_PetCommand");
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!IsValid(Pilot) || !Pilot->UsesStateTreeExecutor())
	{
		OutError = TEXT("P07 Pilot DA 미준비");
		return false;
	}

	UWorld* TestWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	if (!IsValid(TestWorld) || !TestWorld->PersistentLevel)
	{
		OutError = TEXT("P07 시험 레벨(L_PetCommands) 로드 실패");
		return false;
	}

	// 1. /Game/AI/Pet/ST_PetCommand를 Interacting Leaf 포함 구조로 재컴파일·저장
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

	// 2. L_PetCommands에 P07 FunctionalTest 액터 7종 및 APetTestInteractionTarget 픽스처 배치 (P03–P06 보존)
	struct FP07ActorSpec
	{
		FName Name;
		FName Scenario;
		FVector Location;
		float TimeLimit;
	};
	const FP07ActorSpec Specs[] = {
		{ TEXT("FT_PetCommands_T07a_DirectAttackTactics"), DirectAttackTacticsScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07b_GuardDirectAttackBatch"), GuardDirectAttackBatchScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07d_RecallReplacementAndSkill"), RecallReplacementAndSkillScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07e_AttackDuringAutoReturn"), AttackDuringAutoReturnScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07g_DirectInteractionPriority"), DirectInteractionPriorityScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07h_InteractionCancellation"), InteractionCancellationScenarioId, FVector(0., 0., 120.), 35.f },
		{ TEXT("FT_PetCommands_T07i_SkillGuardInteractCrossover"), SkillGuardInteractCrossoverScenarioId, FVector(0., 0., 120.), 35.f }
	};

	bool bLevelModified = false;
	for (const FP07ActorSpec& Spec : Specs)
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
			OutError = FString::Printf(TEXT("P07 FunctionalTest 배치 실패: %s"), *Spec.Name.ToString());
			return false;
		}
		Test->SetActorLabel(Spec.Name.ToString());
		Test->TestLabel = Spec.Name.ToString();
		Test->ScenarioId = Spec.Scenario;
		Test->PilotPetDataAsset = Pilot;
		Test->TimeLimit = Spec.TimeLimit;
		bLevelModified = true;
	}

	if (!FindObject<APetTestInteractionTarget>(TestWorld->PersistentLevel, FixtureP07InteractionTargetLabel))
	{
		FActorSpawnParameters FixtureParams;
		FixtureParams.Name = FixtureP07InteractionTargetLabel;
		FixtureParams.OverrideLevel = TestWorld->PersistentLevel;
		APetTestInteractionTarget* PlacedTarget = TestWorld->SpawnActor<APetTestInteractionTarget>(
			APetTestInteractionTarget::StaticClass(), FVector(500., 500., 100.), FRotator::ZeroRotator, FixtureParams);
		if (!PlacedTarget)
		{
			OutError = TEXT("P07 APetTestInteractionTarget 픽스처 배치 실패");
			return false;
		}
		PlacedTarget->SetActorLabel(FixtureP07InteractionTargetLabel);
		PlacedTarget->InteractionRangeCm = 150.f;
		bLevelModified = true;
	}

	if (bLevelModified && !SaveAssetPackage(TestWorld->GetOutermost(), TestWorld, OutError))
	{
		return false;
	}

	UE_LOG(LogTemp, Display, TEXT("[FPetAITestAssetBuilder] P07 ST_PetCommand 재컴파일(Interacting 포함) 및 L_PetCommands 배치 완료 (레벨변경=%d)"), bLevelModified ? 1 : 0);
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

class FVerifyPetQ01PIEGuards final : public IAutomationLatentCommand
{
public:
	explicit FVerifyPetQ01PIEGuards(FAutomationTestBase& InTest) : Test(InTest)
	{
	}

	bool Update() override
	{
		UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
		FString Reason;
		if (!World || CheckScenarioPreparation(World, IdleDownedScenarioId, nullptr, Reason) != EScenarioPreparation::Ready)
		{
			if (FPlatformTime::Seconds() - StartedAt < 15.0)
			{
				return false;
			}
			Test.AddError(FString::Printf(TEXT("Q01 guard PIE 준비 제한 시간 초과: %s"), *Reason));
			return true;
		}

		if (!bCheckedStart)
		{
			if (!CheckStartGuards(*World))
			{
				return true;
			}
			bCheckedStart = true;
			AbortFrame = GFrameNumber;
			return false;
		}
		if (GFrameNumber - AbortFrame < 3)
		{
			return false;
		}

		Test.TestEqual(TEXT("중단 후 시험 Pawn 잔류 없음"), CountPawns(*World), InitialPawnCount);
		CheckCleanupGuard(*World);
		return true;
	}

private:
	bool CheckStartGuards(UWorld& World)
	{
		FString Reason;
		UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
		Test.TestTrue(TEXT("일반 Editor 월드 거부"),
			CheckScenarioPreparation(EditorWorld, IdleDownedScenarioId, nullptr, Reason) == EScenarioPreparation::Rejected);
		Test.TestNull(TEXT("미배치 ScenarioId 거부"), FindScenarioActor(World, NAME_None, Reason));
		const APetCommandsFunctionalTest* ReturnActor = FindScenarioActor(World, ReturnScenarioId, Reason);
		const APetCommandsFunctionalTest* IdleActor = FindScenarioActor(World, IdleDownedScenarioId, Reason);
		if (!Test.TestNotNull(TEXT("Return 액터"), ReturnActor) || !Test.TestNotNull(TEXT("T03b 액터"), IdleActor))
		{
			return false;
		}
		Test.TestTrue(TEXT("다른 액터의 지정 시나리오 실행 거부"),
			CheckScenarioPreparation(&World, IdleDownedScenarioId, ReturnActor, Reason) == EScenarioPreparation::Rejected);

		// PIE 복제 월드에서만 중복 액터와 Terrain 라벨 누락을 만들고 원래 상태를 복원
		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		Params.OverrideLevel = World.PersistentLevel;
		APetCommandsFunctionalTest* Duplicate = World.SpawnActor<APetCommandsFunctionalTest>(Params);
		if (!Test.TestNotNull(TEXT("임시 중복 액터"), Duplicate))
		{
			return false;
		}
		Duplicate->ScenarioId = IdleDownedScenarioId;
		Test.TestNull(TEXT("중복 ScenarioId 거부"), FindScenarioActor(World, IdleDownedScenarioId, Reason));
		Test.TestTrue(TEXT("임시 중복 액터 제거"), Duplicate->Destroy());

		AActor* IslandB = FindUniqueFixtureActor(World, FixtureIslandBLabel);
		const APetCommandsFunctionalTest* TerrainActor = FindScenarioActor(World, TerrainScenarioId, Reason);
		if (!Test.TestNotNull(TEXT("Terrain IslandB"), IslandB) || !Test.TestNotNull(TEXT("Terrain 액터"), TerrainActor))
		{
			return false;
		}
		const FString OriginalLabel = IslandB->GetActorLabel();
		IslandB->SetActorLabel(TEXT("Q01_TransientMissingIslandB"), false);
		FPetAIWorldScenarioRunner MissingTerrain;
		MissingTerrain.BeginAttempt(TerrainScenarioId, TerrainActor->TimeLimit);
		const bool bTerrainStarted = MissingTerrain.StartScenario(&World, TerrainActor->PilotPetDataAsset.LoadSynchronous(),
			TerrainActor->GetActorLocation(), Reason);
		IslandB->SetActorLabel(OriginalLabel, false);
		Test.TestFalse(TEXT("Terrain 라벨 누락으로 시나리오 실행 거부"), bTerrainStarted);
		Test.TestTrue(TEXT("Terrain 오류에 누락된 라벨 포함"), Reason.Contains(FixtureIslandBLabel));
		Test.TestTrue(TEXT("Terrain 전제조건 실패 후 정리 안전"), MissingTerrain.Cleanup());

		// 스폰 요청 직후 중단하여 이전 콜백의 쓰기 대상과 소유 액터 회수 확인
		InitialPawnCount = CountPawns(World);
		FPetAIWorldScenarioRunner Interrupted;
		Interrupted.BeginAttempt(IdleDownedScenarioId, IdleActor->TimeLimit);
		if (!Test.TestTrue(TEXT("중단 재현용 시나리오 시작"), Interrupted.StartScenario(&World,
			IdleActor->PilotPetDataAsset.LoadSynchronous(), IdleActor->GetActorLocation(), Reason)))
		{
			Test.AddInfo(Reason);
			return false;
		}
		const FGuid InterruptedId = Interrupted.GetExecutionId();
		const TWeakPtr<FPetAIWorldScenarioRunner::FSpawnCompletion> ClosedSpawn = Interrupted.PendingSpawn;
		Test.TestTrue(TEXT("중단 전 비동기 완료 저장소 존재"), ClosedSpawn.IsValid());
		Test.TestTrue(TEXT("중단 정리 성공"), Interrupted.AbortScenario(TEXT("Q01 비동기 스폰 직후 중단")).bCleanupSucceeded);
		Test.TestFalse(TEXT("이전 콜백의 완료 저장소 회수"), ClosedSpawn.IsValid());
		Test.TestEqual(TEXT("중단 후에도 실행 ID 보존"), Interrupted.GetExecutionId(), InterruptedId);
		return true;
	}

	void CheckCleanupGuard(UWorld& World)
	{
		// 현재 테스트가 시작한 PIE에서만 Nav를 정리하며 이후 시나리오는 Nav를 사용하지 않음
		World.SetNavigationSystem(nullptr);
		FString Reason;
		Test.TestTrue(TEXT("NavData 없는 PIE는 준비 대기"),
			CheckScenarioPreparation(&World, ReturnScenarioId, nullptr, Reason) == EScenarioPreparation::Waiting);
		Test.TestTrue(TEXT("Nav 준비 부족 원인 보존"), Reason.Contains(TEXT("NavData")));
		const APetCommandsFunctionalTest* IdleActor = FindScenarioActor(World, IdleDownedScenarioId, Reason);
		if (!Test.TestNotNull(TEXT("정리 재현용 T03b 액터"), IdleActor))
		{
			return;
		}

		FPetAIWorldScenarioRunner Runner;
		Runner.BeginAttempt(IdleDownedScenarioId, IdleActor->TimeLimit);
		if (!Test.TestTrue(TEXT("정리 실패 재현용 시나리오 시작"), Runner.StartScenario(&World,
			IdleActor->PilotPetDataAsset.LoadSynchronous(), IdleActor->GetActorLocation(), Reason)))
		{
			Test.AddInfo(Reason);
			return;
		}
		// 엔진 액터 제거를 고의로 망가뜨리지 않고 첫 정리 실패 결과만 주입
		Runner.bLastCleanupSucceeded = false;
		Test.TestFalse(TEXT("실패 주입이 실제 Cleanup 반환값에 반영됨"), Runner.Cleanup());
		Test.TestFalse(TEXT("재호출이 첫 정리 실패를 덮지 않음"), Runner.Cleanup());
		Runner.ResetStatus();
		Test.TestFalse(TEXT("Reset이 첫 정리 실패를 덮지 않음"), Runner.GetStatus().bCleanupSucceeded);
		Runner.BeginAttempt(IdleDownedScenarioId, IdleActor->TimeLimit);
		Test.TestFalse(TEXT("정리 실패한 같은 PIE에서 새로운 실행 차단"), Runner.StartScenario(&World,
			IdleActor->PilotPetDataAsset.LoadSynchronous(), IdleActor->GetActorLocation(), Reason));
		Test.TestTrue(TEXT("실행 차단 원인이 정리 실패"), Reason.Contains(TEXT("정리가 실패")));
		Test.TestEqual(TEXT("차단된 시도에서 새 Pawn 생성 없음"), CountPawns(World), InitialPawnCount);
	}

	static int32 CountPawns(UWorld& World)
	{
		int32 Count = 0;
		for (TActorIterator<APawn> It(&World); It; ++It)
		{
			++Count;
		}
		return Count;
	}

	FAutomationTestBase& Test;
	double StartedAt = FPlatformTime::Seconds();
	uint64 AbortFrame = 0;
	int32 InitialPawnCount = 0;
	bool bCheckedStart = false;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetQ05RunnerStateContractTest,
	"BornToEndure.PetAI.Q05.RunnerStateContract", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetQ05RunnerStateContractTest::RunTest(const FString& Parameters)
{
	struct FStateCase
	{
		EPetAIScenarioStage Stage;
		EScenarioState Expected;
		bool bTerminal;
		bool bFailure;
		bool bActive;
	};
	constexpr FStateCase Cases[] = {
		{ EPetAIScenarioStage::Waiting, EScenarioState::Waiting, false, false, false },
		{ EPetAIScenarioStage::PreparingPilot, EScenarioState::Active, false, false, true },
		{ EPetAIScenarioStage::VerifyReturn, EScenarioState::Active, false, false, true },
		{ EPetAIScenarioStage::Cleanup, EScenarioState::Active, false, false, true },
		{ EPetAIScenarioStage::Passed, EScenarioState::Passed, true, false, false },
		{ EPetAIScenarioStage::Failed, EScenarioState::Failed, true, true, false },
		{ EPetAIScenarioStage::TimedOut, EScenarioState::TimedOut, true, true, false },
		{ EPetAIScenarioStage::Aborted, EScenarioState::Aborted, true, false, false },
		{ EPetAIScenarioStage::Skipped, EScenarioState::Skipped, true, false, false },
		{ static_cast<EPetAIScenarioStage>(MAX_uint8), EScenarioState::Unknown, false, false, false }
	};

	// 러너 상태를 직접 분류하고 종료·실패 조건과 집계 구분을 검증
	int32 Counts[static_cast<int32>(EScenarioState::Count)] = {};
	for (const FStateCase& Case : Cases)
	{
		const EScenarioState State = ClassifyScenarioStage(Case.Stage);
		const FString Label = FString::Printf(TEXT("Scenario stage %u"), static_cast<uint32>(Case.Stage));
		const bool bFailure = State == EScenarioState::Failed || State == EScenarioState::TimedOut;
		const bool bTerminal = bFailure || State == EScenarioState::Passed
			|| State == EScenarioState::Aborted || State == EScenarioState::Skipped;
		TestEqual(Label + TEXT(" bucket"), static_cast<uint8>(State), static_cast<uint8>(Case.Expected));
		TestEqual(Label + TEXT(" terminal"), bTerminal, Case.bTerminal);
		TestEqual(Label + TEXT(" failure"), bFailure, Case.bFailure);
		TestEqual(Label + TEXT(" active"), State == EScenarioState::Active, Case.bActive);
		++Counts[static_cast<int32>(State)];
	}

	TestEqual(TEXT("Failed remains separate"), Counts[static_cast<int32>(EScenarioState::Failed)], 1);
	TestEqual(TEXT("TimedOut remains separate"), Counts[static_cast<int32>(EScenarioState::TimedOut)], 1);
	TestEqual(TEXT("Unknown remains separate from successful results"), Counts[static_cast<int32>(EScenarioState::Unknown)], 1);
	int32 Total = 0;
	for (const int32 Count : Counts)
	{
		Total += Count;
	}
	TestEqual(TEXT("State buckets cover all inputs"), Total, static_cast<int32>(UE_ARRAY_COUNT(Cases)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetQ01PIEGuardsTest,
	"BornToEndure.PetAI.Q01.PIE.LifecycleGuards", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetQ01PIEGuardsTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("Q01 LifecycleGuards는 PIE가 없는 Editor에서 시작해야 함"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(FPackageName::LongPackageNameToFilename(
		FunctionalTestLevelPackagePath, FPackageName::GetMapPackageExtension())));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FVerifyPetQ01PIEGuards(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP07SetupAssetsTest,
	"BornToEndure.PetAI.P07.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP07SetupAssetsTest::RunTest(const FString& Parameters)
{
	FString Error;
	if (!FPetAITestAssetBuilder::CreateAndSaveP07TestAssets(Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickInputSelectionAndSkillScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APlayerCharacter* PlayerChar = Cast<APlayerCharacter>(OwnerPawn.Get());
	ADefaultPlayerController* PC = P08TestController.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(PlayerChar) || !IsValid(PC) || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("T08a 시험 컨텍스트 무효"));
	}

	APetCompanionCharacter* Pet1 = ActiveManager->GetPetInSlot(1);
	APetCompanionCharacter* Pet2 = ActiveManager->GetPetInSlot(2);
	APetCompanionCharacter* Pet3 = ActiveManager->GetPetInSlot(3);
	APetCompanionCharacter* Pet4 = ActiveManager->GetPetInSlot(4);
	if (!IsValid(Pet1) || !IsValid(Pet2) || !IsValid(Pet3) || !IsValid(Pet4))
	{
		return FailAndCleanup(TEXT("T08a 4슬롯 Pet 확보 실패"));
	}

	if (ScenarioStep == 0)
	{
		for (APetCompanionCharacter* SlotPet : { Pet1, Pet2, Pet3, Pet4 })
		{
			if (!SlotPet->GetCombatComponent() || SlotPet->GetCombatComponent()->IsActiveSkillLoading())
			{
				return {};
			}
		}

		UPlayerHUDWidget* HUD = CreateWidget<UPlayerHUDWidget>(ActiveWorld, UPlayerHUDWidget::StaticClass());
		if (!HUD)
		{
			return FailAndCleanup(TEXT("T08a HUD 생성 실패"));
		}
		P08TestHUD.Reset(HUD);
		FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, HUD);
		HUD->InitializeWidget(PlayerChar);

		UPetActiveSkillDataAsset* CastSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P08_T08a_Skill"), 1.0f, 0.1f, 900.f, KeptSkillFixtures);
		UPetActiveSkillDataAsset* CooldownSkill = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P08_T08a_Skill"), 0.0f, 5.0f, 900.f, KeptSkillFixtures);
		if (!CastSkill || !CooldownSkill)
		{
			return FailAndCleanup(TEXT("T08a 스킬 픽스처 복제 실패"));
		}

		Pet1->GetCombatComponent()->SetActiveSkillOverride(CastSkill, TEXT("T08a_Cast"));
		Pet2->GetCombatComponent()->SetActiveSkillOverride(CastSkill, TEXT("T08a_Downed"));
		Pet3->GetCombatComponent()->SetActiveSkillOverride(CooldownSkill, TEXT("T08a_Cooldown"));
		Pet4->GetCombatComponent()->SetActiveSkillOverride(CastSkill, TEXT("T08a_Ready"));
		LiveDetail = TEXT("단계 0: T08a 4마리 스킬 로드 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 1)
	{
		for (APetCompanionCharacter* SlotPet : { Pet1, Pet2, Pet3, Pet4 })
		{
			const UPetCombatComponent* Combat = SlotPet->GetCombatComponent();
			if (!Combat || Combat->IsActiveSkillLoading() || !Combat->GetEffectiveActiveSkill()
				|| Combat->GetEffectiveActiveSkill()->SkillId != TEXT("P08_T08a_Skill"))
			{
				return {};
			}
		}

		// 대상 생성 후 자율 시전이 슬롯별 수동 발령 조건을 선점하지 않도록 준비
		ActiveManager->SelectAllPetSlots();
		FPetCommand AutoOff;
		AutoOff.Kind = EPetCommandKind::SetAutoSkill;
		const TArray<FPetCommandDispatchResult> AutoOffResults = ActiveManager->DispatchSelected(AutoOff);
		if (AutoOffResults.Num() != 4 || AutoOffResults.ContainsByPredicate([](const FPetCommandDispatchResult& Entry)
		{
			return Entry.Result.Outcome != EPetCommandOutcome::Accepted;
		}))
		{
			return FailAndCleanup(TEXT("T08a 4슬롯 자율 스킬 중지 실패"));
		}

		ABaseEnemyCharacter* Enemy = SpawnPIECombatEnemy(ActiveWorld, Pet1->GetActorLocation() + FVector(300.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		if (!Enemy)
		{
			return FailAndCleanup(TEXT("T08a 적 스폰 실패"));
		}

		// Pet 2 Downed, Pet 3 쿨다운 소진(SkillUnavailable) 준비
		Pet2->TakeDamage(999999.f, FDamageEvent(), nullptr, nullptr);
		if (Pet2->IsPetAlive())
		{
			return FailAndCleanup(TEXT("T08a Pet 2 Downed 전환 실패"));
		}
		if (!Pet3->GetCombatComponent()->TryUseActiveSkill(FCombatTargetRef::Capture(Enemy))
			|| Pet3->GetCombatComponent()->GetActiveSkillCooldownRemaining() <= 0.f)
		{
			return FailAndCleanup(TEXT("T08a Pet 3 쿨다운 소진 실패"));
		}

		if (!PC->TryIssuePetFocusTarget(Enemy).IsSet())
		{
			return FailAndCleanup(TEXT("T08a Focus 지정 실패"));
		}
		if (!PC->HandlePetSelectSlotInput(1))
		{
			return FailAndCleanup(TEXT("T08a 1번 슬롯 선택 실패"));
		}
		const TArray<FPetCommandDispatchResult> FirstRes = PC->HandlePetUseSkillInput();
		if (FirstRes.Num() != 1 || FirstRes[0].SlotNumber != 1 || FirstRes[0].Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("T08a 1번 슬롯 개별 UseSkill 수락 실패"));
		}
		LiveDetail = TEXT("단계 1: Pet 1 Casting 진입 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 2)
	{
		// 유효한 짧은 쿨다운이 끝난 뒤에도 보호 시전 중인 슬롯에서 Deferred 확인
		if (!Pet1->GetCombatComponent()->IsCastingActiveSkill()
			|| Pet1->GetCombatComponent()->GetActiveSkillCooldownRemaining() > 0.f)
		{
			return {};
		}

		if (!PC->HandlePetSelectAllInput() || !ActiveManager->IsAllSlotsSelected())
		{
			return FailAndCleanup(TEXT("T08a 전체 슬롯 선택 실패"));
		}

		const TArray<FPetCommandDispatchResult> MixedRes = PC->HandlePetUseSkillInput();
		if (MixedRes.Num() != 4)
		{
			return FailAndCleanup(FString::Printf(TEXT("T08a 전체 UseSkill 수신자 수 불일치 (%d != 4)"), MixedRes.Num()));
		}

		const auto FindSlotResult = [&MixedRes](int32 Slot) -> const FPetCommandDispatchResult*
		{
			return MixedRes.FindByPredicate([Slot](const FPetCommandDispatchResult& Entry) { return Entry.SlotNumber == Slot; });
		};
		const FPetCommandDispatchResult* R1 = FindSlotResult(1);
		const FPetCommandDispatchResult* R2 = FindSlotResult(2);
		const FPetCommandDispatchResult* R3 = FindSlotResult(3);
		const FPetCommandDispatchResult* R4 = FindSlotResult(4);
		if (!R1 || !R2 || !R3 || !R4
			|| R1->Result.Outcome != EPetCommandOutcome::Deferred
			|| R2->Result.Outcome != EPetCommandOutcome::Rejected || R2->Result.Reason != EPetCommandReason::Downed
			|| R3->Result.Outcome != EPetCommandOutcome::Rejected || R3->Result.Reason != EPetCommandReason::SkillUnavailable
			|| R4->Result.Outcome != EPetCommandOutcome::Accepted)
		{
			FString Details = TEXT("T08a 혼합 UseSkill 결과(Deferred/Downed/SkillUnavailable/Accepted) 불일치");
			for (const FPetCommandDispatchResult& Entry : MixedRes)
			{
				Details += FString::Printf(TEXT(" Slot=%d Outcome=%d Reason=%d"), Entry.SlotNumber,
					static_cast<int32>(Entry.Result.Outcome), static_cast<int32>(Entry.Result.Reason));
			}
			return FailAndCleanup(Details);
		}

		UPlayerHUDWidget* HUD = P08TestHUD.Get();
		const TArray<FPetCommandDispatchResult>& HudRes = HUD->GetLatestCommandResultSnapshots();
		if (HudRes.Num() != 4 || HudRes[0].Result.OrderSequence != MixedRes[0].Result.OrderSequence)
		{
			return FailAndCleanup(TEXT("T08a HUD 명령 결과 스냅샷 불일치"));
		}

		// 빈 슬롯 선택 시 선택 해제 및 0건 발령 확인
		ActiveManager->RemovePet(Pet3);
		if (PC->HandlePetSelectSlotInput(3) || ActiveManager->GetSelectedSlot() != 0 || ActiveManager->IsAllSlotsSelected())
		{
			return FailAndCleanup(TEXT("T08a 빈 슬롯 선택 시 선택 해제 미동작"));
		}
		if (!PC->HandlePetUseSkillInput().IsEmpty())
		{
			return FailAndCleanup(TEXT("T08a 빈 슬롯 선택 후 UseSkill 발령 0건 위반"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T08a 슬롯 1~4/전체/빈 슬롯 및 혼합 UseSkill(Accepted/Deferred/Downed/SkillUnavailable) HUD 일치 통과");
		LiveDetail = TEXT("모든 T08a 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickGuardMarkerLifetimeScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APlayerCharacter* PlayerChar = Cast<APlayerCharacter>(OwnerPawn.Get());
	ADefaultPlayerController* PC = P08TestController.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(PlayerChar) || !IsValid(PC) || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("T08b 시험 컨텍스트 무효"));
	}

	UPlayerHUDWidget* HUD = CreateWidget<UPlayerHUDWidget>(ActiveWorld, UPlayerHUDWidget::StaticClass());
	if (!HUD)
	{
		return FailAndCleanup(TEXT("T08b HUD 생성 실패"));
	}
	P08TestHUD.Reset(HUD);
	FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, HUD);
	HUD->InitializeWidget(PlayerChar);

	const FVector PointA = PlayerChar->GetActorLocation() + FVector(150.f, 0.f, 0.f);
	const FVector PointB = PlayerChar->GetActorLocation() + FVector(-150.f, 150.f, 0.f);
	if (!PC->HandlePetSelectAllInput() || PC->TryIssuePetGuardAtLocation(PointA).Num() != 2)
	{
		return FailAndCleanup(TEXT("T08b 2마리 동일 좌표 Guard 지정 실패"));
	}
	const auto& FirstMarkers = HUD->GetGuardMarkerSnapshots();
	if (FirstMarkers.Num() != 2 || FirstMarkers[0].SlotNumber != 1 || FirstMarkers[1].SlotNumber != 2
		|| FirstMarkers[0].PetId != ActiveManager->GetSlotPetId(1) || FirstMarkers[1].PetId != ActiveManager->GetSlotPetId(2)
		|| !FirstMarkers[0].Location.Equals(FirstMarkers[1].Location, 1.f)
		|| !FirstMarkers[0].Location.Equals(Pet.GetCommandState().GuardLocation.Get(FVector(1.e6f)), 1.f))
	{
		return FailAndCleanup(TEXT("T08b Guard 마커 슬롯·GUID·공통 좌표 불일치"));
	}

	// 좌표 변경 -> HUD 파괴 및 재생성 복원 검증
	if (PC->TryIssuePetGuardAtLocation(PointB).Num() != 2)
	{
		return FailAndCleanup(TEXT("T08b Guard 좌표 변경 실패"));
	}
	const FVector ExpectedCoord = HUD->GetGuardMarkerSnapshots()[0].Location;

	HUD->NativeDestruct();
	if (!HUD->GetGuardMarkerSnapshots().IsEmpty() || ActiveManager->OnPetCommandDispatched.IsBound())
	{
		return FailAndCleanup(TEXT("T08b HUD 파괴 후 마커 또는 델리게이트 잔류"));
	}

	UPlayerHUDWidget* RecreatedHUD = CreateWidget<UPlayerHUDWidget>(ActiveWorld, UPlayerHUDWidget::StaticClass());
	if (!RecreatedHUD)
	{
		return FailAndCleanup(TEXT("T08b 재생성 HUD 생성 실패"));
	}
	P08TestHUD.Reset(RecreatedHUD);
	FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, RecreatedHUD);
	RecreatedHUD->InitializeWidget(PlayerChar);
	if (RecreatedHUD->GetGuardMarkerSnapshots().Num() != 2
		|| !RecreatedHUD->GetGuardMarkerSnapshots()[0].Location.Equals(ExpectedCoord, 1.f))
	{
		return FailAndCleanup(TEXT("T08b HUD 재생성 시 소스 스냅샷 복원 실패"));
	}

	// 무효 지면 지정 거부 시 기존 마커 보존
	ExpectAutomationWarningOnce(TEXT("[ADefaultPlayerController] Guard 지점 Nav 투영 실패"));
	if (!PC->TryIssuePetGuardAtLocation(FVector(50000.f, 50000.f, 5000.f)).IsEmpty()
		|| RecreatedHUD->GetGuardMarkerSnapshots().Num() != 2)
	{
		return FailAndCleanup(TEXT("T08b 무효 지면 Guard 거부 후 기존 마커 보존 실패"));
	}

	// Reset 및 제거 후 잔류 0
	PC->HandlePetResetInput();
	if (!RecreatedHUD->GetGuardMarkerSnapshots().IsEmpty())
	{
		return FailAndCleanup(TEXT("T08b Reset 후 Guard 마커 잔류"));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T08b 동일 좌표 슬롯별 Guard 마커, HUD 파괴/재생성 복원, 무효 지면 보존 및 Reset 잔류 0 통과");
	LiveDetail = TEXT("모든 T08b 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickInputIsolationAndHUDScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APlayerCharacter* PlayerChar = Cast<APlayerCharacter>(OwnerPawn.Get());
	ADefaultPlayerController* PC = P08TestController.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(PlayerChar) || !IsValid(PC) || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("T08c 시험 컨텍스트 무효"));
	}

	UPlayerHUDWidget* HUD = CreateWidget<UPlayerHUDWidget>(ActiveWorld, UPlayerHUDWidget::StaticClass());
	if (!HUD)
	{
		return FailAndCleanup(TEXT("T08c HUD 생성 실패"));
	}
	P08TestHUD.Reset(HUD);
	FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, HUD);
	HUD->InitializeWidget(PlayerChar);

	// 상점·상세·레벨업 보상·ImGui 캡처 중 명령 차단 확인
	FPetP08InputTestAccess::SetStoreOpen(*PC, true);
	if (!PC->HandlePetTacticFreeInput().IsEmpty())
	{
		return FailAndCleanup(TEXT("T08c 상점 열림 중 게임플레이 명령 차단 실패"));
	}
	FPetP08InputTestAccess::SetStoreOpen(*PC, false);

	FPetP08InputTestAccess::SetPetDetailVisible(*HUD, true);
	if (!PC->HandlePetTacticFreeInput().IsEmpty())
	{
		return FailAndCleanup(TEXT("T08c Pet 상세 열림 중 게임플레이 명령 차단 실패"));
	}
	FPetP08InputTestAccess::SetPetDetailVisible(*HUD, false);

	FPetP08InputTestAccess::SetForceLevelUpOpen(*HUD, true);
	if (!PC->HandlePetTacticFreeInput().IsEmpty())
	{
		return FailAndCleanup(TEXT("T08c 레벨업 보상 열림 중 게임플레이 명령 차단 실패"));
	}
	FPetP08InputTestAccess::SetForceLevelUpOpen(*HUD, false);

	FPetP08InputTestAccess::SetForceImGuiCapture(*PC, true);
	if (!PC->HandlePetTacticFreeInput().IsEmpty())
	{
		return FailAndCleanup(TEXT("T08c ImGui 키보드 캡처 중 게임플레이 명령 차단 실패"));
	}
	FPetP08InputTestAccess::SetForceImGuiCapture(*PC, false);

	// 게임 복귀 후 명령 1회 발령 및 OrderSequence 일치 확인
	const TArray<FPetCommandDispatchResult> Res = PC->HandlePetTacticFreeInput();
	if (Res.Num() != 1 || Res[0].Result.Outcome != EPetCommandOutcome::Accepted
		|| HUD->GetLatestCommandResultSnapshots().Num() != 1
		|| HUD->GetLatestCommandResultSnapshots()[0].Result.OrderSequence != ActiveManager->GetLastOrderSequence())
	{
		return FailAndCleanup(TEXT("T08c 게임 복귀 후 명령 발령 또는 HUD 결과 ID 일치 실패"));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T08c UI/ImGui 포커스 입력 차단 0건 및 게임 복귀 후 HUD 결과 ID 일치 통과");
	LiveDetail = TEXT("모든 T08c 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickFixtureReuseAndCleanupLatchScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	if (!IsValid(ActiveWorld))
	{
		return FailAndCleanup(TEXT("T08d 월드 무효"));
	}

	// 동일 월드 내 서브 러너 정리 성공 → 재실행 → 정리 실패 주입 잠금 → 잠금 해제 복원 확인
	FPetAIWorldScenarioRunner SubRunnerA;
	SubRunnerA.BeginAttempt(IdleDownedScenarioId, 10.f);
	FString Error;
	RunningScenarioWorlds.Remove(ActiveWorld);
	const bool bStartedA = SubRunnerA.StartScenario(ActiveWorld, PilotData.Get(), InitialAliveLocation, Error);
	const bool bCleanedA = bStartedA && SubRunnerA.Cleanup();
	if (!bStartedA || !bCleanedA)
	{
		RunningScenarioWorlds.Add(ActiveWorld);
		return FailAndCleanup(TEXT("T08d 첫 번째 서브 시나리오 정리 실패"));
	}

	FPetAIWorldScenarioRunner SubRunnerB;
	SubRunnerB.BeginAttempt(IdleDownedScenarioId, 10.f);
	const bool bStartedB = SubRunnerB.StartScenario(ActiveWorld, PilotData.Get(), InitialAliveLocation, Error);
	if (!bStartedB)
	{
		RunningScenarioWorlds.Add(ActiveWorld);
		return FailAndCleanup(TEXT("T08d 정상 정리 후 동일 월드 재시작 실패"));
	}
	SubRunnerB.InjectCleanupFailureForTest();
	const bool bCleanedB = SubRunnerB.Cleanup();
	const bool bLatched = IsWorldCleanupFailed(ActiveWorld);

	FPetAIWorldScenarioRunner SubRunnerBlocked;
	SubRunnerBlocked.BeginAttempt(IdleDownedScenarioId, 10.f);
	const bool bBlockedStart = SubRunnerBlocked.StartScenario(ActiveWorld, PilotData.Get(), InitialAliveLocation, Error);
	ClearUnsafeWorldForTest(ActiveWorld);
	RunningScenarioWorlds.Add(ActiveWorld);

	if (bCleanedB || !bLatched || bBlockedStart)
	{
		return FailAndCleanup(TEXT("T08d Cleanup 실패 잠금 및 후속 차단 검증 실패"));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T08d 동일 월드 연속 픽스처 재사용 및 Cleanup 실패 잠금 차단 통과");
	LiveDetail = TEXT("모든 T08d 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickBatchAbortCleanupScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	if (!IsValid(ActiveWorld))
	{
		return FailAndCleanup(TEXT("T08f 월드 무효"));
	}

	FPetAIWorldScenarioRunner SubRunner;
	SubRunner.BeginAttempt(IdleDownedScenarioId, 10.f);
	FString Error;
	RunningScenarioWorlds.Remove(ActiveWorld);
	if (!SubRunner.StartScenario(ActiveWorld, PilotData.Get(), InitialAliveLocation, Error))
	{
		RunningScenarioWorlds.Add(ActiveWorld);
		return FailAndCleanup(TEXT("T08f Abort 대상 서브 시나리오 시작 실패"));
	}
	ExpectAutomationWarningOnce(TEXT("[FPetAIWorldScenarioRunner] 시나리오 중단"));
	const FPetAIScenarioResult AbortRes = SubRunner.AbortScenario(TEXT("T08f 배치 중단 검증"));
	RunningScenarioWorlds.Add(ActiveWorld);
	if (!AbortRes.bFinished || !AbortRes.bAborted || !AbortRes.bCleanupSucceeded || SubRunner.IsRunning())
	{
		return FailAndCleanup(TEXT("T08f Abort 정리 및 Aborted 결과 기록 실패"));
	}

	const bool bCleanupOk = Cleanup();
	Stage = EPetAIScenarioStage::Passed;
	Summary = TEXT("T08f 실행 중 Abort 정리 및 Aborted 기록 통과");
	LiveDetail = TEXT("모든 T08f 단언 통과");
	FPetAIScenarioResult PassResult;
	PassResult.bFinished = true;
	PassResult.bPassed = true;
	PassResult.bCleanupSucceeded = bCleanupOk;
	PassResult.Summary = Summary;
	return PassResult;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickFocusAttackIndependenceScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI)
{
	UWorld* ActiveWorld = World.Get();
	APlayerCharacter* PlayerChar = Cast<APlayerCharacter>(OwnerPawn.Get());
	ADefaultPlayerController* PC = P08TestController.Get();
	UPetManagerComponent* ActiveManager = Manager.Get();
	if (!IsValid(ActiveWorld) || !IsValid(PlayerChar) || !IsValid(PC) || !IsValid(ActiveManager))
	{
		return FailAndCleanup(TEXT("T08g 시험 컨텍스트 무효"));
	}

	APetCompanionCharacter* Pet1 = ActiveManager->GetPetInSlot(1);
	APetCompanionCharacter* Pet2 = ActiveManager->GetPetInSlot(2);
	if (!IsValid(Pet1) || !IsValid(Pet2))
	{
		return FailAndCleanup(TEXT("T08g 2슬롯 Pet 확보 실패"));
	}

	if (ScenarioStep == 0)
	{
		if ((Pet1->GetCombatComponent() && Pet1->GetCombatComponent()->IsActiveSkillLoading())
			|| (Pet2->GetCombatComponent() && Pet2->GetCombatComponent()->IsActiveSkillLoading()))
		{
			return {};
		}
		UPetActiveSkillDataAsset* SkillB = DuplicatePIESkillCopy(
			P06PIESkillPowerShotPath, TEXT("P08_T08g_SkillB"), 0.2f, 0.5f, 900.f, KeptSkillFixtures);
		if (!SkillB)
		{
			return FailAndCleanup(TEXT("T08g 스킬 B 복제 실패"));
		}
		Pet2->GetCombatComponent()->SetActiveSkillOverride(SkillB, TEXT("T08g_SkillB"));
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 1)
	{
		const UPetCombatComponent* Combat2 = Pet2->GetCombatComponent();
		if (!Combat2 || Combat2->IsActiveSkillLoading() || !Combat2->GetEffectiveActiveSkill()
			|| Combat2->GetEffectiveActiveSkill()->SkillId != TEXT("P08_T08g_SkillB"))
		{
			return {};
		}

		ABaseEnemyCharacter* EnemyA = SpawnPIECombatEnemy(ActiveWorld, Pet1->GetActorLocation() + FVector(320.f, 0.f, 0.f), SpawnedTestActors, 5000.f);
		ABaseEnemyCharacter* EnemyB = SpawnPIECombatEnemy(ActiveWorld, Pet2->GetActorLocation() + FVector(0.f, 340.f, 0.f), SpawnedTestActors, 5000.f);
		if (!EnemyA || !EnemyB)
		{
			return FailAndCleanup(TEXT("T08g 적 A/B 스폰 실패"));
		}

		const uint64 BaselineSeq = ActiveManager->GetLastOrderSequence();
		if (!PC->TryIssuePetFocusTarget(EnemyA).IsSet() || ActiveManager->GetLastOrderSequence() != BaselineSeq)
		{
			return FailAndCleanup(TEXT("T08g Focus A 단독 지정이 Pet 명령을 발령함"));
		}
		if (PC->TryIssuePetAttackFromCurrentFocus().Num() != 1)
		{
			return FailAndCleanup(TEXT("T08g Pet 1 Attack A 발령 실패"));
		}

		// Focus만 Enemy B로 전환해도 Pet 1의 활성 A 공격 명령은 보존
		if (!PC->TryIssuePetFocusTarget(EnemyB).IsSet())
		{
			return FailAndCleanup(TEXT("T08g Focus B 전환 실패"));
		}
		if (!Pet1->GetCommandState().Active.IsSet() || Pet1->GetCommandState().Active->Command.Enemy.Actor.Get() != EnemyA)
		{
			return FailAndCleanup(TEXT("T08g Focus B 변경이 기존 Pet 1의 Enemy A 공격을 교란함"));
		}

		// Pet 2만 선택해 Enemy B 스킬 발령
		if (!PC->HandlePetSelectSlotInput(2))
		{
			return FailAndCleanup(TEXT("T08g Pet 2 선택 실패"));
		}
		const TArray<FPetCommandDispatchResult> SkillRes = PC->HandlePetUseSkillInput();
		if (SkillRes.Num() != 1 || SkillRes[0].Result.Outcome != EPetCommandOutcome::Accepted
			|| !Pet2->GetCommandState().Active.IsSet()
			|| Pet2->GetCommandState().Active->Command.Enemy.Actor.Get() != EnemyB)
		{
			return FailAndCleanup(TEXT("T08g Pet 2 Enemy B 스킬 Payload 독립 검증 실패"));
		}

		// 실패한 복합 입력 시 신규 발령 0건
		const uint64 SeqBeforeFail = ActiveManager->GetLastOrderSequence();
		ExpectAutomationWarningOnce(TEXT("[ADefaultPlayerController] 복합 Focus+Attack 거부: Focus 지정 실패"));
		if (!PC->TryIssuePetCombinedFocusAttack(nullptr).IsEmpty() || ActiveManager->GetLastOrderSequence() != SeqBeforeFail)
		{
			return FailAndCleanup(TEXT("T08g 무효 대상 복합 입력 시 명령 0건 위반"));
		}

		const bool bCleanupOk = Cleanup();
		Stage = EPetAIScenarioStage::Passed;
		Summary = TEXT("T08g 분리 Focus/Attack 독립성, B 스킬 Payload 분리 및 실패한 복합 입력 발령 0건 통과");
		LiveDetail = TEXT("모든 T08g 단언 통과");
		FPetAIScenarioResult PassResult;
		PassResult.bFinished = true;
		PassResult.bPassed = true;
		PassResult.bCleanupSucceeded = bCleanupOk;
		PassResult.Summary = Summary;
		return PassResult;
	}

	return {};
}


bool FPetAIWorldScenarioRunner::ReleaseEnhancedInputFixture()
{
	if (UPetManagerComponent* ActiveManager = Manager.Get(); ActiveManager && EnhancedInput.SelectionHandle.IsValid())
	{
		ActiveManager->OnPetCommandSelectionChanged.Remove(EnhancedInput.SelectionHandle);
		ActiveManager->OnPetCommandDispatched.Remove(EnhancedInput.DispatchHandle);
	}

	bool bRestored = true;
	if (!EnhancedInput.PreviousController.IsExplicitlyNull())
	{
		ADefaultPlayerController* PC = P08TestController.Get();
		APlayerController* Previous = EnhancedInput.PreviousController.Get();
		ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
		bRestored = LocalPlayer && Previous;
		if (bRestored)
		{
			if (EnhancedInput.HeldKey.IsValid())
			{
				PC->InputKey(FInputKeyEventArgs::CreateSimulated(EnhancedInput.HeldKey, IE_Released, 0.f));
			}
			if (UInputMappingContext* Context = EnhancedInput.AddedContext.Get())
			{
				if (auto* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
				{
					Subsystem->RemoveMappingContext(Context);
				}
				else
				{
					bRestored = false;
				}
			}
			LocalPlayer->SwitchController(Previous);
			bRestored &= LocalPlayer->PlayerController == Previous && !PC->GetLocalPlayer();
		}
	}
	EnhancedInput = {};
	return bRestored;
}

FPetAIScenarioResult FPetAIWorldScenarioRunner::TickEnhancedInputRouteScenario(UPetManagerComponent& ActiveManager)
{
	ADefaultPlayerController* PC = P08TestController.Get();
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	if (!PC || !ActiveWorld || !Owner || ActiveManager.GetPetCount() != 4)
	{
		return FailAndCleanup(TEXT("InputSetup: PIE Controller, Pawn 또는 네 슬롯 누락"));
	}

	static const FKey Keys[] = { EKeys::Two, EKeys::V, EKeys::Zero, EKeys::R };
	if (ScenarioStep == 0)
	{
		// 실제 PIE LocalPlayer로 컨트롤러 입력 시스템과 Pawn 바인딩 준비
		ULocalPlayer* LocalPlayer = ActiveWorld->GetGameInstance()->GetFirstGamePlayer();
		UInputMappingContext* Context = LoadObject<UInputMappingContext>(nullptr,
			TEXT("/Game/EnhacedInput/IMC_PlayerInputMappingContext.IMC_PlayerInputMappingContext"));
		if (!LocalPlayer || !LocalPlayer->PlayerController || LocalPlayer->PlayerController->GetWorld() != ActiveWorld
			|| !Context || !PC->CanProcessGameplayPetCommands() || PC->GetPawn() != Owner)
		{
			return FailAndCleanup(TEXT("InputSetup: LocalPlayer, 실제 IMC, 점유 또는 게임 입력 준비 실패"));
		}
		EnhancedInput.PreviousController = LocalPlayer->PlayerController;
		PC->SetPlayer(LocalPlayer);
		PC->ClientRestart(Owner);
		UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
		if (!Subsystem || !Subsystem->GetPlayerInput() || Subsystem->GetPlayerInput() != PC->PlayerInput)
		{
			return FailAndCleanup(TEXT("InputSetup: 실제 EnhancedPlayerInput 연결 실패"));
		}
		if (!Subsystem->HasMappingContext(Context))
		{
			Subsystem->AddMappingContext(Context, 0);
			EnhancedInput.AddedContext = Context;
		}
		if (!Subsystem->HasMappingContext(Context))
		{
			return FailAndCleanup(TEXT("InputSetup: 생산 Mapping Context 적용 실패"));
		}

		EnhancedInput.SelectionHandle = ActiveManager.OnPetCommandSelectionChanged.AddLambda(
			[this](UPetManagerComponent*) { ++EnhancedInput.SelectionChanges; });
		EnhancedInput.DispatchHandle = ActiveManager.OnPetCommandDispatched.AddLambda(
			[this](const TArray<FPetCommandDispatchResult>& Results) { EnhancedInput.Dispatches.Add(Results); });
		LiveDetail = TEXT("InputBinding: 키 2, V, 0, R 입력·수신자 관측");
		++ScenarioStep;
		return {};
	}

	// 각 키를 별도 프레임에서 누르고 떼고, 다음 입력 전에 수신 결과 확인
	const int32 KeyIndex = (ScenarioStep - 1) / 3;
	if (KeyIndex < UE_ARRAY_COUNT(Keys))
	{
		const int32 Phase = (ScenarioStep - 1) % 3;
		const FKey& Key = Keys[KeyIndex];
		if (Phase == 0)
		{
			if (Key == EKeys::R)
			{
				APetCompanionCharacter* Second = ActiveManager.GetPetInSlot(2);
				if (!Second || !Second->TeleportTo(Owner->GetActorLocation() + FVector(1100., 350., 0.), Second->GetActorRotation()))
				{
					return FailAndCleanup(TEXT("AI: Recall 이동 관측용 Pet 배치 실패"));
				}
			}
			EnhancedInput.HeldKey = Key;
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		}
		else if (Phase == 1)
		{
			PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
			EnhancedInput.HeldKey = FKey();
		}
		else
		{
			const auto& Dispatches = EnhancedInput.Dispatches;
			if (Key == EKeys::Two && (EnhancedInput.SelectionChanges != 1 || ActiveManager.GetSelectedSlot() != 2
				|| !Dispatches.IsEmpty()))
			{
				return FailAndCleanup(TEXT("InputBinding: 2키 슬롯 2 선택 1회 계약 실패"));
			}
			if (Key == EKeys::V)
			{
				if (Dispatches.Num() != 1 || Dispatches[0].Num() != 1 || Dispatches[0][0].SlotNumber != 2
					|| Dispatches[0][0].Result.PetId != ActiveManager.GetSlotPetId(2))
				{
					return FailAndCleanup(TEXT("InputBinding: V키 슬롯 2 수신 1회 계약 실패"));
				}
				for (int32 Slot = 1; Slot <= 4; ++Slot)
				{
					const APetCompanionCharacter* SlotPet = ActiveManager.GetPetInSlot(Slot);
					if (!SlotPet || SlotPet->GetCommandState().bStop != (Slot == 2))
					{
						return FailAndCleanup(TEXT("AI: V키 수신 후 슬롯별 Stop 상태 불일치"));
					}
				}
			}
			if (Key == EKeys::Zero && (EnhancedInput.SelectionChanges != 2 || !ActiveManager.IsAllSlotsSelected()
				|| Dispatches.Num() != 1))
			{
				return FailAndCleanup(TEXT("InputBinding: 0키 전체 선택 1회 계약 실패"));
			}
		}
		++ScenarioStep;
		return {};
	}

	const auto& Dispatches = EnhancedInput.Dispatches;
	if (Dispatches.Num() != 2 || Dispatches[1].Num() != 4 || EnhancedInput.SelectionChanges != 2)
	{
		return FailAndCleanup(TEXT("InputBinding: R키 단일 발령 및 네 수신자 계약 실패"));
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const auto& Recipient = Dispatches[1][Index];
		if (Recipient.SlotNumber != Index + 1 || Recipient.Result.PetId != ActiveManager.GetSlotPetId(Index + 1))
		{
			return FailAndCleanup(TEXT("InputBinding: R키 수신 슬롯/GUID 불일치"));
		}
		if (Recipient.Result.Outcome != EPetCommandOutcome::Accepted)
		{
			return FailAndCleanup(TEXT("AI: R키 발령 수신 후 Recall 수락 실패"));
		}
	}

	const APetCompanionCharacter* Second = ActiveManager.GetPetInSlot(2);
	const APetCompanionAIController* AI = Second ? Cast<APetCompanionAIController>(Second->GetController()) : nullptr;
	if (!AI)
	{
		return FailAndCleanup(TEXT("AI: Recall 수신 Pet의 Controller 누락"));
	}
	LiveDetail = TEXT("AI: 슬롯 2의 Recall 이동과 실제 도착 대기");
	bObservedGuardReturn |= AI->GetActiveExecutionKey().Action == EPetAIAction::Returning;
	if (!bObservedGuardReturn || Second->GetCommandState().Active.IsSet()
		|| FVector::DistSquaredXY(Second->GetActorLocation(), Owner->GetActorLocation())
			> FMath::Square(PilotData->ReturnSettings.ArrivalRadius))
	{
		return {};
	}
	return PassAndCleanup(TEXT("InputBinding=Passed Keys=2,V,0,R SelectionEvents=2 Dispatches=2 Recipients=1,4 AI=Passed StopSlot=2 Recall=Arrived"));
}


FPetAIScenarioResult FPetAIWorldScenarioRunner::TickFourPetIntegrationScenario(UPetManagerComponent& ActiveManager)
{
	UWorld* ActiveWorld = World.Get();
	APawn* Owner = OwnerPawn.Get();
	ADefaultPlayerController* PC = P08TestController.Get();
	APetCompanionCharacter* First = ActiveManager.GetPetInSlot(1);
	APetCompanionCharacter* Second = ActiveManager.GetPetInSlot(2);
	if (!ActiveWorld || !Owner || !PC || !First
		|| (ScenarioStep != 4 && (!Second || ActiveManager.GetPetCount() != 4)))
	{
		return FailAndCleanup(TEXT("T09b 네 슬롯·Owner·Controller 준비 실패"));
	}

	const auto Dispatch = [&ActiveManager](EPetCommandKind Kind, int32 Slot, ABaseEnemyCharacter* Target = nullptr)
	{
		if (Slot == 0)
		{
			ActiveManager.SelectAllPetSlots();
		}
		else
		{
			ActiveManager.SelectPetSlot(Slot);
		}
		FPetCommand Command;
		Command.Kind = Kind;
		Command.Enemy = FCombatTargetRef::Capture(Target);
		Command.bEnabled = Kind == EPetCommandKind::SetStop;
		return ActiveManager.DispatchSelected(Command);
	};
	const auto Accepted = [&ActiveManager](const TArray<FPetCommandDispatchResult>& Results, int32 FirstSlot, int32 Count)
	{
		if (Results.Num() != Count)
		{
			return false;
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Slot = FirstSlot + Index;
			const auto& Entry = Results[Index];
			if (Entry.SlotNumber != Slot || Entry.Result.PetId != ActiveManager.GetSlotPetId(Slot)
				|| Entry.Result.Outcome != EPetCommandOutcome::Accepted)
			{
				return false;
			}
		}
		return true;
	};
	const auto GetCommandTarget = [](const APetCompanionCharacter& Pet) -> FCombatTargetRef
	{
		const auto& Active = Pet.GetCommandState().Active;
		return Active ? Active->Command.Enemy : FCombatTargetRef{};
	};

	const auto SameTarget = [](const FCombatTargetRef& Left, const FCombatTargetRef& Right)
	{
		return Left.Actor == Right.Actor && Left.ActivationGeneration == Right.ActivationGeneration;
	};

	// 초기 전술과 직접 지시용 A/B 적 고정
	if (ScenarioStep == 0)
	{
		TSet<FGuid> PetIds;
		for (int32 Slot = 1; Slot <= 4; ++Slot)
		{
			const APetCompanionCharacter* Pet = ActiveManager.GetPetInSlot(Slot);
			const APetCompanionAIController* AI = Pet ? Cast<APetCompanionAIController>(Pet->GetController()) : nullptr;
			const auto* Brain = AI ? Cast<UStateTreeAIComponent>(AI->GetBrainComponent()) : nullptr;
			if (!Brain || !Brain->IsRunning() || Pet->GetStateTree() != PilotData->StateTree.Get()
				|| !Pet->GetPetInstanceId().IsValid() || PetIds.Contains(Pet->GetPetInstanceId()))
			{
				return FailAndCleanup(TEXT("T09b 네 GUID와 StateTree Brain 격리 실패"));
			}
			PetIds.Add(Pet->GetPetInstanceId());
		}
		if (!Accepted(Dispatch(EPetCommandKind::SetStop, 0), 1, 4)
			|| !Accepted(Dispatch(EPetCommandKind::SetAutoSkill, 0), 1, 4))
		{
			return FailAndCleanup(TEXT("T09b Stop 및 AutoSkill 해제 설정 실패"));
		}
		ActiveManager.SelectPetSlot(3);
		const FVector Origin = Owner->GetActorLocation();
		const auto Guard = PC->TryIssuePetGuardAtLocation(Origin + FVector(150., 0., 0.));
		ActiveManager.SelectPetSlot(4);
		if (!Accepted(Guard, 3, 1) || !Accepted(PC->HandlePetTacticFreeInput(), 4, 1))
		{
			return FailAndCleanup(TEXT("T09b Guard/Free 전술 설정 실패"));
		}

		// 제거 시험에서 실제 캐스팅 수명과 피해 창을 관측할 결정적 스킬
		UPetActiveSkillDataAsset* Skill = DuplicatePIESkillCopy(P06PIESkillPowerShotPath,
			TEXT("P09_RemoveDuringCast"), 1.5f, 0.1f, 1000.f, KeptSkillFixtures);
		if (!Skill)
		{
			return FailAndCleanup(TEXT("T09b 교체 테스트 스킬 복제 실패"));
		}
		Second->GetCombatComponent()->SetActiveSkillOverride(Skill, NAME_None);

		ABaseEnemyCharacter* A = SpawnPIECombatEnemy(ActiveWorld, Origin + FVector(340., -200., 0.), SpawnedTestActors);
		ABaseEnemyCharacter* B = SpawnPIECombatEnemy(ActiveWorld, Origin + FVector(330., 240., 0.), SpawnedTestActors);
		ActiveManager.SelectPetSlot(1);
		if (!A || !B || !PC->SetFocusTarget(A).IsSet() || !Accepted(PC->TryIssuePetAttackFromCurrentFocus(), 1, 1))
		{
			return FailAndCleanup(TEXT("T09b A 대상 슬롯 1 수락 실패"));
		}
		FPetAIEnemyTestAccess::DisableAttacks(*A);
		FPetAIEnemyTestAccess::DisableAttacks(*B);
		ActiveManager.SelectPetSlot(2);
		if (!PC->SetFocusTarget(B).IsSet() || !Accepted(PC->TryIssuePetAttackFromCurrentFocus(), 2, 1))
		{
			return FailAndCleanup(TEXT("T09b A/B 개별 명령 수신 실패"));
		}
		LiveDetail = TEXT("T09b 다른 대상 A/B 동시 피해 및 지시 스냅샷 대기");
		++ScenarioStep;
		return {};
	}

	auto* A = Cast<ABaseEnemyCharacter>(SpawnedTestActors[1].Get());
	auto* B = Cast<ABaseEnemyCharacter>(SpawnedTestActors[2].Get());
	if (!A || !B)
	{
		return FailAndCleanup(TEXT("T09b A/B 대상 수명 확인 실패"));
	}
	if (ScenarioStep == 1)
	{
		if (!SameTarget(GetCommandTarget(*First), FCombatTargetRef::Capture(A)) || !SameTarget(GetCommandTarget(*Second), FCombatTargetRef::Capture(B)))
		{
			return FailAndCleanup(TEXT("T09b Focus B가 이미 발령된 A 스냅샷을 변경함"));
		}
		if (FPetAIEnemyTestAccess::GetHealth(*A) >= 5000.f || FPetAIEnemyTestAccess::GetHealth(*B) >= 5000.f)
		{
			return {};
		}

		const FVector Offsets[] = { {1200., -350., 0.}, {1200., 350., 0.}, {-1200., -350., 0.}, {-1200., 350., 0.} };
		for (int32 Slot = 1; Slot <= 4; ++Slot)
		{
			APetCompanionCharacter* Pet = ActiveManager.GetPetInSlot(Slot);
			if (!Pet || !Pet->TeleportTo(Owner->GetActorLocation() + Offsets[Slot - 1], Pet->GetActorRotation()))
			{
				return FailAndCleanup(TEXT("T09b Recall 시작점 배치 실패"));
			}
		}
		const auto Recall = Dispatch(EPetCommandKind::Recall, 0);
		if (!Accepted(Recall, 1, 4))
		{
			return FailAndCleanup(TEXT("T09b 전체 Recall의 네 수신자 수락 실패"));
		}
		RecallOrderSequence = Recall[0].Result.OrderSequence;
		PC->SetFocusTarget(A);
		LiveDetail = TEXT("T09b Focus 변경 후 네 Pet의 Recall 이동과 도착 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 2)
	{
		bool bAllArrived = true;
		for (int32 Slot = 1; Slot <= 4; ++Slot)
		{
			const APetCompanionCharacter* Pet = ActiveManager.GetPetInSlot(Slot);
			const auto* AI = Pet ? Cast<APetCompanionAIController>(Pet->GetController()) : nullptr;
			if (!AI)
			{
				return FailAndCleanup(TEXT("T09b Recall 중 슬롯 Controller 무효"));
			}
			const auto& State = Pet->GetCommandState();
			const auto ExpectedTactic = Slot == 3 ? EPetTactic::Guard : Slot == 4 ? EPetTactic::Free : EPetTactic::Follow;
			if (State.Tactic != ExpectedTactic || !State.bStop || State.bAutoSkill
				|| (Slot == 3 && !State.GuardLocation.IsSet()))
			{
				return FailAndCleanup(TEXT("T09b Focus/Recall 이후 전술 또는 설정 손실"));
			}
			const auto& Key = AI->GetActiveExecutionKey();
			if (Key.Action == EPetAIAction::Returning && Key.OrderSequence == RecallOrderSequence)
			{
				ObservedReturningPets.Add(Pet->GetPetInstanceId());
			}
			bAllArrived &= !State.Active && FVector::DistSquaredXY(Pet->GetActorLocation(), Owner->GetActorLocation())
				<= FMath::Square(PilotData->ReturnSettings.ArrivalRadius);
		}
		if (!bAllArrived || ObservedReturningPets.Num() != 4)
		{
			return {};
		}

		UPetCombatComponent* Combat = Second->GetCombatComponent();
		if (Combat->IsActiveSkillLoading())
		{
			return {};
		}
		// 앞선 B 기본 공격과 스킬 취소 피해를 구별하는 새 대상
		ABaseEnemyCharacter* CastTarget = SpawnPIECombatEnemy(ActiveWorld,
			Second->GetActorLocation() + FVector(240., 80., 0.), SpawnedTestActors);
		const auto Attack = Dispatch(EPetCommandKind::Attack, 1, A);
		ActiveManager.SelectPetSlot(2);
		FPetCommand Skill;
		Skill.Kind = EPetCommandKind::EnemySkill;
		Skill.Enemy = FCombatTargetRef::Capture(CastTarget);
		Skill.SkillId = TEXT("P09_RemoveDuringCast");
		Integration.RemovedHandle = Second->OnPetCommandResults.AddLambda(
			[this](const TArray<FPetCommandResult>& Results) { Integration.RemovedPetResults.Append(Results); });
		if (!CastTarget || !Accepted(Attack, 1, 1) || !Accepted(ActiveManager.DispatchSelected(Skill), 2, 1))
		{
			return FailAndCleanup(TEXT("T09b 교체 전 A 공격/B 스킬 발령 실패"));
		}
		FPetAIEnemyTestAccess::DisableAttacks(*CastTarget);
		LiveDetail = TEXT("T09b 슬롯 2 실제 캐스팅과 대상 스냅샷 대기");
		++ScenarioStep;
		return {};
	}

	auto* CastTarget = Cast<ABaseEnemyCharacter>(SpawnedTestActors.Last().Get());
	if (!CastTarget)
	{
		return FailAndCleanup(TEXT("T09b 시전 취소 대상 무효"));
	}
	if (ScenarioStep == 3)
	{
		if (!Second->GetCombatComponent()->IsCastingActiveSkill())
		{
			return {};
		}
		const auto& Old = Second->GetCommandState();
		if (!Old.Active || Old.Active->Stage != EPetCommandStage::Casting
			|| !SameTarget(Old.Active->Command.Enemy, FCombatTargetRef::Capture(CastTarget)))
		{
			return FailAndCleanup(TEXT("T09b 제거 전 캐스팅 실행 키 불일치"));
		}
		Integration.RemovedExecution = *Old.Active;
		Integration.RemovedLife = Old.LifeGeneration;
		Integration.RemovedTargetHealth = FPetAIEnemyTestAccess::GetHealth(*CastTarget);
		for (const int32 Slot : {1, 3, 4})
		{
			Integration.Survivors.Add(ActiveManager.GetPetInSlot(Slot)->GetCommandState());
		}
		ActiveManager.RemovePet(Second);
		if (ActiveManager.GetPetInSlot(2) || ActiveManager.GetPetCount() != 3)
		{
			return FailAndCleanup(TEXT("T09b 제거 후 슬롯 2 해제 실패"));
		}
		// 시작 무기 임대까지 준비하는 기존 비동기 스폰 경로 사용
		if (!RequestPetSpawn(ActiveManager, *PilotData))
		{
			return FailAndCleanup(TEXT("T09b 슬롯 교체 스폰 요청 거부"));
		}
		LiveDetail = TEXT("T09b 같은 슬롯의 비동기 스폰 및 시작 무기 준비 대기");
		++ScenarioStep;
		return {};
	}

	if (ScenarioStep == 4)
	{
		if (!PendingSpawn || PendingSpawn->ExecutionId != ExecutionId || PendingSpawn->World != World
			|| PendingSpawn->RequestId != SpawnRequestId)
		{
			return {};
		}
		APetCompanionCharacter* Replacement = PendingSpawn->Pet.Get();
		PendingSpawn.Reset();
		SpawnRequestId.Invalidate();
		if (!Replacement || !Replacement->IsPetReady() || ActiveManager.GetPetCount() != 4 || Second != Replacement
			|| Replacement->GetPetInstanceId() == Integration.RemovedExecution.Command.PetId)
		{
			return FailAndCleanup(TEXT("T09b 동일 슬롯에 새 GUID 등록 실패"));
		}

		// 교체 Pet의 정상 자율 피해를 이전 시전의 지연 피해와 구분
		if (!Accepted(Dispatch(EPetCommandKind::SetStop, 2), 2, 1))
		{
			return FailAndCleanup(TEXT("T09b 교체 Pet의 자율 실행 격리 실패"));
		}
		Integration.ReplacementHandle = Replacement->OnPetCommandResults.AddLambda(
			[this](const TArray<FPetCommandResult>& Results) { Integration.ReplacementResults.Append(Results); });
		Integration.ReplacementHealth = Replacement->GetStatComponent()->GetCurrentHealth();
		const auto& Removed = Integration.RemovedExecution;
		const auto Rejected = Replacement->ReceivePetCommand(Removed.Command);
		Replacement->FinishActiveSkillCommand(Removed.Command.OrderSequence, Integration.RemovedLife,
			Removed.ActionGeneration, EPetCommandSignal::Success, EPetCommandReason::None);
		if (Rejected.Outcome != EPetCommandOutcome::Rejected || Rejected.Reason != EPetCommandReason::WrongRecipient)
		{
			return FailAndCleanup(TEXT("T09b 새 GUID가 이전 발령을 수락함"));
		}
		LiveDetail = TEXT("T09b 제거된 시전의 완료 예정 시각 이후 피해·콜백·잔존 Pet 상태 관측");
		StepObservedAt = ElapsedSeconds;
		++ScenarioStep;
		return {};
	}

	if (ElapsedSeconds - StepObservedAt < 2.0f)
	{
		return {};
	}
	const auto& Removed = Integration.RemovedExecution;
	const int32 GoneCount = Integration.RemovedPetResults.FilterByPredicate([&Removed](const FPetCommandResult& Result)
	{
		return Result.PetId == Removed.Command.PetId && Result.OrderSequence == Removed.Command.OrderSequence
			&& Result.Outcome == EPetCommandOutcome::Cancelled && Result.Reason == EPetCommandReason::Gone;
	}).Num();
	if (GoneCount != 1 || !Integration.ReplacementResults.IsEmpty() || Second->GetCommandState().Active
		|| !FMath::IsNearlyEqual(Second->GetStatComponent()->GetCurrentHealth(), Integration.ReplacementHealth)
		|| !FMath::IsNearlyEqual(FPetAIEnemyTestAccess::GetHealth(*CastTarget), Integration.RemovedTargetHealth))
	{
		return FailAndCleanup(TEXT("T09b 이전 발령·시전 피해·콜백이 제거/교체 수명 경계를 넘음"));
	}

	int32 SnapshotIndex = 0;
	for (const int32 Slot : {1, 3, 4})
	{
		const auto& Before = Integration.Survivors[SnapshotIndex++];
		const auto& After = ActiveManager.GetPetInSlot(Slot)->GetCommandState();
		const auto PreviousTarget = Before.Active ? Before.Active->Command.Enemy : FCombatTargetRef{};
		const auto CurrentTarget = After.Active ? After.Active->Command.Enemy : FCombatTargetRef{};
		if (Before.PetId != After.PetId || Before.Tactic != After.Tactic || Before.GuardLocation != After.GuardLocation
			|| Before.bStop != After.bStop || !SameTarget(PreviousTarget, CurrentTarget))
		{
			return FailAndCleanup(TEXT("T09b 교체 후 남은 Pet의 전술·대상 스냅샷 변경"));
		}
	}

	UPlayerHUDWidget* HUD = CreateWidget<UPlayerHUDWidget>(ActiveWorld, UPlayerHUDWidget::StaticClass());
	if (!HUD)
	{
		return FailAndCleanup(TEXT("T09b Reset 마커 확인용 HUD 생성 실패"));
	}
	P08TestHUD.Reset(HUD);
	FPetP08InputTestAccess::SetPlayerHUDWidget(*PC, HUD);
	HUD->InitializeWidget(CastChecked<APlayerCharacter>(Owner));
	if (HUD->GetGuardMarkerSnapshots().Num() != 1 || HUD->GetGuardMarkerSnapshots()[0].SlotNumber != 3
		|| !Accepted(Dispatch(EPetCommandKind::Reset, 0), 1, 4) || !HUD->GetGuardMarkerSnapshots().IsEmpty())
	{
		return FailAndCleanup(TEXT("T09b Reset 전후 Guard 마커·네 수신자 불일치"));
	}
	for (int32 Slot = 1; Slot <= 4; ++Slot)
	{
		const auto& State = ActiveManager.GetPetInSlot(Slot)->GetCommandState();
		if (State.Tactic != EPetTactic::Follow || State.bStop || State.GuardLocation || State.bAutoSkill != (Slot == 2))
		{
			return FailAndCleanup(TEXT("T09b Reset 이후 Follow·Stop·AutoSkill 상태 불일치"));
		}
	}
	return PassAndCleanup(TEXT("Brains=4 FocusSnapshots=A,B Damage=A,B RecallArrivals=4 ReplacementSlot=2 RemovedTerminal=1 StaleCallbacks=0 StaleDamage=0 SurvivorSnapshots=3 ResetMarkers=0"));
}

bool FPetAITestAssetBuilder::CreateAndSaveP08TestAssets(FString& OutError)
{
	struct FPetInputAssetSpec
	{
		const TCHAR* AssetName;
		FKey Key;
		TObjectPtr<UInputAction> APlayerCharacter::* MemberPtr;
	};

	const FPetInputAssetSpec InputSpecs[] = {
		{ TEXT("IA_PetSelect1"), EKeys::One, &APlayerCharacter::PetSelect1Action },
		{ TEXT("IA_PetSelect2"), EKeys::Two, &APlayerCharacter::PetSelect2Action },
		{ TEXT("IA_PetSelect3"), EKeys::Three, &APlayerCharacter::PetSelect3Action },
		{ TEXT("IA_PetSelect4"), EKeys::Four, &APlayerCharacter::PetSelect4Action },
		{ TEXT("IA_PetSelectAll"), EKeys::Zero, &APlayerCharacter::PetSelectAllAction },
		{ TEXT("IA_PetFollow"), EKeys::Z, &APlayerCharacter::PetFollowAction },
		{ TEXT("IA_PetFree"), EKeys::X, &APlayerCharacter::PetFreeAction },
		{ TEXT("IA_PetGuard"), EKeys::C, &APlayerCharacter::PetGuardAction },
		{ TEXT("IA_PetStop"), EKeys::V, &APlayerCharacter::PetStopAction },
		{ TEXT("IA_PetAutoSkill"), EKeys::B, &APlayerCharacter::PetAutoSkillAction },
		{ TEXT("IA_PetSetFocus"), EKeys::T, &APlayerCharacter::PetSetFocusAction },
		{ TEXT("IA_PetClearFocus"), EKeys::Y, &APlayerCharacter::PetClearFocusAction },
		{ TEXT("IA_PetAttack"), EKeys::G, &APlayerCharacter::PetAttackAction },
		{ TEXT("IA_PetRecall"), EKeys::R, &APlayerCharacter::PetRecallAction },
		{ TEXT("IA_PetUseSkill"), EKeys::E, &APlayerCharacter::PetUseSkillAction },
		{ TEXT("IA_PetReset"), EKeys::BackSpace, &APlayerCharacter::PetResetAction }
	};

	// 1. 16종 Digital InputAction 생성 또는 로드·검증
	TArray<UInputAction*> Actions;
	Actions.Reserve(UE_ARRAY_COUNT(InputSpecs));
	for (const FPetInputAssetSpec& Spec : InputSpecs)
	{
		const FString PackageName = FString::Printf(TEXT("/Game/EnhacedInput/InputAction/%s"), Spec.AssetName);
		const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackageName, Spec.AssetName);
		UInputAction* Action = FPackageName::DoesPackageExist(PackageName)
			? LoadObject<UInputAction>(nullptr, *ObjectPath) : nullptr;
		bool bActionDirty = false;
		if (!IsValid(Action))
		{
			UPackage* ActionPkg = CreatePackage(*PackageName);
			Action = NewObject<UInputAction>(ActionPkg, Spec.AssetName, RF_Public | RF_Standalone);
			if (!IsValid(Action))
			{
				OutError = FString::Printf(TEXT("P08 InputAction 생성 실패: %s"), Spec.AssetName);
				return false;
			}
			bActionDirty = true;
		}
		if (Action->ValueType != EInputActionValueType::Boolean)
		{
			Action->Modify();
			Action->ValueType = EInputActionValueType::Boolean;
			bActionDirty = true;
		}
		if (bActionDirty && !SaveAssetPackage(Action->GetOutermost(), Action, OutError))
		{
			return false;
		}
		Actions.Add(Action);
	}

	// 2. IMC_PlayerInputMappingContext에 누락된 키 매핑만 추가 (기존 10종 보존)
	UInputMappingContext* IMC = LoadObject<UInputMappingContext>(
		nullptr, TEXT("/Game/EnhacedInput/IMC_PlayerInputMappingContext.IMC_PlayerInputMappingContext"));
	if (!IsValid(IMC))
	{
		OutError = TEXT("IMC_PlayerInputMappingContext 로드 실패");
		return false;
	}
	bool bIMCDirty = false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(InputSpecs); ++Index)
	{
		const UInputAction* TargetAction = Actions[Index];
		const FKey TargetKey = InputSpecs[Index].Key;
		const bool bAlreadyMapped = IMC->GetMappings().ContainsByPredicate([TargetAction, TargetKey](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == TargetAction && Mapping.Key == TargetKey;
		});
		if (!bAlreadyMapped)
		{
			IMC->Modify();
			IMC->MapKey(TargetAction, TargetKey);
			bIMCDirty = true;
		}
	}
	if (bIMCDirty && !SaveAssetPackage(IMC->GetOutermost(), IMC, OutError))
	{
		return false;
	}

	// 3. BP_PlayerCharacter CDO에 16종 InputAction 기본값 연결 및 컴파일·저장
	UBlueprint* PlayerBP = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Bluepinrts/BP_PlayerCharacter.BP_PlayerCharacter"));
	if (!IsValid(PlayerBP) || !PlayerBP->GeneratedClass)
	{
		OutError = TEXT("BP_PlayerCharacter 로드 실패");
		return false;
	}
	APlayerCharacter* PlayerCDO = Cast<APlayerCharacter>(PlayerBP->GeneratedClass->GetDefaultObject());
	if (!IsValid(PlayerCDO))
	{
		OutError = TEXT("BP_PlayerCharacter CDO 확인 실패");
		return false;
	}
	bool bBPDirty = false;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(InputSpecs); ++Index)
	{
		TObjectPtr<UInputAction>& Field = PlayerCDO->*(InputSpecs[Index].MemberPtr);
		if (Field.Get() != Actions[Index])
		{
			PlayerCDO->Modify();
			Field = Actions[Index];
			bBPDirty = true;
		}
	}
	if (bBPDirty)
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(PlayerBP);
		FKismetEditorUtilities::CompileBlueprint(PlayerBP);
		if (PlayerBP->Status == BS_Error || !SaveAssetPackage(PlayerBP->GetOutermost(), PlayerBP, OutError))
		{
			if (OutError.IsEmpty())
			{
				OutError = TEXT("BP_PlayerCharacter 컴파일 실패");
			}
			return false;
		}
	}

	// 4. L_PetCommands에 P08 FunctionalTest 액터 6종 배치 (기존 P03~P07 액터 보존)
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	UWorld* TestWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	if (!IsValid(Pilot) || !IsValid(TestWorld) || !TestWorld->PersistentLevel)
	{
		OutError = TEXT("P08 Pilot DA 또는 L_PetCommands 로드 실패");
		return false;
	}

	struct FP08ActorSpec
	{
		FName Name;
		FName Scenario;
		float TimeLimit;
	};
	const FP08ActorSpec P08Actors[] = {
		{ TEXT("FT_PetCommands_T08a_SelectionAndSkillKeys"), InputSelectionAndSkillScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T08b_GuardMarkerLifecycle"), GuardMarkerLifetimeScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T08c_InputIsolationAndHUD"), InputIsolationAndHUDScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T08d_FixtureReuseAndCleanupLatch"), FixtureReuseAndCleanupLatchScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T08f_BatchAbortCleanup"), BatchAbortCleanupScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T08g_FocusAttackIndependence"), FocusAttackIndependenceScenarioId, 30.f }
	};

	bool bLevelModified = false;
	for (const FP08ActorSpec& Spec : P08Actors)
	{
		if (FindObject<APetCommandsFunctionalTest>(TestWorld->PersistentLevel, *Spec.Name.ToString()))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.Name = Spec.Name;
		Params.OverrideLevel = TestWorld->PersistentLevel;
		APetCommandsFunctionalTest* Test = TestWorld->SpawnActor<APetCommandsFunctionalTest>(
			APetCommandsFunctionalTest::StaticClass(), FVector(0., 0., 120.), FRotator::ZeroRotator, Params);
		if (!Test)
		{
			OutError = FString::Printf(TEXT("P08 FunctionalTest 배치 실패: %s"), *Spec.Name.ToString());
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

	UE_LOG(LogTemp, Display, TEXT("[FPetAITestAssetBuilder] P08 에셋 설정 완료 (IMC변경=%d BP변경=%d 레벨변경=%d)"),
		bIMCDirty ? 1 : 0, bBPDirty ? 1 : 0, bLevelModified ? 1 : 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP08SetupAssetsTest,
	"BornToEndure.PetAI.P08.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP08SetupAssetsTest::RunTest(const FString& Parameters)
{
	FString Error;
	if (!FPetAITestAssetBuilder::CreateAndSaveP08TestAssets(Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}

#endif


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetP09SetupAssetsTest,
	"BornToEndure.PetAI.P09.SetupAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetP09SetupAssetsTest::RunTest(const FString& Parameters)
{
	if (!GEditor || GEditor->PlayWorld)
	{
		AddError(TEXT("P09 배치에는 PIE가 없는 Editor가 필요함"));
		return false;
	}
	UWorld* TestWorld = LoadObject<UWorld>(nullptr, TEXT("/Game/Tests/PetAI/L_PetCommands.L_PetCommands"));
	UPetBaseDataAsset* Pilot = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetPath);
	if (!TestWorld || !TestWorld->PersistentLevel || !Pilot || TestWorld->GetOutermost()->IsDirty())
	{
		AddError(TEXT("P09 배치의 닫힌 변경 없는 테스트 맵 또는 Pilot DA 준비 실패"));
		return false;
	}

	struct FPlacement
	{
		const TCHAR* Name;
		FName Scenario;
		float TimeLimit;
	};
	const FPlacement Placements[] = {
		{ TEXT("FT_PetCommands_T08c_EnhancedInputRoute"), EnhancedInputRouteScenarioId, 30.f },
		{ TEXT("FT_PetCommands_T09b_FourPetStateTreeIntegration"), FourPetIntegrationScenarioId, 45.f }
	};

	bool bModified = false;
	for (const FPlacement& Placement : Placements)
	{
		APetCommandsFunctionalTest* Test = FindObject<APetCommandsFunctionalTest>(TestWorld->PersistentLevel, Placement.Name);
		if (!Test)
		{
			FActorSpawnParameters Params;
			Params.Name = Placement.Name;
			Params.OverrideLevel = TestWorld->PersistentLevel;
			Test = TestWorld->SpawnActor<APetCommandsFunctionalTest>(APetCommandsFunctionalTest::StaticClass(),
				FVector(0., 0., 120.), FRotator::ZeroRotator, Params);
			if (!Test || Test->GetFName() != FName(Placement.Name))
			{
				AddError(FString::Printf(TEXT("P09 시험 액터 배치 이름 충돌: %s"), Placement.Name));
				return false;
			}
			Test->SetActorLabel(Placement.Name);
			Test->TestLabel = Placement.Name;
			Test->ScenarioId = Placement.Scenario;
			Test->PilotPetDataAsset = Pilot;
			Test->TimeLimit = Placement.TimeLimit;
			bModified = true;
		}

		if (Test->GetActorLabel() != Placement.Name || Test->TestLabel != Placement.Name
			|| Test->ScenarioId != Placement.Scenario || Test->PilotPetDataAsset.Get() != Pilot
			|| Test->TimeLimit != Placement.TimeLimit || Test->GetActorLocation() != FVector(0., 0., 120.))
		{
			AddError(FString::Printf(TEXT("기존 시험 액터의 P09 계약 불일치: %s"), Placement.Name));
			return false;
		}
		AddInfo(FString::Printf(TEXT("Actor=%s ScenarioId=%s TimeLimit=%.0f"), *Test->GetPathName(),
			*Test->ScenarioId.ToString(), Test->TimeLimit));
	}

	FString Error;
	if (bModified && !SaveAssetPackage(TestWorld->GetOutermost(), TestWorld, Error))
	{
		AddError(Error);
		return false;
	}
	return true;
}
