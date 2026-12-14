/**
 * @file PetAIWorldScenario.h
 * @brief 에디터 시험 전용 FunctionalTest BP 어댑터, 공통 월드 시나리오 러너 및 시험 에셋 빌더를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "AI/Pet/PetCommandPolicy.h"
#include "AI/Pet/PetStateTreeTasks.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "FunctionalTest.h"
#include "InputCoreTypes.h"
#include "Component/PetManagerComponent.h"
#include "UI/PlayerHUDWidget.h"
#include "UObject/StrongObjectPtr.h"
#include "PetAIWorldScenario.generated.h"

class APawn;
class APlayerController;
class ADefaultPlayerController;
class FAutomationTestBase;
class APetCompanionCharacter;
class APetCompanionAIController;
class UPetActiveSkillDataAsset;
class UPetManagerComponent;
class UStateTree;
class UInputMappingContext;

enum class EPetAIScenarioStage : uint8
{
	Waiting,
	PreparingPilot,
	ObserveIdle,
	VerifyReturn,
	VerifyBoundary,
	VerifyTerrain,
	VerifyRoam,
	VerifyTargetRetention,
	VerifyGuardCombat,
	VerifyFreeRoamCombat,
	VerifyCastProtection,
	VerifyStopSkillTactics,
	VerifySkillApproachInvalidation,
	VerifyDirectAttackTactics,
	VerifyGuardDirectAttackBatch,
	VerifyRecallReplacementAndSkill,
	VerifyAttackDuringAutoReturn,
	VerifyDirectInteractionPriority,
	VerifyInteractionCancellation,
	VerifySkillGuardInteractCrossover,
	VerifyInputSelectionAndSkill,
	VerifyGuardMarkerLifetime,
	VerifyInputIsolationAndHUD,
	VerifyFixtureReuseAndCleanupLatch,
	VerifyBatchAbortCleanup,
	VerifyFocusAttackIndependence,
	VerifyEnhancedInputRoute,
	VerifyFourPetIntegration,
	VerifyDowned,
	PreparingZeroHP,
	Cleanup,
	Passed,
	Failed,
	TimedOut,
	Aborted,
	Skipped
};

/** Functional Test의 한 실행에 대한 읽기 전용 진단 정보입니다. 시간 단위는 초입니다. */
struct FPetAIScenarioStatus
{
	EPetAIScenarioStage Stage = EPetAIScenarioStage::Waiting;
	FGuid ExecutionId;
	float ElapsedSeconds = 0.f;
	float TimeoutSeconds = 10.f;
	FString Summary;
	FString LiveDetail;
	bool bCleanupSucceeded = true;
};

/** 공통 월드 시나리오의 실행 결과 요약입니다. */
struct BORNTOENDUREPETAITESTS_API FPetAIScenarioResult
{
	bool bFinished = false;
	bool bPassed = false;
	bool bSkipped = false;
	bool bTimedOut = false;
	bool bAborted = false;
	bool bCleanupSucceeded = true;
	FString Summary;
};

/**
 * 네이티브 Functional Test와 격리 시험에서 사용하는 Pet AI 시나리오 실행기입니다.
 * 중복 실행 ID를 거부하고 완료·실패·Timeout·월드 종료에서 생성한 액터와 핸들을 정리합니다.
 */
class BORNTOENDUREPETAITESTS_API FPetAIWorldScenarioRunner
{
public:
	~FPetAIWorldScenarioRunner();

	/** 전제조건 검사 전에 새 실행 ID를 확정합니다. */
	void BeginAttempt(FName InScenarioId, float InTimeoutSeconds);

	/** 검증된 단일 PIE 월드에서 기존 실행 ID로 시나리오를 시작합니다. */
	bool StartScenario(UWorld* InWorld, UPetBaseDataAsset* InPilotData,
		const FVector& InAnchorLocation, FString& OutError);

	/** 매 프레임 조건·경과 시간·Timeout을 평가하고 완료 여부를 반환합니다. */
	FPetAIScenarioResult TickScenario(float DeltaSeconds);

