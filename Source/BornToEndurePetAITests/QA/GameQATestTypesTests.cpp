/**
 * @file GameQATestTypesTests.cpp
 * @brief 공통 QA 상태 분류와 집계의 불변 조건을 검증합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "GameQATestTypes.h"
#include "GameQADashboard.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameQAStateContractTest,
	"BornToEndure.QA.Foundation.StateContract",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameQAStateContractTest::RunTest(const FString& Parameters)
{
	using namespace GameQA;
	using EState = EGameQATestState;
	struct FStateCase
	{
		EState State;
		bool bTerminal;
		bool bFailure;
		bool bActive;
	};
	const FStateCase Cases[] = {
		{ EState::Waiting, false, false, false },
		{ EState::Preparing, false, false, true },
		{ EState::Running, false, false, true },
		{ EState::Passed, true, false, false },
		{ EState::Failed, true, true, false },
		{ EState::TimedOut, true, true, false },
		{ EState::Aborted, true, false, false },
		{ EState::Skipped, true, false, false },
		{ EState::Unknown, false, false, false }
	};
	FGameQATestCounts Counts;
	for (const FStateCase& Case : Cases)
	{
		const FString Label = UTF8_TO_TCHAR(GetStatusLabel(Case.State));
		TestEqual(Label + TEXT(" Terminal"), IsTerminalStage(Case.State), Case.bTerminal);
		TestEqual(Label + TEXT(" Failure"), IsFailure(Case.State), Case.bFailure);
		TestEqual(Label + TEXT(" Active"), IsActiveState(Case.State), Case.bActive);
		Counts.Add(Case.State);
	}
	TestEqual(TEXT("Completed includes all terminal outcomes"), Counts.Completed(), 5);
	TestEqual(TEXT("Pass count"), Counts.Passed, 1);
	TestEqual(TEXT("Failure count"), Counts.Failed, 1);
	TestEqual(TEXT("Timeout count"), Counts.TimedOut, 1);
	TestEqual(TEXT("Aborted count"), Counts.Aborted, 1);
	TestEqual(TEXT("Skipped count"), Counts.Skipped, 1);
	TestEqual(TEXT("Pending count"), Counts.Pending, 1);
	TestEqual(TEXT("Active count"), Counts.Running, 2);
	TestEqual(TEXT("Unknown remains separate"), Counts.Unknown, 1);
	TestEqual(TEXT("Partition covers every input"), Counts.Completed() + Counts.Pending + Counts.Running + Counts.Unknown, 9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameQADashboardFilterTest,
	"BornToEndure.QA.Foundation.DashboardFilter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameQADashboardFilterTest::RunTest(const FString& Parameters)
{
	using namespace GameQA;
	FGameQADashboardRow Row;
	Row.ScenarioId = TEXT("T99_Example");
	Row.ActorName = TEXT("ExampleActor");
	Row.Title = TEXT("Example Test");
	Row.Phase = TEXT("P99");
	FGameQADashboardState State;
	TestEqual(TEXT("New row matches without filters"), MatchesFilter(Row, State, FString()), true);
	TestEqual(TEXT("Search ID"), MatchesFilter(Row, State, TEXT("T99")), true);
	TestEqual(TEXT("Search title"), MatchesFilter(Row, State, TEXT("example test")), true);
	TestEqual(TEXT("Search actor"), MatchesFilter(Row, State, TEXT("exampleactor")), true);
	TestEqual(TEXT("No text match"), MatchesFilter(Row, State, TEXT("unrelated")), false);
	State.PhaseFilter = TEXT("P03");
	TestEqual(TEXT("Other phase hidden"), MatchesFilter(Row, State, FString()), false);
	State.PhaseFilter = TEXT("P99");
	TestEqual(TEXT("New phase visible"), MatchesFilter(Row, State, FString()), true);
	State.StatusFilter = EStatusFilter::NotRun;
	TestEqual(TEXT("Waiting visible"), MatchesFilter(Row, State, FString()), true);
	Row.Diagnostic.LastStage = EGameQATestState::TimedOut;
	TestEqual(TEXT("Timeout hidden by Not Run"), MatchesFilter(Row, State, FString()), false);
	State.StatusFilter = EStatusFilter::Failed;
	TestEqual(TEXT("Timeout included in failure filter"), MatchesFilter(Row, State, FString()), true);
	State.StatusFilter = EStatusFilter::Running;
	Row.Diagnostic.LastStage = EGameQATestState::Preparing;
	TestEqual(TEXT("Preparing included in running filter"), MatchesFilter(Row, State, FString()), true);
	State.StatusFilter = EStatusFilter::Other;
	Row.Diagnostic.LastStage = EGameQATestState::Unknown;
	TestEqual(TEXT("Unknown stays visible under Other"), MatchesFilter(Row, State, FString()), true);
	TestEqual(TEXT("Filtering does not change selected index"), State.SelectedIndex, 0);
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameQADashboardPresentedStateTest,
	"BornToEndure.QA.Foundation.DashboardPresentedState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGameQADashboardPresentedStateTest::RunTest(const FString& Parameters)
{
	using namespace GameQA;
	using EState = EGameQATestState;
	const FGameQADashboardConfig Config = { "Test", "Test", "Test", "Empty", "Input", "Footer" };
	TArray<FString> Phases;
	TArray<EState> Results;
	TArray<int32> Targets;
	FString Notice;
	FGameQADashboardRow A, B, C;
	A.Diagnostic.LastStage = EState::Passed;
	B.Diagnostic.LastStage = EState::Failed;
	C.Diagnostic.LastStage = EState::Passed;
	FGameQADashboardView View{ Config, Phases, Results, Notice, Notice };
	View.Entries.Add(&A);
	View.Entries.Add(&B);
	View.Entries.Add(&C);
	View.BatchTargets = &Targets;
	Targets.Add(0);
	Targets.Add(1);
	View.BatchTargetCount = Targets.Num();
	View.bBatchRunning = true;
	TestTrue(TEXT("Queued prior pass becomes waiting"), GetPresentedState(View, 0) == EState::Waiting);
	TestTrue(TEXT("Queued prior failure becomes waiting"), GetPresentedState(View, 1) == EState::Waiting);
	TestTrue(TEXT("Untargeted result remains visible"), GetPresentedState(View, 2) == EState::Passed);
	TestTrue(TEXT("Previous diagnostic remains intact"), B.Diagnostic.LastStage == EState::Failed);
	FGameQADashboardState State;
	State.StatusFilter = EStatusFilter::NotRun;
	TestEqual(TEXT("Queued row matches waiting filter"), MatchesPresentedFilter(View, 1, State, FString()), true);
	State.StatusFilter = EStatusFilter::Failed;
	TestEqual(TEXT("Queued previous failure not current failure"), MatchesPresentedFilter(View, 1, State, FString()), false);
	A.Diagnostic.LastStage = EState::Waiting;
	View.ActiveEntryIndex = 0;
	TestTrue(TEXT("Active waiting becomes preparing"), GetPresentedState(View, 0) == EState::Preparing);
	A.Diagnostic.LastStage = EState::Passed;
	Results.Add(EState::Passed);
	View.ActiveEntryIndex = 1;
	B.Diagnostic.LastStage = EState::Running;
	TestTrue(TEXT("Completed row stays passed"), GetPresentedState(View, 0) == EState::Passed);
	TestTrue(TEXT("Active row shows live stage"), GetPresentedState(View, 1) == EState::Running);
	View.bBatchRunning = false;
	View.ActiveEntryIndex = INDEX_NONE;
	B.Diagnostic.LastStage = EState::Failed;
	TestTrue(TEXT("Outside batch latest results return"), GetPresentedState(View, 1) == EState::Failed);
	View.PendingEntryIndex = 1;
	TestTrue(TEXT("Queued single run hides prior outcome"), GetPresentedState(View, 1) == EState::Preparing);
	TestTrue(TEXT("Invalid index stays unknown"), GetPresentedState(View, INDEX_NONE) == EState::Unknown);
	return true;
}

#endif
