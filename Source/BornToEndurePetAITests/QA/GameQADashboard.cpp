/**
 * @file GameQADashboard.cpp
 * @brief 시스템 독립적인 테스트 목록 / 결과 검사기. 실행과 판정은 호출자가 담당합니다.
 */
#include "GameQADashboard.h"
#include "GameQADashboardStyle.h"
#include <cfloat>

namespace GameQA
{
	namespace
	{
		bool MatchesState(const FGameQADashboardRow& Entry, EGameQATestState Stage,
			const FGameQADashboardState& State, const FString& SearchText)
		{
			if (!State.PhaseFilter.IsEmpty() && Entry.Phase != State.PhaseFilter) { return false; }
			switch (State.StatusFilter)
			{
			case EStatusFilter::Passed: if (Stage != EGameQATestState::Passed) { return false; } break;
			case EStatusFilter::Failed: if (!IsFailure(Stage)) { return false; } break;
			case EStatusFilter::Running: if (!IsActiveState(Stage)) { return false; } break;
			case EStatusFilter::NotRun: if (Stage != EGameQATestState::Waiting) { return false; } break;
			case EStatusFilter::Other: if (Stage != EGameQATestState::Aborted && Stage != EGameQATestState::Skipped && Stage != EGameQATestState::Unknown) { return false; } break;
			default: break;
			}
			return SearchText.IsEmpty() || Entry.ActorName.Contains(SearchText)
				|| Entry.ScenarioId.ToString().Contains(SearchText) || Entry.Title.Contains(SearchText);
		}
	}

	bool MatchesFilter(const FGameQADashboardRow& Entry, const FGameQADashboardState& State, const FString& SearchText)
	{
		return MatchesState(Entry, Entry.Diagnostic.LastStage, State, SearchText);
	}

	bool IsQueuedForBatch(const FGameQADashboardView& View, int32 EntryIndex)
	{
		if (!View.bBatchRunning || !View.BatchTargets || !View.Entries.IsValidIndex(EntryIndex)
			|| View.ActiveEntryIndex == EntryIndex)
		{
			return false;
		}
		for (int32 Slot = View.BatchResults.Num(); Slot < View.BatchTargets->Num(); ++Slot)
		{
			if ((*View.BatchTargets)[Slot] == EntryIndex) { return true; }
		}
		return false;
	}

	EGameQATestState GetPresentedState(const FGameQADashboardView& View, int32 EntryIndex)
	{
		if (!View.Entries.IsValidIndex(EntryIndex)) { return EGameQATestState::Unknown; }
		if (IsQueuedForBatch(View, EntryIndex)) { return EGameQATestState::Waiting; }
		if (!View.bAnotherWorld && View.PendingEntryIndex == EntryIndex) { return EGameQATestState::Preparing; }
		const EGameQATestState Stage = View.Entries[EntryIndex]->Diagnostic.LastStage;
		if (!View.bAnotherWorld && View.ActiveEntryIndex == EntryIndex && Stage == EGameQATestState::Waiting)
		{
			return EGameQATestState::Preparing;
		}
		return Stage;
	}

	bool MatchesPresentedFilter(const FGameQADashboardView& View, int32 EntryIndex,
		const FGameQADashboardState& State, const FString& SearchText)
	{
		return View.Entries.IsValidIndex(EntryIndex)
			&& MatchesState(*View.Entries[EntryIndex], GetPresentedState(View, EntryIndex), State, SearchText);
	}

	namespace
	{
		using namespace Dashboard;
		using EState = EGameQATestState;
		using ECommand = EGameQADashboardCommand;

		const char* StateLabel(EState Stage)
		{
			switch (Stage)
			{
			case EState::Waiting: return "미실행";
			case EState::Preparing: return "준비 중";
			case EState::Running: return "진행 중";
			case EState::Passed: return "성공";
			case EState::Failed: return "실패";
			case EState::TimedOut: return "시간 초과";
			case EState::Aborted: return "중단";
			case EState::Skipped: return "건너뜀";
			default: return "알 수 없음";
			}
		}

		void SameLineIfFits(float NextWidth)
		{
			const float Right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + NextWidth <= Right)
			{
				ImGui::SameLine();
			}
		}

		void InlineCount(const char* Label, int32 Count, const ImVec4& Color)
		{
			const FString Value = FString::Printf(TEXT("%s %d"), UTF8_TO_TCHAR(Label), Count);
			SameLineIfFits(ImGui::CalcTextSize(TCHAR_TO_UTF8(*Value)).x);
			ImGui::TextColored(Color, "%s", TCHAR_TO_UTF8(*Value));
		}