	/** 실행 중인 시나리오를 안전하게 중단하고 자원을 회수합니다. */
	FPetAIScenarioResult AbortScenario(const FString& Reason);

	/** 생성한 액터와 참조를 모두 회수하고 정리 성공 여부를 반환합니다. */
	bool Cleanup();

	/** 실행 상태만 대기(Not Run)로 초기화합니다. */
	void ResetStatus();

	/** 시험용으로 다음 Cleanup() 반환값을 실패로 주입합니다. */
	void InjectCleanupFailureForTest();

	/** 해당 월드에서 이전 Cleanup 실패로 재초기화가 필요한지 반환합니다. */
	static bool IsWorldCleanupFailed(const UWorld* InWorld);

	/** 시험 정리 후 격리 테스트용 불안전 월드 잠금을 해제합니다. */
	static void ClearUnsafeWorldForTest(const UWorld* InWorld);

	void SetTimeoutSeconds(float InTimeoutSeconds) { TimeoutSeconds = InTimeoutSeconds; }
	bool IsRunning() const { return bRunning; }
	FGuid GetExecutionId() const { return ExecutionId; }
	FPetAIScenarioStatus GetStatus() const;

private:
	friend class FVerifyPetQ01PIEGuards;

	struct FSpawnCompletion
	{
		FGuid ExecutionId;
		TWeakObjectPtr<UWorld> World;
		FGuid RequestId;
		TWeakObjectPtr<APetCompanionCharacter> Pet;
	};

