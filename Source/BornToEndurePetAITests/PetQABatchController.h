/**
 * @file PetQABatchController.h
 * @brief Pet QA 대시보드의 월드 환경 자격 판정, 순차 배치, 중복 거부 및 정리 실패 잠금을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "PetAIWorldScenario.h"
#include "QA/GameQADashboard.h"
#include "QA/GameQATestTypes.h"

class APetCommandsFunctionalTest;
class UWorld;

/** Pet QA 패널이 지원하는 실행 월드 분류입니다. */
enum class EPetQAWorldKind : uint8
{
	Unsupported = 0,
	IsolatedLevel,
	PetTest
};

/** 시나리오별 실행 환경 허용 범위입니다. */
enum class EPetQAEnvironmentEligibility : uint8
{
	SafeInPetTestAndIsolated = 0,
	IsolatedLevelOnly
};

/** 등록된 Pet QA 시나리오의 메타데이터와 환경 자격을 정의합니다. */
struct BORNTOENDUREPETAITESTS_API FPetQAScenarioSpec
{
	FName ScenarioId = NAME_None;
	FString ActorName;
	FString Phase;
	FString ShortId;
	FString Title;
	FString Purpose;
	FString Prerequisites;
	FString Expected;
	EPetQAEnvironmentEligibility Eligibility = EPetQAEnvironmentEligibility::IsolatedLevelOnly;
	float DefaultTimeoutSeconds = 30.f;
};

/**
 * @brief PetTest와 L_PetCommands에서 공유 GameQA 대시보드의 배치·환경 자격·중단·정리 잠금을 제어합니다.
 */
class BORNTOENDUREPETAITESTS_API FPetQABatchController
{
public:
	struct FTestEntry : GameQA::FGameQADashboardRow
	{
		TWeakObjectPtr<APetCommandsFunctionalTest> Test;
		EPetQAEnvironmentEligibility Eligibility = EPetQAEnvironmentEligibility::IsolatedLevelOnly;
		float DefaultTimeoutSeconds = 30.f;
		// 진단 삭제 직후 러너가 보존 중인 동일 결과를 다시 가져오지 않습니다.
		bool bIgnoreClearedResult = false;
		FGuid ClearedExecutionId;
		EPetAIScenarioStage ClearedStage = EPetAIScenarioStage::Waiting;
		FString ClearedSummary;
		// 초기화 후에도 Runner가 이전 ExecutionId를 보존할 수 있습니다.
		FGuid PreviousExecutionId;
		bool bAwaitingFreshExecutionId = false;
	};

	struct FPanelState : GameQA::FGameQADashboardState
	{
		EPetQAWorldKind WorldKind = EPetQAWorldKind::Unsupported;
		TArray<FTestEntry> Entries;
		TArray<FString> Phases;
		FDelegateHandle DrawHandle;
		FString RequestError;
		FString BatchNotice;
		int32 QueuedStartIndex = INDEX_NONE;
		bool bBatchRunning = false;
		bool bWorldRequiresReinit = false;
		// BatchIndex는 Entries가 아니라 이번 배치의 대상 배열을 가리킵니다.
		TArray<int32> BatchTargets;
		TArray<GameQA::EGameQATestState> BatchResults;
		int32 BatchIndex = INDEX_NONE;
		double BatchStartedAt = 0.0;
		double BatchElapsedSeconds = 0.0;
		bool bAbortQueued = false;
		bool bResetQueued = false;
		bool bClearQueued = false;

		TUniquePtr<FPetAIWorldScenarioRunner> PetTestRunner;
		int32 PetTestActiveEntryIndex = INDEX_NONE;
	};

	static EPetQAWorldKind ClassifyWorld(const UWorld* World);
	static EPetQAEnvironmentEligibility GetScenarioEligibility(FName ScenarioId);
	static const TArray<FPetQAScenarioSpec>& GetRegisteredScenarioSpecs();
	static const FPetQAScenarioSpec* FindScenarioSpec(FName ScenarioId);
	static FString GetIsolatedLevelRoutingReason(FName ScenarioId);
	static GameQA::EGameQATestState ToQAState(EPetAIScenarioStage Stage);

	/** 월드 종류에 맞춰 시나리오 행을 구성하고 이전 정리 실패 잠금 상태를 동기화합니다. */
	static void InitializePanel(UWorld* World, FPanelState& Panel);

	/** 대기 중인 명령·실행·배치·정리 실패 잠금을 매 프레임 처리합니다. */
	static void TickPanel(UWorld* World, FPanelState& Panel, float DeltaSeconds);

	/** 대시보드를 렌더링하고 반환된 사용자 명령을 큐잉합니다. */
	static void DrawPanel(UWorld* World, FPanelState& Panel);

	/** 실행 중 배치·대기 요청·정리 실패 잠금을 검사하여 대시보드 명령을 수락 또는 거부합니다. */
	static bool ApplyDashboardAction(FPanelState& Panel, const GameQA::FGameQADashboardAction& Action,
		bool bAnotherWorldBusy = false);

	/** 월드 종료/패널 해제 시 실행 중인 PetTest 러너를 안전하게 중단·정리합니다. */
	static void CleanupPanel(UWorld* World, FPanelState& Panel);

	static void SyncDiagnostics(const UWorld* World, FPanelState& Panel);
	static int32 GetActiveBatchEntry(const FPanelState& Panel);
	static FString GetPhaseFromScenarioId(FName ScenarioId);
	static FString GetShortIdFromScenarioId(FName ScenarioId);

private:
	static bool IsExecutionBusy(const UWorld* World, const FPanelState& Panel, bool& OutAnotherWorld);
	static bool QueueBatch(FPanelState& Panel, bool bRetryOnly);
	static bool StartEntryTest(UWorld* World, FPanelState& Panel, int32 Index);
	static void MarkEntrySkippedForEnvironment(FPanelState& Panel, int32 Index);
	static void FinishBatch(FPanelState& Panel, const FString& Notice);
	static bool RecordBatchResult(FPanelState& Panel);
	static void LatchCleanupFailure(UWorld* World, FPanelState& Panel, const FString& ActorOrScenarioName);
	static void ClearDiagnostics(FPanelState& Panel);
};
