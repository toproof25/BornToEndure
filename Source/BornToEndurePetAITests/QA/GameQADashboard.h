/**
 * @file GameQADashboard.h
 * @brief 게임 시스템과 독립적인 QA 대시보드의 표시 데이터와 사용자 명령 계약입니다.
 */
#pragma once

#include "GameQATestTypes.h"

namespace GameQA
{
	/** 테스트 발견 시 채우는 표시 데이터. Actor 및 Runner 참조를 소유하지 않습니다. */
	struct FGameQADashboardRow
	{
		FString ActorName;
		FName ScenarioId;
		FString ShortId;
		FString Phase;
		FString Title;
		FString Purpose;
		FString Prerequisites;
		FString Expected;
		FGameQATestDiagnostic Diagnostic;
	};

	enum class EStatusFilter : uint8 { All, Passed, Failed, Running, NotRun, Other };

	/** 월드/패널마다 하나씩 보유합니다. 필터는 원본 실행 대상에 영향을 주지 않습니다. */
	struct FGameQADashboardState
	{
		int32 SelectedIndex = 0;
		int32 LastDetailIndex = INDEX_NONE; // 선택 변경 시 상세 스크롤만 초기화
		FString PhaseFilter;
		EStatusFilter StatusFilter = EStatusFilter::All;
		char Search[192] = {};
	};

	/** 문자열은 DrawDashboard 호출 동안 유효해야 합니다. WindowLabel의 ### ID는 패널마다 고유합니다. */
	struct FGameQADashboardConfig
	{
		const char* WindowLabel;
		const char* Title;
		const char* ContextLabel;
		const char* EmptyMessage;
		const char* InputHint;
		const char* Footer;
	};

	/** 한 프레임의 읽기 전용 데이터. 모든 행 포인터는 유효하며 그 순서는 실행 인덱스와 동일해야 합니다. */
	struct FGameQADashboardView
	{
		const FGameQADashboardConfig& Config;
		const TArray<FString>& Phases;
		const TArray<EGameQATestState>& BatchResults;
		const FString& RequestError;
		const FString& BatchNotice;
		TArray<const FGameQADashboardRow*> Entries;
		int32 BatchTargetCount = 0;
		// 배치 대상 원본 인덱스. 이번 실행의 대기 행과 보존된 이전 결과를 구분합니다.
		const TArray<int32>* BatchTargets = nullptr;
		int32 PendingEntryIndex = INDEX_NONE; // 아직 World Tick에서 처리하지 않은 개별 실행 요청
		int32 ActiveEntryIndex = INDEX_NONE; // 현재 실행/요청 대상의 원본 인덱스 (선택과 독립)
		double BatchElapsedSeconds = 0.0;
		bool bBatchRunning = false;
		bool bBusy = false;
		bool bAnotherWorld = false;
		bool bHasQueuedRequest = false;
		bool bCanAbort = false;
	};

	enum class EGameQADashboardCommand : uint8
	{
		None, RunAll, RunSelected, RetryFailed, Abort, Reset, ClearDiagnostics
	};

	struct FGameQADashboardAction
	{
		EGameQADashboardCommand Command = EGameQADashboardCommand::None;
		int32 EntryIndex = INDEX_NONE;
	};

	/** 필터 판정은 원본 인덱스를 유지하며 UI 외부에서도 검증할 수 있습니다. */
	bool MatchesFilter(const FGameQADashboardRow& Entry, const FGameQADashboardState& State, const FString& SearchText);

	/** 이번 배치의 미시작 대상은 이전 결과 대신 대기로 표시합니다. */
	bool IsQueuedForBatch(const FGameQADashboardView& View, int32 EntryIndex);
	EGameQATestState GetPresentedState(const FGameQADashboardView& View, int32 EntryIndex);
	bool MatchesPresentedFilter(const FGameQADashboardView& View, int32 EntryIndex, const FGameQADashboardState& State, const FString& SearchText);

	/** UI만 그리며 사용자 요청 하나를 반환합니다. World/Actor/FunctionalTesting API를 호출하지 않습니다. */
	FGameQADashboardAction DrawDashboard(const FGameQADashboardView& View, FGameQADashboardState& State);
}