	FPetAIScenarioResult PassAndCleanup(const FString& InSummary);
	bool RequestPetSpawn(UPetManagerComponent& ActiveManager, UPetBaseDataAsset& Data);
	FPetAIScenarioResult FailAndCleanup(const FString& Reason, EPetAIScenarioStage TerminalStage = EPetAIScenarioStage::Failed);
	FPetAIScenarioResult TickReturnScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickBoundaryScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickTerrainScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickRoamScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickTargetRetentionScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickGuardCombatScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickFreeRoamCombatScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickCastProtectionScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickStopSkillTacticsScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickSkillApproachInvalidationScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickDirectAttackTacticsScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickGuardDirectAttackBatchScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickRecallReplacementAndSkillScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickAttackDuringAutoReturnScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickDirectInteractionPriorityScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickInteractionCancellationScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickSkillGuardInteractCrossoverScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickInputSelectionAndSkillScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickGuardMarkerLifetimeScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickInputIsolationAndHUDScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickFixtureReuseAndCleanupLatchScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickBatchAbortCleanupScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);
	FPetAIScenarioResult TickFocusAttackIndependenceScenario(APetCompanionCharacter& Pet, APetCompanionAIController& AI);

	FPetAIScenarioResult TickEnhancedInputRouteScenario(UPetManagerComponent& ActiveManager);
	FPetAIScenarioResult TickFourPetIntegrationScenario(UPetManagerComponent& ActiveManager);
	bool ReleaseEnhancedInputFixture();

	struct FEnhancedInputFixture
	{
		TWeakObjectPtr<APlayerController> PreviousController;
		TWeakObjectPtr<UInputMappingContext> AddedContext;
		FDelegateHandle SelectionHandle;
		FDelegateHandle DispatchHandle;
		TArray<TArray<FPetCommandDispatchResult>> Dispatches;
		FKey HeldKey;
		int32 SelectionChanges = 0;
	};

	struct FFourPetIntegrationFixture
	{
		TArray<FPetCommandResult> RemovedPetResults;
		TArray<FPetCommandResult> ReplacementResults;
		FDelegateHandle RemovedHandle;
		FDelegateHandle ReplacementHandle;
		FPetCommandExecution RemovedExecution;
		uint64 RemovedLife = 0;
		float RemovedTargetHealth = 0.f;
		float ReplacementHealth = 0.f;
		TArray<FPetCommandState> Survivors;
	};

	FEnhancedInputFixture EnhancedInput;
	FFourPetIntegrationFixture Integration;

	FGuid ExecutionId;
	FName ScenarioId = NAME_None;
	TWeakObjectPtr<UWorld> World;
	TWeakObjectPtr<APawn> OwnerPawn;
	TWeakObjectPtr<UPetManagerComponent> Manager;
	TWeakObjectPtr<APetCompanionCharacter> AlivePet;
	TWeakObjectPtr<APetCompanionCharacter> ZeroHPPet;
	TArray<TWeakObjectPtr<AActor>> SpawnedTestActors;
	float ObservedDamageSnapshot = 0.f;
	int32 ReturnTransitionCount = 0;
	EPetAIAction LastObservedAction = EPetAIAction::Idle;
	TStrongObjectPtr<UPetBaseDataAsset> PilotData;
	TStrongObjectPtr<UPetBaseDataAsset> ZeroHPData;
	TArray<TStrongObjectPtr<UPetActiveSkillDataAsset>> KeptSkillFixtures;
	FDelegateHandle SkillCastResultHandle;
	int32 ObservedSkillCastCount = 0;
	FName LastObservedCastSkillId = NAME_None;

	FVector InitialAliveLocation = FVector::ZeroVector;
	TSharedPtr<FSpawnCompletion> PendingSpawn;
	FGuid SpawnRequestId;
	EPetAIScenarioStage Stage = EPetAIScenarioStage::Waiting;
	FString Summary;
	FString LiveDetail;
	float ElapsedSeconds = 0.f;
	float IdleStartSeconds = 0.f;
	int32 ReturnCheck = 0;
	int32 ScenarioStep = 0;
	TSet<FGuid> ObservedReturningPets;
	TMap<FGuid, uint64> BaselineRevisions;
	float StepObservedAt = 0.f;
	float StationaryObservedAt = 0.f;
	FVector StationaryStartLocation = FVector::ZeroVector;
	FVector FixtureIslandALocation = FVector::ZeroVector;
	FVector FixtureIslandBLocation = FVector::ZeroVector;
	FVector FixtureNarrowLedgeLocation = FVector::ZeroVector;
	uint32 ImmediateMoveId = 0;
	bool bInjectedStaleMove = false;
	bool bShiftedFollowAnchor = false;
	uint32 ReplacedGuardMoveId = 0;
	uint32 GuardEntryMoveId = 0;
	bool bObservedGuardEntry = false;
	bool bObservedGuardReturn = false;
	bool bObservedRecoveredReturn = false;
	bool bObservedInFlightInsideArrival = false;
	bool bLastCleanupSucceeded = true;
	FDelegateHandle RecallResultHandle;
	FDelegateHandle SecondPetResultHandle;
	uint64 RecallOrderSequence = 0;
	uint64 SecondaryOrderSequence = 0;
	TArray<FPetCommandResult> RecallResults;
	TArray<FPetCommandResult> SecondaryResults;
	TWeakObjectPtr<APetCompanionCharacter> SecondaryPet;
	float P07HealthSnapshot = 0.f;
	int32 P07IntSnapshot = 0;
	uint64 P07ExecIdSnapshot = 0;
	uint64 P07TokenSnapshot = 0;
	bool bP07FlagA = false;
	bool bP07FlagB = false;
	TWeakObjectPtr<ADefaultPlayerController> P08TestController;
	TStrongObjectPtr<UPlayerHUDWidget> P08TestHUD;
	float TimeoutSeconds = 10.f;
	bool bRunning = false;
};

/**
 * P03 시험 StateTree, Pilot DA, Functional Test BP 및 격리 레벨을 공식 UE5.8 에디터 API로 생성·컴파일·저장합니다.
 */
class BORNTOENDUREPETAITESTS_API FPetAITestAssetBuilder
{
public:
	/** 메모리 내 컴파일된 ST_PetTransitionProbe 구조를 생성합니다. */
	static UStateTree* BuildCompiledTransitionProbeStateTree(UObject* Outer, FName AssetName, FString& OutError);

	/** 메모리 내 컴파일된 공통 런타임 StateTree(Casting 포함)를 생성합니다. */
	static UStateTree* BuildCompiledRuntimeStateTree(UObject* Outer, FName AssetName, FString& OutError);

