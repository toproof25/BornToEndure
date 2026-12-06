/**
 * @file BornToEndurePetAITestsModule.cpp
 * @brief 격리 PIE 월드의 공용 Pet AI 시험 ImGui 창과 Functional Test 개별·순차 배치 실행을 연결합니다.
 */
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionalTestingManager.h"
#include "FunctionalTestingModule.h"
#include "ImGuiDelegates.h"
#include "ImGuiModule.h"
#include "Modules/ModuleManager.h"
#include "PetAIWorldScenario.h"
#include "UObject/Package.h"
#include "imgui.h"

namespace
{
	struct FScenarioMeta
	{
		const char* Title;
		const char* Purpose;
		const char* Prerequisites;
		const char* Expected;
	};

	bool IsFunctionalTestWorld(const UWorld* World)
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game))
			{
				return Context.World() == World;
			}
		}
		return false;
	}

	FScenarioMeta GetScenarioMeta(FName ScenarioId)
	{
		if (ScenarioId == TEXT("T03b_IdleDowned"))
		{
			return {
				"T03b · Idle 및 Downed 검증",
				"단일 StateTree Brain의 Idle 유지, Downed 정지·명령 거부, 초기 HP 0 등록을 검증합니다.",
				"L_PetCommands PIE, DA_Pet_AI_Pilot",
				"Idle 변위 허용오차 이내, Downed 명령 거부, 제거 후 목록 0"
			};
		}
		if (ScenarioId == TEXT("T04_FollowGuardRecall"))
		{
			return {
				"T04 · Follow/Guard/Recall/Free 기본 복귀",
				"4마리 대형 복귀, Guard+Stop, 무효 Guard 보존, Recall 성공/실패, 자율 복구, Free+Stop을 검증합니다.",
				"L_PetCommands PIE, 기본 NavMesh",
				"4슬롯 도착, Guard 보존, Recall 결과 1회, 오프 NavMesh 복구"
			};
		}
		if (ScenarioId == TEXT("T04a_BoundaryHysteresis"))
		{
			return {
				"T04a · 경계 반복 교차 및 히스테리시스",
				"도착 반경 내 진행 경로 유지와 소폭 Owner 이동 시 불필요한 재요청 0회를 검증합니다.",
				"L_PetCommands PIE, 기본 NavMesh, 4마리 활성",
				"도착 반경 내 경로 유지, 미세 왕복 revision 불변, 재이탈 정상 복귀"
			};
		}
		if (ScenarioId == TEXT("T04cd_DisconnectedAndOffset"))
		{
			return {
				"T04c/T04d · 단절 섬 복구 및 협소 단차",
				"단절 NavMesh 부분 경로·Recall PathFailed·자율 복구와 협소 단차 Guard 보존을 검증합니다.",
				"L_PetCommands에 PetAI_P04Fixture_IslandA/IslandB/NarrowLedge 배치 및 Nav 빌드",
				"단절 Recall PathFailed 1회, 복귀 후 자율 회복, 무효 Guard 시 Anchor 보존"
			};
		}
		if (ScenarioId == TEXT("T04f_RoamProvider"))
		{
			return {
				"T04f · 제한된 배회 후보 공급자",
				"도달 가능한 배회 후보 반환(MinRoamDistance 이상)과 MaxRoamAttempts 상한 중단을 검증합니다.",
				"L_PetCommands PIE, 기본 NavMesh",
				"유효 후보 거리·완전 경로 통과, 불가 조건에서 정확히 MaxRoamAttempts 회 중단"
			};
		}
		if (ScenarioId == TEXT("T05a_TargetRetention"))
		{
			return {
				"T05a · 펫 중심 적 탐지 및 대상 유지",
				"더 가까운 신규 적 출현 시 기존 유효 대상 유지, 기존 대상 비활성화 시 재선택, 플레이어 원거리 Free 펫 자체 탐지를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand, 기본 NavMesh",
				"기존 적 A 유지 → A 비활성화 후 B 재선택 → 원거리 Free 펫 적 C 탐지·교전"
			};
		}
		if (ScenarioId == TEXT("T05b_GuardCombatAndStop"))
		{
			return {
				"T05b · Guard 자율 전투·LOS 장애물 및 Stop",
				"Guard 경계 외부 ProvenOutside 배제, 동적 LOS 장애물 회피, Return↔Attack 왕복 0회 및 Stop 이후 신규 자율 발사 0회를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand, 기본 NavMesh (장애물 동적 스폰)",
				"유효 경로·LOS·Guard 내부에서만 발사, 왕복 0회, Stop 후 신규 발사 0회"
			};
		}
		if (ScenarioId == TEXT("T05e_FreeRoamCombat"))
		{
			return {
				"T05e · Free 배회·전투 선점·재개 및 Stop/Recall",
				"Free 배회 시작 → 적 출현 시 배회 취소·교전 → 적 제거 후 배회 재개 → Stop Idle → Recall 우선 실행을 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand, 기본 NavMesh",
				"배회 → 전투 선점 → 배회 재개 → Stop 정지 → Recall 복귀 완료"
			};
		}
		return {
			"사용자 정의 Pet AI 시나리오",
			"배치된 APetCommandsFunctionalTest의 ScenarioId를 실행합니다.",
			"L_PetCommands PIE",
			"시나리오별 자동 단언 통과"
		};
	}

	const char* GetStatusLabel(EPetAIScenarioStage Stage)
	{
		switch (Stage)
		{
		case EPetAIScenarioStage::Waiting: return "Not Run";
		case EPetAIScenarioStage::PreparingPilot:
		case EPetAIScenarioStage::PreparingZeroHP: return "Preparing";
		case EPetAIScenarioStage::ObserveIdle:
		case EPetAIScenarioStage::VerifyReturn:
		case EPetAIScenarioStage::VerifyBoundary:
		case EPetAIScenarioStage::VerifyTerrain:
		case EPetAIScenarioStage::VerifyRoam:
		case EPetAIScenarioStage::VerifyTargetRetention:
		case EPetAIScenarioStage::VerifyGuardCombat:
		case EPetAIScenarioStage::VerifyFreeRoamCombat:
		case EPetAIScenarioStage::VerifyDowned:
		case EPetAIScenarioStage::Cleanup: return "Running";
		case EPetAIScenarioStage::Passed: return "Passed";
		case EPetAIScenarioStage::Failed: return "Failed";
		case EPetAIScenarioStage::TimedOut: return "Timed Out";
		case EPetAIScenarioStage::Aborted: return "Aborted";
		case EPetAIScenarioStage::Skipped: return "Skipped";
		default: return "Not Run";
		}
	}

	ImVec4 GetStatusColor(EPetAIScenarioStage Stage)
	{
		switch (Stage)
		{
		case EPetAIScenarioStage::Passed: return ImVec4(0.25f, 0.85f, 0.35f, 1.f);
		case EPetAIScenarioStage::Failed:
		case EPetAIScenarioStage::TimedOut: return ImVec4(0.95f, 0.30f, 0.30f, 1.f);
		case EPetAIScenarioStage::Aborted:
		case EPetAIScenarioStage::Skipped: return ImVec4(0.95f, 0.75f, 0.25f, 1.f);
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
		case EPetAIScenarioStage::VerifyDowned:
		case EPetAIScenarioStage::Cleanup: return ImVec4(0.35f, 0.75f, 1.f, 1.f);
		default: return ImVec4(0.75f, 0.75f, 0.75f, 1.f);
		}
	}

	bool IsTerminalStage(EPetAIScenarioStage Stage)
	{
		return Stage == EPetAIScenarioStage::Passed
			|| Stage == EPetAIScenarioStage::Failed
			|| Stage == EPetAIScenarioStage::TimedOut
			|| Stage == EPetAIScenarioStage::Aborted
			|| Stage == EPetAIScenarioStage::Skipped;
	}
}

class FBornToEndurePetAITestsModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		WorldTickHandle = FWorldDelegates::OnWorldTickStart.AddRaw(this, &FBornToEndurePetAITestsModule::OnWorldTickStart);
		WorldCleanupHandle = FWorldDelegates::OnWorldCleanup.AddRaw(this, &FBornToEndurePetAITestsModule::OnWorldCleanup);
		UE_LOG(LogTemp, Display, TEXT("[FBornToEndurePetAITestsModule] Pet AI 에디터 시험 모듈 로드 완료"));
	}

	virtual void ShutdownModule() override
	{
		FWorldDelegates::OnWorldTickStart.Remove(WorldTickHandle);
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupHandle);
		if (FImGuiModule::IsAvailable())
		{
			for (const auto& Entry : Panels)
			{
				if (UWorld* World = Entry.Key.Get())
				{
					FImGuiDelegates::OnWorldDebug(World).Remove(Entry.Value.DrawHandle);
				}
			}
		}
		Panels.Reset();
		UE_LOG(LogTemp, Display, TEXT("[FBornToEndurePetAITestsModule] Pet AI 에디터 시험 모듈 언로드 완료"));
	}

private:
	struct FDiagnosticRecord
	{
		EPetAIScenarioStage LastStage = EPetAIScenarioStage::Waiting;
		FGuid ExecutionId;
		float ElapsedSeconds = 0.f;
		float TimeoutSeconds = 0.f;
		bool bCleanupSucceeded = true;
		FString Summary;
		FString LiveDetail;
	};

	struct FTestEntry
	{
		TWeakObjectPtr<APetCommandsFunctionalTest> Test;
		FString ActorName;
		FName ScenarioId;
		FDiagnosticRecord Diagnostic;
	};

	struct FTestPanel
	{
		TArray<FTestEntry> Entries;
		int32 SelectedIndex = 0;
		FDelegateHandle DrawHandle;
		FString RequestError;
		FString BatchNotice;
		int32 QueuedStartIndex = INDEX_NONE;
		bool bBatchRunning = false;
		int32 BatchIndex = INDEX_NONE;
		bool bAbortQueued = false;
		bool bResetQueued = false;
	};

	void DiscoverTests(UWorld* World, FTestPanel& Panel)
	{
		Panel.Entries.Reset();
		for (TActorIterator<APetCommandsFunctionalTest> It(World); It; ++It)
		{
			APetCommandsFunctionalTest* Test = *It;
			if (!IsValid(Test))
			{
				continue;
			}
			FTestEntry Entry;
			Entry.Test = Test;
			Entry.ActorName = Test->GetName();
			Entry.ScenarioId = Test->ScenarioId;
			Panel.Entries.Add(MoveTemp(Entry));
		}

		Panel.Entries.Sort([](const FTestEntry& A, const FTestEntry& B)
		{
			return A.ActorName < B.ActorName;
		});
		Panel.SelectedIndex = Panel.Entries.Num() > 0 ? FMath::Clamp(Panel.SelectedIndex, 0, Panel.Entries.Num() - 1) : 0;
	}

	void SyncDiagnostics(FTestPanel& Panel)
	{
		for (FTestEntry& Entry : Panel.Entries)
		{
			const APetCommandsFunctionalTest* Test = Entry.Test.Get();
			if (!IsValid(Test))
			{
				continue;
			}
			const FPetAIScenarioStatus Status = Test->GetScenarioStatus();
			if (Status.Stage != EPetAIScenarioStage::Waiting)
			{
				Entry.Diagnostic.LastStage = Status.Stage;
				Entry.Diagnostic.ExecutionId = Status.ExecutionId;
				Entry.Diagnostic.ElapsedSeconds = Status.ElapsedSeconds;
				Entry.Diagnostic.TimeoutSeconds = Status.TimeoutSeconds;
				Entry.Diagnostic.bCleanupSucceeded = Status.bCleanupSucceeded;
				Entry.Diagnostic.Summary = Status.Summary;
				Entry.Diagnostic.LiveDetail = Status.LiveDetail;
			}
		}
	}

	bool StartEntryTest(UWorld* World, FTestPanel& Panel, int32 Index)
	{
		if (!Panel.Entries.IsValidIndex(Index))
		{
			return false;
		}

		const APetCommandsFunctionalTest* Test = Panel.Entries[Index].Test.Get();
		IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
		const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
		if (!IsValid(Test) || !Test->IsEnabled() || Test->IsRunning()
			|| !IsFunctionalTestWorld(World) || FunctionalTesting.IsActivationPending()
			|| (Manager && (Manager->GetOuter() != World || Manager->IsRunning())))
		{
			Panel.RequestError = TEXT("시험을 시작할 수 없습니다. 시험 Actor와 기존 실행 상태를 확인하세요.");
			return false;
		}

		Panel.RequestError.Reset();
		FunctionalTesting.RunTestOnMap(Test->GetName(), false, false);
		if (!FunctionalTesting.IsRunning() && !FunctionalTesting.IsFinished())
		{
			Panel.RequestError = TEXT("Functional Test 실행 요청이 거부됐습니다. Output Log를 확인하세요.");
			return false;
		}
		return true;
	}

	void OnWorldTickStart(UWorld* World, ELevelTick, float)
	{
		if (!IsValid(World) || World->WorldType != EWorldType::PIE || World->bIsTearingDown
			|| World->GetNetMode() == NM_Client || World->GetNetMode() == NM_DedicatedServer)
		{
			return;
		}

		const TWeakObjectPtr<UWorld> WeakWorld(World);
		FTestPanel* Panel = Panels.Find(WeakWorld);
		if (!Panel)
		{
			// 실제 PIE 시험 레벨에만 공용 시험 창 등록
			if (UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) != TEXT("/Game/Tests/PetAI/L_PetCommands")
				|| !FImGuiModule::IsAvailable())
			{
				return;
			}

			Panel = &Panels.Add(WeakWorld);
			DiscoverTests(World, *Panel);
			Panel->DrawHandle = FImGuiDelegates::OnWorldDebug(World).AddRaw(this, &FBornToEndurePetAITestsModule::DrawPanel, WeakWorld);
		}

		SyncDiagnostics(*Panel);

		// 안전 중단 처리
		if (Panel->bAbortQueued)
		{
			Panel->bAbortQueued = false;
			Panel->bBatchRunning = false;
			Panel->BatchIndex = INDEX_NONE;
			Panel->QueuedStartIndex = INDEX_NONE;
			for (FTestEntry& Entry : Panel->Entries)
			{
				if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test) && Test->IsRunning())
				{
					Test->RequestAbort(TEXT("ImGui 사용자 중단 요청"));
				}
			}
			Panel->BatchNotice = TEXT("배치 및 실행이 중단되었습니다.");
			SyncDiagnostics(*Panel);
			return;
		}

		// 환경/러너 상태 초기화 (이전 진단 기록은 보존)
		if (Panel->bResetQueued)
		{
			Panel->bResetQueued = false;
			Panel->bBatchRunning = false;
			Panel->BatchIndex = INDEX_NONE;
			Panel->QueuedStartIndex = INDEX_NONE;
			Panel->RequestError.Reset();
			for (FTestEntry& Entry : Panel->Entries)
			{
				if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
				{
					Test->ResetRunnerState();
				}
			}
			Panel->BatchNotice = TEXT("실행 상태를 초기화했습니다. 이전 진단 기록은 유지됩니다.");
			return;
		}

		// 단일 실행 요청 처리
		if (Panel->QueuedStartIndex != INDEX_NONE)
		{
			const int32 TargetIndex = Panel->QueuedStartIndex;
			Panel->QueuedStartIndex = INDEX_NONE;
			StartEntryTest(World, *Panel, TargetIndex);
			return;
		}

		// 순차 배치 진행 (현재 시나리오 종료 및 정리 확인 후 다음 시나리오 시작)
		if (Panel->bBatchRunning)
		{
			IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
			const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
			const bool bManagerBusy = FunctionalTesting.IsActivationPending()
				|| (Manager && Manager->IsRunning());
			if (bManagerBusy)
			{
				return;
			}

			if (Panel->BatchIndex != INDEX_NONE && Panel->Entries.IsValidIndex(Panel->BatchIndex))
			{
				const FDiagnosticRecord& PrevDiag = Panel->Entries[Panel->BatchIndex].Diagnostic;
				if (!PrevDiag.bCleanupSucceeded)
				{
					Panel->bBatchRunning = false;
					Panel->BatchNotice = FString::Printf(
						TEXT("정리 실패로 배치 즉시 중단: %s"), *Panel->Entries[Panel->BatchIndex].ActorName);
					return;
				}
			}

			const int32 NextIndex = Panel->BatchIndex + 1;
			if (!Panel->Entries.IsValidIndex(NextIndex))
			{
				Panel->bBatchRunning = false;
				Panel->BatchIndex = INDEX_NONE;
				Panel->BatchNotice = TEXT("순차 전체 실행(Run All)이 완료되었습니다.");
				return;
			}

			Panel->BatchIndex = NextIndex;
			Panel->SelectedIndex = NextIndex;
			if (!StartEntryTest(World, *Panel, NextIndex))
			{
				Panel->bBatchRunning = false;
				Panel->BatchNotice = FString::Printf(
					TEXT("배치 실행 실패로 중단: %s"), *Panel->Entries[NextIndex].ActorName);
			}
		}
	}

	void DrawPanel(TWeakObjectPtr<UWorld> WeakWorld)
	{
		FTestPanel* Panel = Panels.Find(WeakWorld);
		UWorld* World = WeakWorld.Get();
		if (!Panel || !World || World->bIsTearingDown || !ImGui::GetCurrentContext())
		{
			return;
		}

		IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
		const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
		const bool bAnotherWorld = !IsFunctionalTestWorld(World) || (Manager && Manager->GetOuter() != World);
		const bool bAnyRunning = (Manager && Manager->IsRunning()) || FunctionalTesting.IsActivationPending();
		const bool bCanStart = !bAnyRunning && !bAnotherWorld && !Panel->bBatchRunning && Panel->Entries.Num() > 0;

		ImGui::SetNextWindowSize(ImVec2(520.f, 440.f), ImGuiCond_FirstUseEver);
		if (ImGui::Begin("Pet AI 시험###PetAI_SharedRunner"))
		{
			ImGui::TextWrapped("Alt+Q로 ImGui 입력을 전환합니다. 로그: Saved/Logs/BornToEndure.log | 필터: BornToEndure.PetAI.P04");
			ImGui::Separator();

			// 상단 제어 버튼
			ImGui::BeginDisabled(!bCanStart);
			if (ImGui::Button("선택 실행"))
			{
				Panel->BatchNotice.Reset();
				Panel->QueuedStartIndex = Panel->SelectedIndex;
			}
			ImGui::SameLine();
			if (ImGui::Button("전체 순차 실행 (Run All)"))
			{
				Panel->RequestError.Reset();
				Panel->BatchNotice = TEXT("순차 배치 실행 중...");
				Panel->bBatchRunning = true;
				Panel->BatchIndex = INDEX_NONE;
			}
			ImGui::EndDisabled();

			ImGui::SameLine();
			ImGui::BeginDisabled(!bAnyRunning && !Panel->bBatchRunning);
			if (ImGui::Button("중단 (Abort)"))
			{
				Panel->bAbortQueued = true;
			}
			ImGui::EndDisabled();

			ImGui::SameLine();
			ImGui::BeginDisabled(bAnyRunning || Panel->bBatchRunning);
			if (ImGui::Button("상태 초기화 (Reset)"))
			{
				Panel->bResetQueued = true;
			}
			ImGui::SameLine();
			if (ImGui::Button("진단 지우기"))
			{
				for (FTestEntry& Entry : Panel->Entries)
				{
					Entry.Diagnostic = FDiagnosticRecord();
				}
				Panel->BatchNotice.Reset();
				Panel->RequestError.Reset();
			}
			ImGui::EndDisabled();

			if (!Panel->RequestError.IsEmpty())
			{
				ImGui::TextColored(ImVec4(0.95f, 0.30f, 0.30f, 1.f), "%s", TCHAR_TO_UTF8(*Panel->RequestError));
			}
			if (!Panel->BatchNotice.IsEmpty())
			{
				ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Panel->BatchNotice));
			}

			ImGui::Separator();
			if (Panel->Entries.Num() == 0)
			{
				ImGui::TextWrapped("L_PetCommands에 배치된 APetCommandsFunctionalTest 액터가 없습니다.");
			}
			else
			{
				// 시나리오 목록 및 상태 배지
				ImGui::TextUnformatted("시나리오 목록:");
				for (int32 i = 0; i < Panel->Entries.Num(); ++i)
				{
					const FTestEntry& Entry = Panel->Entries[i];
					const EPetAIScenarioStage Stage = Entry.Diagnostic.LastStage;
					const ImVec4 Color = GetStatusColor(Stage);

					ImGui::PushID(i);
					ImGui::TextColored(Color, "[%s]", GetStatusLabel(Stage));
					ImGui::SameLine();
					const FString RowLabel = FString::Printf(TEXT("%s (%s)"), *Entry.ActorName, *Entry.ScenarioId.ToString());
					if (ImGui::Selectable(TCHAR_TO_UTF8(*RowLabel), Panel->SelectedIndex == i))
					{
						Panel->SelectedIndex = i;
					}
					ImGui::PopID();
				}

				ImGui::Separator();
				const FTestEntry& Selected = Panel->Entries[Panel->SelectedIndex];
				const FScenarioMeta Meta = GetScenarioMeta(Selected.ScenarioId);
				const FDiagnosticRecord& Diag = Selected.Diagnostic;

				ImGui::TextUnformatted(Meta.Title);
				ImGui::TextWrapped("목적: %s", Meta.Purpose);
				ImGui::TextWrapped("사전조건: %s", Meta.Prerequisites);
				ImGui::TextWrapped("기대 동작: %s", Meta.Expected);
				ImGui::Separator();

				ImGui::TextColored(GetStatusColor(Diag.LastStage), "상태: %s", GetStatusLabel(Diag.LastStage));
				ImGui::SameLine();
				ImGui::Text("| 경과: %.2f / %.2f s | 정리: %s",
					Diag.ElapsedSeconds, Diag.TimeoutSeconds, Diag.bCleanupSucceeded ? "성공" : "실패");

				if (Diag.ExecutionId.IsValid())
				{
					ImGui::Text("ExecutionId: %s", TCHAR_TO_UTF8(*Diag.ExecutionId.ToString()));
				}
				if (!Diag.LiveDetail.IsEmpty())
				{
					ImGui::TextWrapped("진행 상세: %s", TCHAR_TO_UTF8(*Diag.LiveDetail));
				}
				if (!Diag.Summary.IsEmpty())
				{
					ImGui::TextWrapped("결과/진단: %s", TCHAR_TO_UTF8(*Diag.Summary));
				}
			}
		}
		ImGui::End();
	}

	void OnWorldCleanup(UWorld* World, bool, bool)
	{
		const TWeakObjectPtr<UWorld> WeakWorld(World);
		if (const FTestPanel* Panel = Panels.Find(WeakWorld))
		{
			if (FImGuiModule::IsAvailable())
			{
				FImGuiDelegates::OnWorldDebug(World).Remove(Panel->DrawHandle);
			}
			Panels.Remove(WeakWorld);
		}
	}

	TMap<TWeakObjectPtr<UWorld>, FTestPanel> Panels;
	FDelegateHandle WorldTickHandle;
	FDelegateHandle WorldCleanupHandle;
};

IMPLEMENT_MODULE(FBornToEndurePetAITestsModule, BornToEndurePetAITests)