		bool HasCleanupResult(const FGameQATestDiagnostic& Diag)
		{
			return IsTerminalStage(Diag.LastStage) && (Diag.ExecutionId.IsValid() || !Diag.bCleanupSucceeded);
		}

		bool HasTiming(const FGameQATestDiagnostic& Diag)
		{
			return Diag.LastStage != EState::Waiting && Diag.ExecutionId.IsValid();
		}

		// 상단에는 현재 사용자가 확인하는 집계 하나만 표시합니다.
		void DrawSummary(const FGameQADashboardView& View, const FGameQATestCounts& Latest)
		{
			FGameQATestCounts Batch;
			const bool bBatch = View.bBatchRunning && View.BatchTargetCount > 0;
			if (bBatch)
			{
				for (EState Stage : View.BatchResults) { Batch.Add(Stage); }
			}
			const FGameQATestCounts& Counts = bBatch ? Batch : Latest;
			if (bBatch)
			{
				ImGui::Text("이번 배치 %d/%d", Counts.Completed(), View.BatchTargetCount);
			}
			else
			{
				ImGui::Text("전체 %d", View.Entries.Num());
				Tooltip("테스트별 최신 결과입니다.");
			}
			InlineCount("성공", Counts.Passed, Passed);
			InlineCount("실패", Counts.Failed + Counts.TimedOut, Counts.Failed + Counts.TimedOut > 0 ? Failed : Muted);
			if (!bBatch && Counts.Pending > 0) { InlineCount("미실행", Counts.Pending, Muted); }
			if (!bBatch && Counts.Running > 0) { InlineCount("진행", Counts.Running, Running); }
			if (Counts.Aborted > 0) { InlineCount("중단", Counts.Aborted, Aborted); }
			if (Counts.Skipped > 0) { InlineCount("건너뜀", Counts.Skipped, Skipped); }
			if (Counts.Unknown > 0) { InlineCount("미확인", Counts.Unknown, Aborted); }
			int32 CleanupFailures = 0;
			for (int32 Index = 0; Index < View.Entries.Num(); ++Index)
			{
				const FGameQATestDiagnostic& Diag = View.Entries[Index]->Diagnostic;
				if ((!bBatch || !View.BatchTargets || View.BatchTargets->Contains(Index))
					&& !IsQueuedForBatch(View, Index) && View.PendingEntryIndex != Index
					&& HasCleanupResult(Diag) && !Diag.bCleanupSucceeded) { ++CleanupFailures; }
			}
			if (CleanupFailures > 0) { InlineCount("정리 실패", CleanupFailures, Failed); }
			if (bBatch)
			{
				const float Fraction = FMath::Clamp(static_cast<float>(Counts.Completed()) / View.BatchTargetCount, 0.f, 1.f);
				const FString Time = FString::Printf(TEXT("%.0f%% | %.1f s"), Fraction * 100.f, View.BatchElapsedSeconds);
				SameLineIfFits(ImGui::CalcTextSize(TCHAR_TO_UTF8(*Time)).x);
				MutedText(TCHAR_TO_UTF8(*Time));
				ImGui::ProgressBar(Fraction, ImVec2(-1.f, Scale(6.f)), "");
			}
		}