	/** P03 시험 에셋 4종(/Game/Tests/PetAI/*, /Game/Data/Pets/DA_Pet_AI_Pilot)을 생성·컴파일·저장합니다. */
	static bool CreateAndSaveP03TestAssets(FString& OutError);

	/** 기존 Pilot에 공통 런타임 트리를 연결하고 P04 시험 배치를 저장합니다. */
	static bool CreateAndSaveP04TestAssets(FString& OutError);

	/** P05 전투·배회 Leaf를 ST_PetCommand에 컴파일·저장하고 L_PetCommands에 P05 시험 액터를 배치합니다. */
	static bool CreateAndSaveP05TestAssets(FString& OutError);

	/** P06 Casting Leaf를 ST_PetCommand에 컴파일·저장하고 L_PetCommands에 P06 시험 액터를 배치합니다. */
	static bool CreateAndSaveP06TestAssets(FString& OutError);

	/** P07 Interacting Leaf를 ST_PetCommand에 컴파일·저장하고 L_PetCommands에 P07 시험 액터 7종과 대상 픽스처를 배치합니다. */
	static bool CreateAndSaveP07TestAssets(FString& OutError);

	/** P08 Digital InputAction 16종, IMC 매핑, BP_PlayerCharacter CDO 및 L_PetCommands P08 시험 액터를 생성·저장합니다. */
	static bool CreateAndSaveP08TestAssets(FString& OutError);
};

/**
 * L_PetCommands 레벨에 배치되어 공통 월드 시나리오 러너를 구동하는 FunctionalTest 어댑터입니다.
 */
UCLASS(Blueprintable)
class BORNTOENDUREPETAITESTS_API APetCommandsFunctionalTest : public AFunctionalTest
{
	GENERATED_BODY()

public:
	APetCommandsFunctionalTest(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	/** 실행할 시나리오 식별자입니다. 기본값은 P03 T03b(Idle·Downed)입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PetAI|Test")
	FName ScenarioId = TEXT("T03b_IdleDowned");

	/** 시험에 사용할 StateTree Pilot DA 경로입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PetAI|Test")
	TSoftObjectPtr<UPetBaseDataAsset> PilotPetDataAsset;


protected:
	virtual bool IsEditorOnlyLoadedInPIE() const override;
	virtual void BeginPlay() override;
	virtual void PrepareTest() override;
	virtual bool IsReady_Implementation() override;
	virtual void StartTest() override;
	virtual void OnTimeout() override;
	virtual void FinishTest(EFunctionalTestResult TestResult, const FString& Message) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void CleanUp() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void RequestAbort(const FString& Reason);
	bool CanRunFromCurrentEntry(FString& OutReason) const;
	const TCHAR* GetAttemptRoute() const;
	void OnAutomationTestEnded(FAutomationTestBase* Test);
	void DetachAutomationTest();

	FPetAIWorldScenarioRunner Runner;
	FString LastFailure;
	FString PreparationReason;
	TOptional<EPetAIScenarioStage> TerminalStage;
	FAutomationTestBase* OwningAutomationTest = nullptr;
	FDelegateHandle AutomationTestEndHandle;
	bool bPIEBeganUnderAutomation = false;
};

#if WITH_DEV_AUTOMATION_TESTS
class ADefaultPlayerController;
class APlayerCharacter;

struct FPetP08InputTestAccess
{
	static void EnablePetCommands(APetCompanionCharacter& Pet);
	static void SetPlayerHUDWidget(ADefaultPlayerController& PC, UPlayerHUDWidget* HUD);
	static void SetStoreOpen(ADefaultPlayerController& PC, bool bOpen);
	static void SetForceImGuiCapture(ADefaultPlayerController& PC, bool bCapture);
	static void SetPetDetailVisible(UPlayerHUDWidget& HUD, bool bVisible);
	static void SetForceLevelUpOpen(UPlayerHUDWidget& HUD, bool bOpen);
	static bool VerifyPlayerCharacterBindings(const APlayerCharacter& PlayerCDO, const UInputMappingContext& MappingContext,
		FAutomationTestBase& Test);
};
#endif
