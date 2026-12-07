/**
 * @file BornToEndurePetAITestsModule.cpp
 * @brief 격리 PIE 월드의 Pet AI Functional Test 실행 및 진단 대시보드입니다.
 */
#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionalTestingManager.h"
#include "FunctionalTestingModule.h"
#include "HAL/PlatformTime.h"
#include "ImGuiDelegates.h"
#include "ImGuiModule.h"
#include "Modules/ModuleManager.h"
#include "PetAIWorldScenario.h"
#include "QA/GameQATestTypes.h"
#include "QA/GameQADashboard.h"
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
		if (!GEngine || !World)
		{
			return false;
		}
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
		if (ScenarioId == TEXT("T06b_CastProtection"))
		{
			return {
				"T06b · 시전 보호 구간 및 접근 중 Recall 취소",
				"Guard 지연 시전 중 Stop→Guard→Recall 보류·완료와 시전 전 접근 중 Recall 취소(시전/쿨다운 0)를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Casting 포함), 기본 NavMesh",
				"시전 1회 완료 후 보류 Recall 실행·최신 Guard+Stop 유지, 접근 취소 시 시전/쿨다운 0"
			};
		}
		if (ScenarioId == TEXT("T06e_StopSkillTactics"))
		{
			return {
				"T06e · 전투 허용 Guard 경계 및 Guard+Stop 외부 스킬 접근(D02)",
				"전투 허용 Guard 경계 외부 PathFailed(D07)와 Guard+Stop 외부 접근·시전·Follow 복귀(D02)를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Casting 포함), 기본 NavMesh",
				"전투 허용 Guard 실패 시 전술/쿨다운 유지, D02 완료 후 Follow+Stop 해제"
			};
		}
		if (ScenarioId == TEXT("T06g_SkillApproachInvalidation"))
		{
			return {
				"T06g · 스킬 접근 중 유효 스킬 교체 및 대상 무효화",
				"수동 적 스킬 접근 중 유효 스킬 교체(SkillUnavailable)와 대상 세대 상실(TargetLost) 시 시전/쿨다운 0을 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Casting 포함), 기본 NavMesh",
				"교체·상실 시 타 스킬 시전 0, 쿨다운 0, 기존 Stop 설정 보존"
			};
		}
		if (ScenarioId == TEXT("T07a_DirectAttackTactics"))
		{
			return {
				"T07a · Follow/Free 직접 AttackTarget 및 경계 우회·재개",
				"Follow 경계 외부 적 B 직접 공격 중 근접 적 C 출현 시 대상 유지, 실제 처치 완료 후 Follow 복귀 및 Free 배회 재개를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"Follow 경계 우회·B 유지·확정 처치 후 Follow 복귀, Free 처치 후 Roaming 재개"
			};
		}
		if (ScenarioId == TEXT("T07b_GuardDirectAttackBatch"))
		{
			return {
				"T07b · Guard 직접 Attack 1-batch 검사·실패 분류 및 백오프",
				"Guard 내부 사격, ProvenOutside/SearchExhausted 분리, 주문당 1배치 제한, Guard/마커 보존, 공용 백오프 및 신규 주문 1배치 허용을 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"주문당 배치=1, ProvenOutside≠SearchExhausted, Guard 보존, 백오프 억제·해제"
			};
		}
		if (ScenarioId == TEXT("T07d_RecallReplacementAndSkill"))
		{
			return {
				"T07d · Focus 독립성, Recall 대체, D08 스킬 후 공격 재개 및 D01 Stop 유지",
				"Focus 변경 중 Recall 유지, AttackTarget의 Recall 대체, 수동 스킬 후 공격 재개(D08) 및 단독 직접 공격 완료 후 Stop 유지(D01)를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"Focus 전환 0, Recall 대체, D08 재개 완료, D01 Stop 보존"
			};
		}
		if (ScenarioId == TEXT("T07e_AttackDuringAutoReturn"))
		{
			return {
				"T07e · 자율 Returning 중 직접 AttackTarget 대체 및 구 이동 완료 무효화",
				"Follow 자율 복귀 중 AttackTarget B가 기존 이동을 취소하고 주입된 구 완료 통지를 무시한 뒤 처치 후 Follow 경계를 재평가하는지 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"기존 이동 취소, 구 완료 통지 무시, B 처치 완료 후 Follow 경계 복귀"
			};
		}
		if (ScenarioId == TEXT("T07g_DirectInteractionPriority"))
		{
			return {
				"T07g · 직접 InteractTarget 우선순위, D06 경계 예외, 피격 처리 및 D05 보존",
				"Guard+Stop 및 근접 적 환경에서 경계 외부 시험 대상에 D06 우회 접근, 피격 정상 처리, 자율 발사/스킬 0, 1회 완료 및 Guard+Stop 보존을 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"접근·실행 중 자율 공격/스킬 0, 피격 반영, 1회 완료, Guard+Stop 유지"
			};
		}
		if (ScenarioId == TEXT("T07h_InteractionCancellation"))
		{
			return {
				"T07h · 직접 상호작용 접근 대체, 취소 가능/불가 보호, Downed 예약 유지 및 지연 콜백 펜싱",
				"2마리 Pet과 시험 대상으로 접근 대체 예약 해제, 취소 가능 확인, 취소 불가 보류·Downed 예약 유지·실제 종료 후 2번 Pet 성공을 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh, 2마리 활성",
				"접근/취소 예약 해제, 보호 구간 2번 Pet 거부 후 실제 종료 시 성공, 지연 콜백 영향 0"
			};
		}
		if (ScenarioId == TEXT("T07i_SkillGuardInteractCrossover"))
		{
			return {
				"T07i · 스킬·Guard·직접 상호작용 교차 및 공격 재개 판정",
				"Guard+Stop 시전 중 InteractTarget 보류·D02 억제·실행, 스킬 접근 실패 D07 보존, 스킬 종료 후 유효/무효 Attack 재개 분기를 검증합니다.",
				"L_PetCommands PIE, ST_PetCommand (Interacting 포함), 기본 NavMesh",
				"시전 보호·D02 억제·Guard+Stop 보존, 유효 공격 재개·무효 대상 TargetLost"
			};
		}
		return {
			nullptr, // 미등록 메타데이터는 실제 ScenarioId를 제목으로 표시합니다.
			"배치된 APetCommandsFunctionalTest의 ScenarioId를 실행합니다.",
			"L_PetCommands PIE",
			"시나리오별 자동 단언 통과"
		};
	}

	// Pet 러너의 세부 단계는 Pet에 남기고 UI/집계에 필요한 공통 상태만 변환합니다.
	GameQA::EGameQATestState ToQAState(EPetAIScenarioStage Stage)
	{
		using EState = GameQA::EGameQATestState;
		switch (Stage)
		{
		case EPetAIScenarioStage::Waiting: return EState::Waiting;
		case EPetAIScenarioStage::PreparingPilot:
		case EPetAIScenarioStage::PreparingZeroHP: return EState::Preparing;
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
		case EPetAIScenarioStage::VerifyDowned:
		case EPetAIScenarioStage::Cleanup: return EState::Running;
		case EPetAIScenarioStage::Passed: return EState::Passed;
		case EPetAIScenarioStage::Failed: return EState::Failed;
		case EPetAIScenarioStage::TimedOut: return EState::TimedOut;
		case EPetAIScenarioStage::Aborted: return EState::Aborted;
		case EPetAIScenarioStage::Skipped: return EState::Skipped;
		default: return EState::Unknown;
		}
	}

	using GameQA::EGameQATestState;
	using GameQA::FGameQATestDiagnostic;
	using GameQA::IsTerminalStage;
	using GameQA::IsFailure;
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

	struct FTestEntry : GameQA::FGameQADashboardRow
	{
		TWeakObjectPtr<APetCommandsFunctionalTest> Test;
		// 진단 삭제 직후 러너가 보존 중인 동일 결과를 다시 가져오지 않습니다.
		bool bIgnoreClearedResult = false;
		FGuid ClearedExecutionId;
		EPetAIScenarioStage ClearedStage = EPetAIScenarioStage::Waiting;
		FString ClearedSummary;
		// 초기화 후에도 Runner가 이전 ExecutionId를 보존할 수 있습니다.
		FGuid PreviousExecutionId;
		bool bAwaitingFreshExecutionId = false;
	};

	struct FTestPanel : GameQA::FGameQADashboardState
	{
		TArray<FTestEntry> Entries;
		TArray<FString> Phases;
		FDelegateHandle DrawHandle;
		FString RequestError;
		FString BatchNotice;
		int32 QueuedStartIndex = INDEX_NONE;
		bool bBatchRunning = false;
		// BatchIndex는 Entries가 아니라 이번 배치의 대상 배열을 가리킵니다.
		TArray<int32> BatchTargets;
		TArray<EGameQATestState> BatchResults;
		int32 BatchIndex = INDEX_NONE;
		double BatchStartedAt = 0.0;
		double BatchElapsedSeconds = 0.0;
		bool bAbortQueued = false;
		bool bResetQueued = false;
		bool bClearQueued = false;
	};

	static FString GetPhase(FName ScenarioId)
	{
		const FString Id = ScenarioId.ToString();
		if (Id.Len() >= 3 && Id[0] == TCHAR('T') && FChar::IsDigit(Id[1]) && FChar::IsDigit(Id[2]))
		{
			return FString::Printf(TEXT("P%s"), *Id.Mid(1, 2));
		}
		return TEXT("Other");
	}


	static int32 GetActiveBatchEntry(const FTestPanel& Panel)
	{
		return Panel.BatchTargets.IsValidIndex(Panel.BatchIndex) ? Panel.BatchTargets[Panel.BatchIndex] : INDEX_NONE;
	}

	void DiscoverTests(UWorld* World, FTestPanel& Panel)
	{
		Panel.Entries.Reset();
		Panel.Phases.Reset();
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
			Entry.Phase = GetPhase(Entry.ScenarioId);
			Entry.ShortId = Entry.ScenarioId.ToString();
			int32 Underscore = INDEX_NONE;
			if (Entry.ShortId.FindChar(TCHAR('_'), Underscore))
			{
				Entry.ShortId = Entry.ShortId.Left(Underscore);
			}
			const FScenarioMeta Meta = GetScenarioMeta(Entry.ScenarioId);
			Entry.Title = Meta.Title ? FString(UTF8_TO_TCHAR(Meta.Title)) : Entry.ScenarioId.ToString();
			Entry.Purpose = UTF8_TO_TCHAR(Meta.Purpose);
			Entry.Prerequisites = UTF8_TO_TCHAR(Meta.Prerequisites);
			Entry.Expected = UTF8_TO_TCHAR(Meta.Expected);
			Panel.Phases.AddUnique(Entry.Phase);
			Panel.Entries.Add(MoveTemp(Entry));
		}

		// 기존 Run All의 ActorName 순서를 유지합니다. 필터는 이 배열을 변경하지 않습니다.
		Panel.Entries.Sort([](const FTestEntry& A, const FTestEntry& B)
		{
			return A.ActorName < B.ActorName;
		});
		Panel.Phases.Sort();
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
			if (Status.Stage == EPetAIScenarioStage::Waiting)
			{
				Entry.bIgnoreClearedResult = false;
				continue;
			}
			if (Entry.bIgnoreClearedResult && Status.ExecutionId == Entry.ClearedExecutionId
				&& Status.Stage == Entry.ClearedStage && Status.Summary == Entry.ClearedSummary)
			{
				continue;
			}
			Entry.bIgnoreClearedResult = false;
			Entry.Diagnostic.LastStage = ToQAState(Status.Stage);
			if (Entry.bAwaitingFreshExecutionId && Status.ExecutionId != Entry.PreviousExecutionId)
			{
				Entry.bAwaitingFreshExecutionId = false;
			}
			Entry.Diagnostic.ExecutionId = Entry.bAwaitingFreshExecutionId ? FGuid() : Status.ExecutionId;
			Entry.Diagnostic.ElapsedSeconds = Status.ElapsedSeconds;
			Entry.Diagnostic.TimeoutSeconds = Status.TimeoutSeconds;
			Entry.Diagnostic.bCleanupSucceeded = Status.bCleanupSucceeded;
			Entry.Diagnostic.Summary = Status.Summary;
			Entry.Diagnostic.LiveDetail = Status.LiveDetail;
		}
	}

	void ClearDiagnostics(FTestPanel& Panel)
	{
		for (FTestEntry& Entry : Panel.Entries)
		{
			if (const APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
			{
				const FPetAIScenarioStatus Status = Test->GetScenarioStatus();
				Entry.bIgnoreClearedResult = IsTerminalStage(ToQAState(Status.Stage));
				Entry.ClearedExecutionId = Status.ExecutionId;
				Entry.ClearedStage = Status.Stage;
				Entry.ClearedSummary = Status.Summary;
			}
			Entry.Diagnostic = FGameQATestDiagnostic();
		}
		Panel.BatchTargets.Reset();
		Panel.BatchResults.Reset();
		Panel.BatchIndex = INDEX_NONE;
		Panel.BatchStartedAt = 0.0;
		Panel.BatchElapsedSeconds = 0.0;
		Panel.RequestError.Reset();
		Panel.BatchNotice = TEXT("진단 기록을 삭제했습니다.");
	}

	bool StartEntryTest(UWorld* World, FTestPanel& Panel, int32 Index)
	{
		if (!Panel.Entries.IsValidIndex(Index))
		{
			Panel.RequestError = TEXT("유효하지 않은 시험 인덱스입니다.");
			return false;
		}

		FTestEntry& Entry = Panel.Entries[Index];
		APetCommandsFunctionalTest* Test = Entry.Test.Get();
		IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
		const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
		if (!IsValid(Test) || !Test->IsEnabled() || Test->IsRunning() || GIsAutomationTesting
			|| !IsFunctionalTestWorld(World) || FunctionalTesting.IsActivationPending()
			|| (Manager && (Manager->GetOuter() != World || Manager->IsRunning())))
		{
			Panel.RequestError = TEXT("시험을 시작할 수 없습니다. 시험 Actor와 기존 실행 상태를 확인하세요.");
			return false;
		}

		// 이전 실행의 종료 상태가 이번 배치의 결과로 계산되지 않도록 대기 상태에서 시작합니다.
		// ResetRunnerState는 이미 존재하는 공개 API이며 시험 판정 및 설정을 변경하지 않습니다.
		Panel.RequestError.Reset();
		Entry.PreviousExecutionId = Test->GetScenarioStatus().ExecutionId;
		Test->ResetRunnerState();
		Entry.bAwaitingFreshExecutionId = true;
		Entry.bIgnoreClearedResult = false;
		Test->AuthorizeDashboardRun();
		FunctionalTesting.RunTestOnMap(Test->GetName(), false, false);
		if (!FunctionalTesting.IsActivationPending() && !FunctionalTesting.IsRunning() && !FunctionalTesting.IsFinished())
		{
			Test->RequestAbort(TEXT("ImGui Functional Test 요청 거부"));
			Panel.RequestError = TEXT("Functional Test 실행 요청이 거부됐습니다. Output Log를 확인하세요.");
			return false;
		}
		Entry.Diagnostic = FGameQATestDiagnostic();
		return true;
	}

	void QueueBatch(FTestPanel& Panel, bool bRetryOnly)
	{
		Panel.BatchTargets.Reset();
		Panel.BatchResults.Reset();
		for (int32 Index = 0; Index < Panel.Entries.Num(); ++Index)
		{
			if (!bRetryOnly || IsFailure(Panel.Entries[Index].Diagnostic.LastStage))
			{
				Panel.BatchTargets.Add(Index);
			}
		}
		Panel.BatchIndex = INDEX_NONE;
		Panel.BatchElapsedSeconds = 0.0;
		Panel.BatchStartedAt = FPlatformTime::Seconds();
		Panel.bBatchRunning = Panel.BatchTargets.Num() > 0;
		Panel.RequestError.Reset();
		Panel.BatchNotice = bRetryOnly ? TEXT("실패 및 시간 초과 시험을 순차 재실행합니다.") : TEXT("전체 시험을 순차 실행합니다.");
	}

	void FinishBatch(FTestPanel& Panel, const FString& Notice)
	{
		if (Panel.bBatchRunning)
		{
			Panel.BatchElapsedSeconds = FMath::Max(0.0, FPlatformTime::Seconds() - Panel.BatchStartedAt);
		}
		Panel.bBatchRunning = false;
		Panel.BatchIndex = INDEX_NONE;
		Panel.BatchNotice = Notice;
	}

	// 배치에는 이번 실행에서 관측한 종료 결과만 한 번 추가합니다.
	bool RecordBatchResult(FTestPanel& Panel)
	{
		const int32 Index = GetActiveBatchEntry(Panel);
		if (!Panel.Entries.IsValidIndex(Index) || Panel.BatchResults.Num() != Panel.BatchIndex)
		{
			return false;
		}
		const EGameQATestState Stage = Panel.Entries[Index].Diagnostic.LastStage;
		if (!IsTerminalStage(Stage))
		{
			return false;
		}
		Panel.BatchResults.Add(Stage);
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
		IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
		const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
		const bool bManagerBusy = FunctionalTesting.IsActivationPending() || (Manager && Manager->IsRunning());
		const bool bAnotherWorld = !IsFunctionalTestWorld(World) || (Manager && Manager->GetOuter() != World);

		// DrawPanel은 실행 요청만 기록합니다. Actor/Runner 조작은 World Tick에서 처리합니다.
		if (Panel->bAbortQueued)
		{
			Panel->QueuedStartIndex = INDEX_NONE;
			if (bAnotherWorld)
			{
				Panel->bAbortQueued = false;
				FinishBatch(*Panel, TEXT("다른 월드의 시험은 중단할 수 없습니다."));
				return;
			}
			// 준비 대기 중 요청도 취소하여 엔진 타이머가 뒤늦게 시험을 시작하지 못하게 합니다.
			for (FTestEntry& Entry : Panel->Entries)
			{
				if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
				{
					Test->RequestAbort(TEXT("ImGui 사용자 중단 요청"));
				}
			}
			if (FunctionalTesting.IsActivationPending())
			{
				return;
			}
			Panel->bAbortQueued = false;
			SyncDiagnostics(*Panel);
			if (Panel->bBatchRunning)
			{
				RecordBatchResult(*Panel);
			}
			FinishBatch(*Panel, TEXT("배치 및 실행이 중단되었습니다."));
			return;
		}

		if (Panel->bResetQueued || Panel->bClearQueued)
		{
			const bool bReset = Panel->bResetQueued;
			Panel->bResetQueued = false;
			Panel->bClearQueued = false;
			if (bManagerBusy || bAnotherWorld || Panel->bBatchRunning)
			{
				Panel->RequestError = TEXT("시험 실행 중에는 상태 또는 진단을 초기화할 수 없습니다.");
				return;
			}
			Panel->QueuedStartIndex = INDEX_NONE;
			if (bReset)
			{
				for (FTestEntry& Entry : Panel->Entries)
				{
					if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
					{
						Test->ResetRunnerState();
					}
				}
				Panel->RequestError.Reset();
				Panel->BatchNotice = TEXT("실행 상태를 초기화했습니다. 이전 진단 기록은 유지됩니다.");
			}
			else
			{
				ClearDiagnostics(*Panel);
			}
			return;
		}

		if (Panel->QueuedStartIndex != INDEX_NONE)
		{
			const int32 TargetIndex = Panel->QueuedStartIndex;
			Panel->QueuedStartIndex = INDEX_NONE;
			StartEntryTest(World, *Panel, TargetIndex);
			return;
		}

		if (!Panel->bBatchRunning || bManagerBusy)
		{
			return;
		}
		if (bAnotherWorld)
		{
			FinishBatch(*Panel, TEXT("시험 월드가 변경되어 배치를 중단했습니다."));
			return;
		}

		// 이전 시나리오 종료와 정리 성공을 확인한 후 다음 시나리오를 시작합니다.
		const int32 PreviousIndex = GetActiveBatchEntry(*Panel);
		if (Panel->BatchIndex != INDEX_NONE)
		{
			if (!Panel->Entries.IsValidIndex(PreviousIndex) || !RecordBatchResult(*Panel))
			{
				FinishBatch(*Panel, TEXT("이번 실행의 종료 결과를 확인하지 못해 배치를 중단했습니다. Output Log를 확인하세요."));
				return;
			}
			const FTestEntry& Previous = Panel->Entries[PreviousIndex];
			if (!Previous.Diagnostic.bCleanupSucceeded)
			{
				FinishBatch(*Panel, FString::Printf(TEXT("정리 실패로 배치 즉시 중단: %s"), *Previous.ActorName));
				return;
			}
		}

		const int32 NextIndex = Panel->BatchIndex + 1;
		if (!Panel->BatchTargets.IsValidIndex(NextIndex))
		{
			FinishBatch(*Panel, TEXT("순차 배치 실행이 완료되었습니다."));
			return;
		}
		Panel->BatchIndex = NextIndex;
		const int32 EntryIndex = Panel->BatchTargets[NextIndex];
		// 배치가 진행되어도 사용자가 열어 둔 진단의 선택은 유지합니다.
		if (!StartEntryTest(World, *Panel, EntryIndex))
		{
			FinishBatch(*Panel, TEXT("시험 시작 요청에 실패하여 배치를 중단했습니다."));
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

		static const GameQA::FGameQADashboardConfig Config = {
			"Pet QA | Compact v3###PetAI_CompactDashboard_v3", "Pet QA",
			"L_PetCommands",
			"L_PetCommands에 배치된 APetCommandsFunctionalTest 액터가 없습니다.",
			"Alt+Q: ImGui 입력 전환  |  Saved/Logs/BornToEndure.log",
			"Module: BornToEndurePetAITests  |  Map: L_PetCommands"
		};
		IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
		const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
		GameQA::FGameQADashboardView View{ Config, Panel->Phases, Panel->BatchResults, Panel->RequestError, Panel->BatchNotice };
		View.Entries.Reserve(Panel->Entries.Num());
		for (const FTestEntry& Entry : Panel->Entries)
		{
			View.Entries.Add(&Entry);
		}
		View.bAnotherWorld = !IsFunctionalTestWorld(World) || (Manager && Manager->GetOuter() != World);
		View.bBusy = (Manager && Manager->IsRunning()) || FunctionalTesting.IsActivationPending();
		View.bBatchRunning = Panel->bBatchRunning;
		View.bHasQueuedRequest = Panel->QueuedStartIndex != INDEX_NONE || Panel->bAbortQueued || Panel->bResetQueued || Panel->bClearQueued;
		View.bCanAbort = !View.bAnotherWorld && !Panel->bAbortQueued
			&& (View.bBusy || View.bBatchRunning || Panel->QueuedStartIndex != INDEX_NONE);
		View.BatchTargetCount = Panel->BatchTargets.Num();
		View.BatchTargets = &Panel->BatchTargets;
		View.PendingEntryIndex = Panel->QueuedStartIndex;
		// 현재 실행 대상은 선택 상태와 무관합니다. 실제 실행 Actor를 우선합니다.
		if (!View.bAnotherWorld)
		{
			for (int32 Index = 0; Index < Panel->Entries.Num(); ++Index)
			{
				const APetCommandsFunctionalTest* Test = Panel->Entries[Index].Test.Get();
				if (IsValid(Test) && Test->IsRunning())
				{
					View.ActiveEntryIndex = Index;
					break;
				}
			}
			if (View.ActiveEntryIndex == INDEX_NONE)
			{
				View.ActiveEntryIndex = Panel->bBatchRunning ? GetActiveBatchEntry(*Panel) : Panel->QueuedStartIndex;
			}
		}
		View.BatchElapsedSeconds = Panel->bBatchRunning ? FMath::Max(0.0, FPlatformTime::Seconds() - Panel->BatchStartedAt) : Panel->BatchElapsedSeconds;

		ApplyDashboardAction(*Panel, GameQA::DrawDashboard(View, *Panel));
	}

	// 렌더러의 명령은 기존 World Tick 큐와 배치 실행 경로로만 전달합니다.
	void ApplyDashboardAction(FTestPanel& Panel, const GameQA::FGameQADashboardAction& Action)
	{
		using ECommand = GameQA::EGameQADashboardCommand;
		switch (Action.Command)
		{
		case ECommand::RunAll: QueueBatch(Panel, false); break;
		case ECommand::RunSelected:
			if (Panel.Entries.IsValidIndex(Action.EntryIndex))
			{
				Panel.BatchNotice.Reset();
				Panel.QueuedStartIndex = Action.EntryIndex;
			}
			break;
		case ECommand::RetryFailed: QueueBatch(Panel, true); break;
		case ECommand::Abort: Panel.bAbortQueued = true; break;
		case ECommand::Reset: Panel.bResetQueued = true; break;
		case ECommand::ClearDiagnostics: Panel.bClearQueued = true; break;
		default: break;
		}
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