		FGameQADashboardAction DrawControls(const FGameQADashboardView& View, const FGameQADashboardState& State,
			const FGameQATestCounts& Latest)
		{
			FGameQADashboardAction Action;
			const bool bIdle = !View.bBusy && !View.bAnotherWorld && !View.bBatchRunning && !View.bHasQueuedRequest;
			const bool bSelectedVisible = MatchesPresentedFilter(View, State.SelectedIndex, State, FString(UTF8_TO_TCHAR(State.Search)));
			if (View.bBusy || View.bBatchRunning || View.bCanAbort)
			{
				if (ActionButton("중단", View.bCanAbort, false, ImVec4(0.38f, 0.16f, 0.20f, 1.f))) { Action.Command = ECommand::Abort; }
			}
			else
			{
				if (ActionButton("전체 실행", bIdle && View.Entries.Num() > 0, false, Primary)) { Action.Command = ECommand::RunAll; }
				Tooltip("표시 필터와 무관하게 모든 테스트를 순차 실행합니다.");
				if (ActionButton("선택 실행", bIdle && bSelectedVisible && Action.Command == ECommand::None, true, Alternate))
				{
					Action.Command = ECommand::RunSelected;
					Action.EntryIndex = State.SelectedIndex;
				}
				if (Latest.Failed + Latest.TimedOut > 0)
				{
					if (ActionButton("실패 재실행", bIdle && Action.Command == ECommand::None, true, Alternate)) { Action.Command = ECommand::RetryFailed; }
					Tooltip("필터와 무관하게 실패 및 시간 초과 테스트만 재실행합니다.");
				}
			}
			if (ActionButton("관리", true, true, Alternate)) { ImGui::OpenPopup("##QAManage"); }
			if (ImGui::BeginPopup("##QAManage"))
			{
				ImGui::BeginDisabled(!bIdle || Action.Command != ECommand::None);
				if (ImGui::MenuItem("실행 상태 초기화")) { Action.Command = ECommand::Reset; }
				Tooltip("기존 결과는 보존합니다.");
				if (ImGui::MenuItem("결과 지우기")) { Action.Command = ECommand::ClearDiagnostics; }
				ImGui::EndDisabled();
				ImGui::Separator();
				ImGui::TextWrapped("%s", View.Config.InputHint);
				ImGui::TextWrapped("%s", View.Config.Footer);
				if (View.BatchTargetCount > 0)
				{
					FGameQATestCounts Batch;
					for (EState Stage : View.BatchResults) { Batch.Add(Stage); }
					ImGui::Text("최근 배치 %d/%d | %.1f s", Batch.Completed(), View.BatchTargetCount, View.BatchElapsedSeconds);
					ImGui::Text("성공 %d / 실패 %d / 중단 %d / 건너뜀 %d", Batch.Passed, Batch.Failed + Batch.TimedOut, Batch.Aborted, Batch.Skipped);
				}
				if (!View.BatchNotice.IsEmpty()) { ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*View.BatchNotice)); }
				ImGui::EndPopup();
			}
			return Action;
		}

		void DrawCell(const char* Value, const ImVec4& Color, float Height, bool bRight = false);

		void DrawExecutionNotice(const FGameQADashboardView& View, FGameQADashboardState& State)
		{
			if (!View.RequestError.IsEmpty())
			{
				ImGui::PushStyleColor(ImGuiCol_Text, Failed);
				ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*View.RequestError));
				ImGui::PopStyleColor();
			}
			if (View.bAnotherWorld)
			{
				ImGui::TextColored(Aborted, "현재 월드에서는 실행할 수 없음");
				return;
			}
			if (!(View.bBusy || View.bBatchRunning || View.bHasQueuedRequest))
			{
				// 일반적인 완료, 초기화 등의 안내는 관리 메뉴로 이동합니다. 중단과 정리 실패는 숨기지 않습니다.
				const bool bIncomplete = View.BatchTargetCount > 0 && View.BatchResults.Num() < View.BatchTargetCount;
				const bool bImportant = View.BatchNotice.Contains(TEXT("중단")) || View.BatchNotice.Contains(TEXT("실패"));
				if ((bIncomplete || bImportant) && !View.BatchNotice.IsEmpty())
				{
					ImGui::PushStyleColor(ImGuiCol_Text, Aborted);
					ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*View.BatchNotice));
					ImGui::PopStyleColor();
				}
				return;
			}
			if (!View.Entries.IsValidIndex(View.ActiveEntryIndex))
			{
				ImGui::TextColored(Running, "%s", View.bBusy || View.bBatchRunning ? "실행 준비 / 종료 대기" : "요청 처리 중");
				return;
			}
			const FGameQADashboardRow& Entry = *View.Entries[View.ActiveEntryIndex];
			const FGameQATestDiagnostic& Diag = Entry.Diagnostic;
			const EState Stage = GetPresentedState(View, View.ActiveEntryIndex);
			const FString Status = FString::Printf(TEXT("%s: %s"), UTF8_TO_TCHAR(IsTerminalStage(Stage) ? "종료 대기" : "현재"), *Entry.Title);
			const bool bPending = View.PendingEntryIndex == View.ActiveEntryIndex;
			const FString Time = !bPending && HasTiming(Diag) ? FString::Printf(TEXT("%.1f / %.1f s"), Diag.ElapsedSeconds, Diag.TimeoutSeconds) : FString();
			// 버튼 대신 현재 행 자체를 클릭하여 상세 검사기로 이동합니다. 전체 문구/진행 상세는 Tooltip에서 확인합니다.
			const FString Label = FString::Printf(TEXT("%s%s%s###CurrentExecution"), *Status, Time.IsEmpty() ? TEXT("") : TEXT("  |  "), *Time);
			ImGui::PushStyleColor(ImGuiCol_Text, Running);
			if (ImGui::Selectable(TCHAR_TO_UTF8(*Label), false)) { State.SelectedIndex = View.ActiveEntryIndex; }
			ImGui::PopStyleColor();
			const FString Hint = FString::Printf(TEXT("%s\n%s\n%s"), *Status, *Time, bPending ? TEXT("") : *Diag.LiveDetail);
			Tooltip(TCHAR_TO_UTF8(*Hint));
			if (!bPending && State.SelectedIndex != View.ActiveEntryIndex && IsActiveState(Stage) && !Diag.LiveDetail.IsEmpty())
			{
				DrawCell(TCHAR_TO_UTF8(*Diag.LiveDetail), Muted, ImGui::GetFontSize());
			}
		}

		void DrawFilters(const FGameQADashboardView& View, FGameQADashboardState& State)
		{
			const float Available = ImGui::GetContentRegionAvail().x;
			const char* StatusLabels[] = { "전체 상태", "성공", "실패/시간 초과", "진행 중", "미실행/대기", "기타" };
			int32 FilterIndex = static_cast<int32>(State.StatusFilter);
			ImGui::SetNextItemWidth(FMath::Min(Scale(140.f), Available));
			if (ImGui::Combo("##Status", &FilterIndex, StatusLabels, UE_ARRAY_COUNT(StatusLabels)))
			{
				State.StatusFilter = static_cast<EStatusFilter>(FilterIndex);
			}
			if (View.Phases.Num() > 1)
			{
				SameLineIfFits(Scale(100.f));
				ImGui::SetNextItemWidth(FMath::Min(Scale(100.f), FMath::Max(1.f, ImGui::GetContentRegionAvail().x)));
				if (ImGui::BeginCombo("##Phase", State.PhaseFilter.IsEmpty() ? "전체 단계" : TCHAR_TO_UTF8(*State.PhaseFilter)))
				{
					if (ImGui::Selectable("전체 단계", State.PhaseFilter.IsEmpty())) { State.PhaseFilter.Reset(); }
					for (const FString& Phase : View.Phases)
					{
						if (ImGui::Selectable(TCHAR_TO_UTF8(*Phase), State.PhaseFilter == Phase)) { State.PhaseFilter = Phase; }
					}
					ImGui::EndCombo();
				}
			}
			SameLineIfFits(Scale(120.f));
			ImGui::SetNextItemWidth(FMath::Max(1.f, ImGui::GetContentRegionAvail().x));
			ImGui::InputTextWithHint("##Search", "검색", State.Search, UE_ARRAY_COUNT(State.Search));
		}

		// 고정 폭 셀의 내용은 수직 중앙 정렬하고 열 경계를 침범하지 않습니다.
		void DrawCell(const char* Value, const ImVec4& Color, float Height, bool bRight)
		{
			const float Width = FMath::Max(0.f, ImGui::GetContentRegionAvail().x);
			if (Width <= 0.f) { return; }
			const ImVec2 Pos = ImGui::GetCursorScreenPos();
			const ImVec2 Size = ImGui::CalcTextSize(Value);
			ImGui::Dummy(ImVec2(Width, Height));
			ImDrawList* Draw = ImGui::GetWindowDrawList();
			Draw->PushClipRect(Pos, ImVec2(Pos.x + Width, Pos.y + Height), true);
			Draw->AddText(ImVec2(Pos.x + (bRight ? FMath::Max(0.f, Width - Size.x) : 0.f),
				Pos.y + FMath::Max(0.f, (Height - Size.y) * 0.5f)), ImGui::GetColorU32(Color), Value);
			Draw->PopClipRect();
			if (Size.x > Width) { Tooltip(Value); }
		}

		void DrawTestTable(const FGameQADashboardView& View, FGameQADashboardState& State, const TArray<int32>& Visible, float Height)
		{
			if (Visible.Num() == 0)
			{
				ImGui::TextWrapped("%s", View.Entries.Num() == 0 ? View.Config.EmptyMessage : "조건에 맞는 테스트 없음");
				return;
			}
			const float RowContent = FMath::Max(Scale(18.f), ImGui::GetFontSize());
			const float Width = ImGui::GetContentRegionAvail().x;
			const float StatusWidth = FMath::Max(Scale(92.f), ImGui::CalcTextSize("시간 초과").x);
			const float TimeWidth = FMath::Max(Scale(61.f), ImGui::CalcTextSize("999.9 s").x);
			const bool bShowTime = Width >= Scale(335.f);
			const int32 Columns = bShowTime ? 3 : 2;
			const ImGuiTableFlags Flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH
				| ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit;
			if (ImGui::BeginTable("##QACompactRows", Columns, Flags, ImVec2(0.f, Height), 0.f))
			{
				ImGui::TableSetupColumn("테스트", ImGuiTableColumnFlags_WidthStretch, 1.f);
				ImGui::TableSetupColumn("상태", ImGuiTableColumnFlags_WidthFixed, StatusWidth);
				if (bShowTime) { ImGui::TableSetupColumn("시간", ImGuiTableColumnFlags_WidthFixed, TimeWidth); }
				ImGui::TableSetupScrollFreeze(0, 1);
				ImGui::TableHeadersRow();
				for (int32 Index : Visible)
				{
					const FGameQADashboardRow& Entry = *View.Entries[Index];
					const FGameQATestDiagnostic& Diag = Entry.Diagnostic;
					const EState Stage = GetPresentedState(View, Index);
					const bool bQueued = IsQueuedForBatch(View, Index);
					const bool bCurrent = !View.bAnotherWorld && View.ActiveEntryIndex == Index;
					const bool bOldDiagnostic = bQueued || View.PendingEntryIndex == Index;
					const bool bCleanupFailed = !bOldDiagnostic && HasCleanupResult(Diag) && !Diag.bCleanupSucceeded;
					const bool bTiming = !bOldDiagnostic && HasTiming(Diag);
					const FString Title = bCurrent ? FString::Printf(TEXT("> %s"), *Entry.Title) : Entry.Title;
					const char* Label = bQueued ? "대기" : StateLabel(Stage);
					const FString Result = bCleanupFailed ? FString::Printf(TEXT("%s\n정리 실패"), UTF8_TO_TCHAR(Label)) : FString(UTF8_TO_TCHAR(Label));
					const FString Time = bTiming ? FString::Printf(TEXT("%.1f s"), Diag.ElapsedSeconds) : TEXT("—");
					ImGui::PushID(Index);
					ImGui::TableNextRow(ImGuiTableRowFlags_None, RowContent + ImGui::GetStyle().CellPadding.y * 2.f);
					ImGui::TableSetColumnIndex(0);
					const float TitleWidth = FMath::Max(1.f, ImGui::GetContentRegionAvail().x);
					const float TitleHeight = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Title), nullptr, false, TitleWidth).y;
					const float ResultHeight = ImGui::CalcTextSize(TCHAR_TO_UTF8(*Result)).y;
					const float HeightForRow = FMath::Max(RowContent, FMath::Max(TitleHeight, ResultHeight));
					const ImVec2 Pos = ImGui::GetCursorScreenPos();
					if (ImGui::Selectable("##Row", State.SelectedIndex == Index, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0.f, HeightForRow)))
					{
						State.SelectedIndex = Index;
					}
					ImDrawList* Draw = ImGui::GetWindowDrawList();
					Draw->PushClipRect(Pos, ImVec2(Pos.x + TitleWidth, Pos.y + HeightForRow), true);
					Draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
						ImVec2(Pos.x, Pos.y + FMath::Max(0.f, (HeightForRow - TitleHeight) * 0.5f)),
						ImGui::GetColorU32(bCurrent ? Running : Text), TCHAR_TO_UTF8(*Title), nullptr, TitleWidth);
					Draw->PopClipRect();
					Tooltip(TCHAR_TO_UTF8(*Entry.Purpose));
					if (ImGui::TableSetColumnIndex(1)) { DrawCell(TCHAR_TO_UTF8(*Result), bCleanupFailed ? Failed : GetStatusColor(Stage), HeightForRow); }
					if (bShowTime && ImGui::TableSetColumnIndex(2)) { DrawCell(TCHAR_TO_UTF8(*Time), bTiming ? Text : Muted, HeightForRow, true); }
					ImGui::PopID();
				}
				ImGui::EndTable();
			}
		}

		void DrawList(const FGameQADashboardView& View, FGameQADashboardState& State, float Width, float Height)
		{
			if (ImGui::BeginChild("##CompactList", ImVec2(Width, Height), true))
			{
				DrawFilters(View, State);
				TArray<int32> Visible;
				Visible.Reserve(View.Entries.Num());
				const FString Search = UTF8_TO_TCHAR(State.Search);
				for (int32 Index = 0; Index < View.Entries.Num(); ++Index)
				{
					if (MatchesPresentedFilter(View, Index, State, Search)) { Visible.Add(Index); }
				}
				if (Visible.Num() != View.Entries.Num()) { ImGui::TextColored(Muted, "%d / %d", Visible.Num(), View.Entries.Num()); }
				DrawTestTable(View, State, Visible, FMath::Max(Scale(80.f), ImGui::GetContentRegionAvail().y));
			}
			ImGui::EndChild();
		}

		void DrawSpec(const char* Label, const FString& Value)
		{
			if (Value.IsEmpty()) { return; }
			MutedText(Label);
			ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Value));
		}

		void DrawSpecifications(const FGameQADashboardRow& Entry)
		{
			const float LabelWidth = FMath::Max(Scale(72.f), ImGui::CalcTextSize("기대 결과").x);
			if (ImGui::BeginTable("##Specification", 2, ImGuiTableFlags_SizingFixedFit,
				ImVec2(0.f, 0.f), 0.f))
			{
				ImGui::TableSetupColumn("##Label", ImGuiTableColumnFlags_WidthFixed, LabelWidth);
				ImGui::TableSetupColumn("##Value", ImGuiTableColumnFlags_WidthStretch, 1.f);
				const char* Labels[] = { "목적", "기대 결과", "사전조건" };
				const FString* Values[] = { &Entry.Purpose, &Entry.Expected, &Entry.Prerequisites };
				for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
				{
					if (Values[Index]->IsEmpty()) { continue; }
					ImGui::TableNextRow(ImGuiTableRowFlags_None, 0.f);
					if (ImGui::TableSetColumnIndex(0)) { MutedText(Labels[Index]); }
					if (ImGui::TableSetColumnIndex(1)) { ImGui::TextWrapped("%s", TCHAR_TO_UTF8(**Values[Index])); }
				}
				ImGui::EndTable();
			}
		}

		void DrawSelectedDetails(const FGameQADashboardView& View, FGameQADashboardState& State, float Height)
		{
			if (ImGui::BeginChild("##CompactDetail", ImVec2(0.f, Height), true))
			{
				if (State.LastDetailIndex != State.SelectedIndex)
				{
					ImGui::SetScrollY(0.f);
					State.LastDetailIndex = State.SelectedIndex;
				}
				if (View.Entries.IsValidIndex(State.SelectedIndex))
				{
					const FGameQADashboardRow& Entry = *View.Entries[State.SelectedIndex];
					const FGameQATestDiagnostic& Diag = Entry.Diagnostic;
					const EState Stage = GetPresentedState(View, State.SelectedIndex);
					const bool bQueued = IsQueuedForBatch(View, State.SelectedIndex);
					const bool bOldDiagnostic = bQueued || View.PendingEntryIndex == State.SelectedIndex;
					ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Entry.Title));
					ImGui::TextColored(GetStatusColor(Stage), "%s", bQueued ? "이번 실행 대기" : StateLabel(Stage));
					if (!bOldDiagnostic && HasTiming(Diag))
					{
						const FString Time = FString::Printf(TEXT("%.2f / %.2f s"), Diag.ElapsedSeconds, Diag.TimeoutSeconds);
						SameLineIfFits(ImGui::CalcTextSize(TCHAR_TO_UTF8(*Time)).x);
						MutedText(TCHAR_TO_UTF8(*Time));
					}
					if (!bOldDiagnostic && HasCleanupResult(Diag) && !Diag.bCleanupSucceeded) { ImGui::TextColored(Failed, "환경 정리 실패"); }
					if (!MatchesPresentedFilter(View, State.SelectedIndex, State, FString(UTF8_TO_TCHAR(State.Search)))) { MutedText("필터에 숨겨진 항목"); }
					ImGui::Separator();
					// 실행 결과를 가장 먼저 읽도록 배치합니다. 대기 행의 이전 결과는 명확히 구분합니다.
					if (!bOldDiagnostic)
					{
						if (!Diag.Summary.IsEmpty()) { DrawSpec("결과", Diag.Summary); }
						if (!Diag.LiveDetail.IsEmpty() && Diag.LiveDetail != Diag.Summary)
						{
							DrawSpec(IsActiveState(Stage) ? "진행" : "진단", Diag.LiveDetail);
						}
						if (!Diag.Summary.IsEmpty() || !Diag.LiveDetail.IsEmpty()) { ImGui::Separator(); }
					}
					DrawSpecifications(Entry);
					// 기본 화면에 경로/GUID/정리 성공 등의 부가 데이터는 나열하지 않습니다.
					if (ActionButton("상세 정보", true, false, Alternate)) { ImGui::OpenPopup("##QADetailInfo"); }
					if (ImGui::BeginPopup("##QADetailInfo"))
					{
						DrawSpec("Scenario ID", Entry.ScenarioId.ToString());
						DrawSpec("Actor", Entry.ActorName);
						if (bOldDiagnostic && IsTerminalStage(Diag.LastStage))
						{
							ImGui::TextColored(Muted, "이전 실행 결과: %s", StateLabel(Diag.LastStage));
							DrawSpec("이전 결과", Diag.Summary);
							DrawSpec("이전 진단", Diag.LiveDetail);
						}
						if (Diag.ExecutionId.IsValid()) { DrawSpec("Execution ID", Diag.ExecutionId.ToString()); }
						ImGui::Text("Cleanup: %s", HasCleanupResult(Diag) ? (Diag.bCleanupSucceeded ? "OK" : "FAILED") : "Not measured");
						if ((!Diag.Summary.IsEmpty() || !Diag.LiveDetail.IsEmpty()) && ImGui::MenuItem("진단 복사"))
						{
							const FString Copy = FString::Printf(TEXT("%s\n%s\n%s\n%s"), *Entry.ScenarioId.ToString(), UTF8_TO_TCHAR(GetStatusLabel(Diag.LastStage)), *Diag.LiveDetail, *Diag.Summary);
							ImGui::SetClipboardText(TCHAR_TO_UTF8(*Copy));
						}
						ImGui::EndPopup();
					}
				}
				else { MutedText("테스트를 선택하세요."); }
			}
			ImGui::EndChild();
		}
	}

	FGameQADashboardAction DrawDashboard(const FGameQADashboardView& View, FGameQADashboardState& State)
	{
		FGameQADashboardAction Action;
		if (!ImGui::GetCurrentContext()) { return Action; }
		const FScopedStyle Style;
		const ImVec2 Display = ImGui::GetIO().DisplaySize;
		// 새로운 window ID로 기존 버전의 저장 크기/열 너비가 이번 레이아웃을 덮지 않도록 합니다.
		ImGui::SetNextWindowSize(ImVec2(FMath::Min(1080.f, FMath::Max(1.f, Display.x)),
			FMath::Min(660.f, FMath::Max(1.f, Display.y))), ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowSizeConstraints(ImVec2(FMath::Min(640.f, FMath::Max(1.f, Display.x)),
			FMath::Min(420.f, FMath::Max(1.f, Display.y))), ImVec2(FLT_MAX, FLT_MAX));
		if (ImGui::Begin(View.Config.WindowLabel))
		{
			FGameQATestCounts Latest;
			for (const FGameQADashboardRow* Entry : View.Entries) { Latest.Add(Entry->Diagnostic.LastStage); }
			Action = DrawControls(View, State, Latest);
			DrawSummary(View, Latest);
			DrawExecutionNotice(View, State);
			ImGui::Separator();
			const float Width = ImGui::GetContentRegionAvail().x;
			const float AvailableHeight = ImGui::GetContentRegionAvail().y;
			if (Width >= Scale(800.f))
			{
				const float ListWidth = (Width - ImGui::GetStyle().ItemSpacing.x) * 0.52f;
				const float Height = FMath::Max(Scale(180.f), AvailableHeight);
				DrawList(View, State, ListWidth, Height);
				ImGui::SameLine();
				DrawSelectedDetails(View, State, Height);
			}
			else
			{
				const float ListHeight = FMath::Max(Scale(155.f), AvailableHeight * 0.48f);
				DrawList(View, State, 0.f, ListHeight);
				DrawSelectedDetails(View, State, FMath::Max(Scale(170.f), ImGui::GetContentRegionAvail().y));
			}
		}
		ImGui::End();
		return Action;
	}
}
