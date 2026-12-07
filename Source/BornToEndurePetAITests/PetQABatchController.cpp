/**
 * @file PetQABatchController.cpp
 * @brief Pet QA 대시보드의 환경 자격 판정, PetTest/격리 레벨 배치 실행 및 정리 실패 잠금을 구현합니다.
 */
#include "PetQABatchController.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FunctionalTestingManager.h"
#include "FunctionalTestingModule.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "NavigationSystem.h"
#include "UObject/Package.h"
#include "imgui.h"

namespace
{
	const TCHAR* IsolatedLevelPackagePath = TEXT("/Game/Tests/PetAI/L_PetCommands");
	const TCHAR* PetTestLevelPackagePath = TEXT("/Game/Maps/PetTest");
	const TCHAR* PilotDataAssetObjectPath = TEXT("/Game/Data/Pets/DA_Pet_AI_Pilot.DA_Pet_AI_Pilot");

	bool IsValidActiveFunctionalWorld(const UWorld* World)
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

	FVector ResolvePetTestAnchorLocation(UWorld* World)
	{
		if (!IsValid(World))
		{
			return FVector::ZeroVector;
		}
		FVector Candidate = FVector(0.f, 0.f, 120.f);
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* Pawn = PC->GetPawnOrSpectator())
			{
				Candidate = Pawn->GetActorLocation() + FVector(200.f, 0.f, 0.f);
			}
		}
		if (const UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
		{
			FNavLocation Projected;
			if (NavSys->ProjectPointToNavigation(Candidate, Projected, FVector(500.f, 500.f, 500.f)))
			{
				return Projected.Location + FVector(0.f, 0.f, 90.f);
			}
		}
		return Candidate;
	}
}

FString FPetQABatchController::GetPhaseFromScenarioId(FName ScenarioId)
{
	const FString Id = ScenarioId.ToString();
	if (Id.Len() >= 3 && Id[0] == TCHAR('T') && FChar::IsDigit(Id[1]) && FChar::IsDigit(Id[2]))
	{
		return FString::Printf(TEXT("P%s"), *Id.Mid(1, 2));
	}
	return TEXT("Other");
}

FString FPetQABatchController::GetShortIdFromScenarioId(FName ScenarioId)
{
	FString ShortId = ScenarioId.ToString();
	int32 Underscore = INDEX_NONE;
	if (ShortId.FindChar(TCHAR('_'), Underscore))
	{
		ShortId = ShortId.Left(Underscore);
	}
	return ShortId;
}

const TArray<FPetQAScenarioSpec>& FPetQABatchController::GetRegisteredScenarioSpecs()
{
	static const TArray<FPetQAScenarioSpec> Specs = []()
	{
		TArray<FPetQAScenarioSpec> List;
		const auto AddSpec = [&List](FName Id, const TCHAR* ActorName, const TCHAR* Title, const TCHAR* Purpose,
			const TCHAR* Prereq, const TCHAR* Expected, EPetQAEnvironmentEligibility Eligibility, float TimeoutSec = 30.f)
		{
			FPetQAScenarioSpec Spec;
			Spec.ScenarioId = Id;
			Spec.ActorName = ActorName;
			Spec.Phase = GetPhaseFromScenarioId(Id);
			Spec.ShortId = GetShortIdFromScenarioId(Id);
			Spec.Title = Title;
			Spec.Purpose = Purpose;
			Spec.Prerequisites = Prereq;
			Spec.Expected = Expected;
			Spec.Eligibility = Eligibility;
			Spec.DefaultTimeoutSeconds = TimeoutSec;
			List.Add(MoveTemp(Spec));
		};

		using EElig = EPetQAEnvironmentEligibility;
		AddSpec(TEXT("T03b_IdleDowned"), TEXT("FT_PetCommands_T03b"),
			TEXT("T03b · Idle 및 Downed 검증"),
			TEXT("단일 StateTree Brain의 Idle 유지, Downed 정지·명령 거부, 초기 HP 0 등록을 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, DA_Pet_AI_Pilot"),
			TEXT("Idle 변위 허용오차 이내, Downed 명령 거부, 제거 후 목록 0"),
			EElig::SafeInPetTestAndIsolated, 10.f);
		AddSpec(TEXT("T04_FollowGuardRecall"), TEXT("FT_PetCommands_T04_Return"),
			TEXT("T04 · Follow/Guard/Recall/Free 기본 복귀"),
			TEXT("4마리 대형 복귀, Guard+Stop, 무효 Guard 보존, Recall 성공/실패, 자율 복구, Free+Stop을 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 기본 NavMesh"),
			TEXT("4슬롯 도착, Guard 보존, Recall 결과 1회, 오프 NavMesh 복구"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		AddSpec(TEXT("T04a_BoundaryHysteresis"), TEXT("FT_PetCommands_T04a_Boundary"),
			TEXT("T04a · 경계 반복 교차 및 히스테리시스"),
			TEXT("도착 반경 내 진행 경로 유지와 소폭 Owner 이동 시 불필요한 재요청 0회를 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 기본 NavMesh, 4마리 활성"),
			TEXT("도착 반경 내 경로 유지, 미세 왕복 revision 불변, 재이탈 정상 복귀"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		AddSpec(TEXT("T04cd_DisconnectedAndOffset"), TEXT("FT_PetCommands_T04cd_Terrain"),
			TEXT("T04c/T04d · 단절 섬 복구 및 협소 단차"),
			TEXT("단절 NavMesh 부분 경로·Recall PathFailed·자율 복구와 협소 단차 Guard 보존을 검증합니다."),
			TEXT("L_PetCommands 전용: PetAI_P04Fixture_IslandA/IslandB/NarrowLedge 배치 및 Nav 빌드"),
			TEXT("단절 Recall PathFailed 1회, 복귀 후 자율 회복, 무효 Guard 시 Anchor 보존"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T04f_RoamProvider"), TEXT("FT_PetCommands_T04f_Roam"),
			TEXT("T04f · 제한된 배회 후보 공급자"),
			TEXT("도달 가능한 배회 후보 반환(MinRoamDistance 이상)과 MaxRoamAttempts 상한 중단을 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 기본 NavMesh"),
			TEXT("유효 후보 거리·완전 경로 통과, 불가 조건에서 정확히 MaxRoamAttempts 회 중단"),
			EElig::SafeInPetTestAndIsolated, 25.f);
		AddSpec(TEXT("T05a_TargetRetention"), TEXT("FT_PetCommands_T05a_TargetRetention"),
			TEXT("T05a · 펫 중심 적 탐지 및 대상 유지"),
			TEXT("더 가까운 신규 적 출현 시 기존 유효 대상 유지, 기존 대상 비활성화 시 재선택, 플레이어 원거리 Free 펫 자체 탐지를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand, 기본 NavMesh"),
			TEXT("기존 적 A 유지 → A 비활성화 후 B 재선택 → 원거리 Free 펫 적 C 탐지·교전"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T05b_GuardCombatAndStop"), TEXT("FT_PetCommands_T05b_GuardCombat"),
			TEXT("T05b · Guard 자율 전투·LOS 장애물 및 Stop"),
			TEXT("Guard 경계 외부 ProvenOutside 배제, 동적 LOS 장애물 회피, Return↔Attack 왕복 0회 및 Stop 이후 신규 자율 발사 0회를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand, 기본 NavMesh (장애물 동적 스폰)"),
			TEXT("유효 경로·LOS·Guard 내부에서만 발사, 왕복 0회, Stop 후 신규 발사 0회"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T05e_FreeRoamCombat"), TEXT("FT_PetCommands_T05e_FreeRoam"),
			TEXT("T05e · Free 배회·전투 선점·재개 및 Stop/Recall"),
			TEXT("Free 배회 시작 → 적 출현 시 배회 취소·교전 → 적 제거 후 배회 재개 → Stop Idle → Recall 우선 실행을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand, 기본 NavMesh"),
			TEXT("배회 → 전투 선점 → 배회 재개 → Stop 정지 → Recall 복귀 완료"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T06b_CastProtection"), TEXT("FT_PetCommands_T06b_CastProtection"),
			TEXT("T06b · 시전 보호 구간 및 접근 중 Recall 취소"),
			TEXT("Guard 지연 시전 중 Stop→Guard→Recall 보류·완료와 시전 전 접근 중 Recall 취소(시전/쿨다운 0)를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Casting 포함), 기본 NavMesh"),
			TEXT("시전 1회 완료 후 보류 Recall 실행·최신 Guard+Stop 유지, 접근 취소 시 시전/쿨다운 0"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T06e_StopSkillTactics"), TEXT("FT_PetCommands_T06e_StopSkillTactics"),
			TEXT("T06e · 전투 허용 Guard 경계 및 Guard+Stop 외부 스킬 접근(D02)"),
			TEXT("전투 허용 Guard 경계 외부 PathFailed(D07)와 Guard+Stop 외부 접근·시전·Follow 복귀(D02)를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Casting 포함), 기본 NavMesh"),
			TEXT("전투 허용 Guard 실패 시 전술/쿨다운 유지, D02 완료 후 Follow+Stop 해제"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T06g_SkillApproachInvalidation"), TEXT("FT_PetCommands_T06g_SkillApproachInvalidation"),
			TEXT("T06g · 스킬 접근 중 유효 스킬 교체 및 대상 무효화"),
			TEXT("수동 적 스킬 접근 중 유효 스킬 교체(SkillUnavailable)와 대상 세대 상실(TargetLost) 시 시전/쿨다운 0을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Casting 포함), 기본 NavMesh"),
			TEXT("교체·상실 시 타 스킬 시전 0, 쿨다운 0, 기존 Stop 설정 보존"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T07a_DirectAttackTactics"), TEXT("FT_PetCommands_T07a_DirectAttackTactics"),
			TEXT("T07a · Follow/Free 직접 AttackTarget 및 경계 우회·재개"),
			TEXT("Follow 경계 외부 적 B 직접 공격 중 근접 적 C 출현 시 대상 유지, 실제 처치 완료 후 Follow 복귀 및 Free 배회 재개를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("Follow 경계 우회·B 유지·확정 처치 후 Follow 복귀, Free 처치 후 Roaming 재개"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07b_GuardDirectAttackBatch"), TEXT("FT_PetCommands_T07b_GuardDirectAttackBatch"),
			TEXT("T07b · Guard 직접 Attack 1-batch 검사·실패 분류 및 백오프"),
			TEXT("Guard 내부 사격, ProvenOutside/SearchExhausted 분리, 주문당 1배치 제한, Guard/마커 보존, 공용 백오프 및 신규 주문 1배치 허용을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("주문당 배치=1, ProvenOutside≠SearchExhausted, Guard 보존, 백오프 억제·해제"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07d_RecallReplacementAndSkill"), TEXT("FT_PetCommands_T07d_RecallReplacementAndSkill"),
			TEXT("T07d · Focus 독립성, Recall 대체, D08 스킬 후 공격 재개 및 D01 Stop 유지"),
			TEXT("Focus 변경 중 Recall 유지, AttackTarget의 Recall 대체, 수동 스킬 후 공격 재개(D08) 및 단독 직접 공격 완료 후 Stop 유지(D01)를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("Focus 전환 0, Recall 대체, D08 재개 완료, D01 Stop 보존"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07e_AttackDuringAutoReturn"), TEXT("FT_PetCommands_T07e_AttackDuringAutoReturn"),
			TEXT("T07e · 자율 Returning 중 직접 AttackTarget 대체 및 구 이동 완료 무효화"),
			TEXT("Follow 자율 복귀 중 AttackTarget B가 기존 이동을 취소하고 주입된 구 완료 통지를 무시한 뒤 처치 후 Follow 경계를 재평가하는지 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("기존 이동 취소, 구 완료 통지 무시, B 처치 완료 후 Follow 경계 복귀"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07g_DirectInteractionPriority"), TEXT("FT_PetCommands_T07g_DirectInteractionPriority"),
			TEXT("T07g · 직접 InteractTarget 우선순위, D06 경계 예외, 피격 처리 및 D05 보존"),
			TEXT("Guard+Stop 및 근접 적 환경에서 경계 외부 시험 대상에 D06 우회 접근, 피격 정상 처리, 자율 발사/스킬 0, 1회 완료 및 Guard+Stop 보존을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("접근·실행 중 자율 공격/스킬 0, 피격 반영, 1회 완료, Guard+Stop 유지"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07h_InteractionCancellation"), TEXT("FT_PetCommands_T07h_InteractionCancellation"),
			TEXT("T07h · 직접 상호작용 접근 대체, 취소 가능/불가 보호, Downed 예약 유지 및 지연 콜백 펜싱"),
			TEXT("2마리 Pet과 시험 대상으로 접근 대체 예약 해제, 취소 가능 확인, 취소 불가 보류·Downed 예약 유지·실제 종료 후 2번 Pet 성공을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh, 2마리 활성"),
			TEXT("접근/취소 예약 해제, 보호 구간 2번 Pet 거부 후 실제 종료 시 성공, 지연 콜백 영향 0"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T07i_SkillGuardInteractCrossover"), TEXT("FT_PetCommands_T07i_SkillGuardInteractCrossover"),
			TEXT("T07i · 스킬·Guard·직접 상호작용 교차 및 공격 재개 판정"),
			TEXT("Guard+Stop 시전 중 InteractTarget 보류·D02 억제·실행, 스킬 접근 실패 D07 보존, 스킬 종료 후 유효/무효 Attack 재개 분기를 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용, ST_PetCommand (Interacting 포함), 기본 NavMesh"),
			TEXT("시전 보호·D02 억제·Guard+Stop 보존, 유효 공격 재개·무효 대상 TargetLost"),
			EElig::IsolatedLevelOnly, 35.f);
		AddSpec(TEXT("T08a_SelectionAndSkillKeys"), TEXT("FT_PetCommands_T08a_SelectionAndSkillKeys"),
			TEXT("T08a · 슬롯 1~4·전체 선택 및 혼합 UseSkill 결과 일치"),
			TEXT("4마리(Downed 1, 스킬 불가 1 포함)에서 개별·전체 UseSkill·빈 슬롯 선택 시 수신자 및 Accepted/Deferred/Rejected와 HUD·실행 결과 일치를 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 4마리 활성"),
			TEXT("수신 슬롯·결과가 HUD 스냅샷 및 실행 상태와 1:1 일치"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		AddSpec(TEXT("T08b_GuardMarkerLifetime"), TEXT("FT_PetCommands_T08b_GuardMarkerLifetime"),
			TEXT("T08b · Guard 마커 수명·동일 좌표 슬롯 분리·HUD 재생성 복원"),
			TEXT("두 Pet의 동일 좌표 Guard 지정, 좌표 변경, HUD 재생성 복원, 무효 지면 거부 시 기존 마커 보존, Reset/제거 후 잔류 0을 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 기본 NavMesh"),
			TEXT("슬롯별 마커 2개 유지, 무효 지면 거부 시 보존, Reset/제거 후 잔류 0"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		AddSpec(TEXT("T08c_InputIsolationAndHUD"), TEXT("FT_PetCommands_T08c_InputIsolationAndHUD"),
			TEXT("T08c · UI/ImGui/텍스트 포커스 입력 격리 및 HUD 결과 ID 일치"),
			TEXT("상점·상세·레벨업 보상·Slate 편집 텍스트·ImGui 캡처 중 게임플레이 Pet 명령 차단 및 복귀 후 HUD 결과 ID 일치를 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE"),
			TEXT("UI·ImGui 포커스 중 명령 0, 게임 복귀 후 명령 1, HUD/컨트롤러 결과 ID 일치"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		AddSpec(TEXT("T08d_FixtureReuseAndCleanupLatch"), TEXT("FT_PetCommands_T08d_FixtureReuseAndCleanupLatch"),
			TEXT("T08d · 격리 레벨 다중 픽스처 재사용 및 Cleanup 실패 잠금"),
			TEXT("동일 월드에서 연속 시나리오 정리 후 재실행 및 Cleanup 실패 주입 시 동일 월드 재시작 차단을 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용"),
			TEXT("정상 정리 후 재실행 성공, Cleanup 실패 후 동일 월드 재시작 차단"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T08f_BatchAbortCleanup"), TEXT("FT_PetCommands_T08f_BatchAbortCleanup"),
			TEXT("T08f · 배치 Abort 중단 및 후속 시나리오 시작 0회"),
			TEXT("실행 중 Abort 요청 시 활성 Pet/대상 액터를 정리하고 Aborted 기록 후 다음 시나리오 실행을 차단하는지 검증합니다."),
			TEXT("L_PetCommands 격리 레벨 전용"),
			TEXT("진행 중 액터·요청 정리 완료, Aborted 기록, 후속 실행 0"),
			EElig::IsolatedLevelOnly, 30.f);
		AddSpec(TEXT("T08g_FocusAttackIndependence"), TEXT("FT_PetCommands_T08g_FocusAttackIndependence"),
			TEXT("T08g · 분리 Focus/Attack 입력 독립성 및 복합 입력 실패 차단"),
			TEXT("적 A 지정→공격 후 Focus만 B로 변경 시 기존 A 행동 보존, B 스킬 독립 Payload, 무효 대상 복합 입력 시 신규 발사 0을 검증합니다."),
			TEXT("L_PetCommands 또는 PetTest PIE, 기본 NavMesh"),
			TEXT("Focus 변경 중 기존 A 공격 유지, B 스킬 독립, 실패한 복합 입력 발사 0"),
			EElig::SafeInPetTestAndIsolated, 30.f);
		return List;
	}();
	return Specs;
}

const FPetQAScenarioSpec* FPetQABatchController::FindScenarioSpec(FName ScenarioId)
{
	for (const FPetQAScenarioSpec& Spec : GetRegisteredScenarioSpecs())
	{
		if (Spec.ScenarioId == ScenarioId)
		{
			return &Spec;
		}
	}
	return nullptr;
}

EPetQAWorldKind FPetQABatchController::ClassifyWorld(const UWorld* World)
{
	if (!IsValid(World) || !World->GetOutermost())
	{
		return EPetQAWorldKind::Unsupported;
	}

	const FString PackagePath = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
	if (PackagePath == IsolatedLevelPackagePath)
	{
		return EPetQAWorldKind::IsolatedLevel;
	}
	if (PackagePath == PetTestLevelPackagePath)
	{
		return EPetQAWorldKind::PetTest;
	}
	return EPetQAWorldKind::Unsupported;
}

EPetQAEnvironmentEligibility FPetQABatchController::GetScenarioEligibility(FName ScenarioId)
{
	if (const FPetQAScenarioSpec* Spec = FindScenarioSpec(ScenarioId))
	{
		return Spec->Eligibility;
	}
	return EPetQAEnvironmentEligibility::IsolatedLevelOnly;
}

FString FPetQABatchController::GetIsolatedLevelRoutingReason(FName ScenarioId)
{
	return FString::Printf(
		TEXT("PetTest 환경 미지원(격리 레벨 전용: %s): /Game/Tests/PetAI/L_PetCommands 에서 실행하세요"),
		*ScenarioId.ToString());
}

GameQA::EGameQATestState FPetQABatchController::ToQAState(EPetAIScenarioStage Stage)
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
	case EPetAIScenarioStage::VerifyInputSelectionAndSkill:
	case EPetAIScenarioStage::VerifyGuardMarkerLifetime:
	case EPetAIScenarioStage::VerifyInputIsolationAndHUD:
	case EPetAIScenarioStage::VerifyFixtureReuseAndCleanupLatch:
	case EPetAIScenarioStage::VerifyBatchAbortCleanup:
	case EPetAIScenarioStage::VerifyFocusAttackIndependence:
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

void FPetQABatchController::InitializePanel(UWorld* World, FPanelState& Panel)
{
	Panel.WorldKind = ClassifyWorld(World);
	Panel.Entries.Reset();
	Panel.Phases.Reset();
	Panel.RequestError.Reset();
	Panel.BatchNotice.Reset();
	Panel.QueuedStartIndex = INDEX_NONE;
	Panel.bBatchRunning = false;
	Panel.BatchTargets.Reset();
	Panel.BatchResults.Reset();
	Panel.BatchIndex = INDEX_NONE;
	Panel.bAbortQueued = false;
	Panel.bResetQueued = false;
	Panel.bClearQueued = false;
	Panel.PetTestActiveEntryIndex = INDEX_NONE;
	Panel.bWorldRequiresReinit = World ? FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World) : false;

	if (Panel.WorldKind == EPetQAWorldKind::IsolatedLevel && IsValid(World))
	{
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
			Entry.Phase = GetPhaseFromScenarioId(Entry.ScenarioId);
			Entry.ShortId = GetShortIdFromScenarioId(Entry.ScenarioId);
			Entry.Eligibility = GetScenarioEligibility(Entry.ScenarioId);
			Entry.DefaultTimeoutSeconds = Test->TimeLimit > 0.f ? Test->TimeLimit : 30.f;

			if (const FPetQAScenarioSpec* Spec = FindScenarioSpec(Entry.ScenarioId))
			{
				Entry.Title = Spec->Title;
				Entry.Purpose = Spec->Purpose;
				Entry.Prerequisites = Spec->Prerequisites;
				Entry.Expected = Spec->Expected;
			}
			else
			{
				Entry.Title = Entry.ScenarioId.ToString();
				Entry.Purpose = TEXT("배치된 APetCommandsFunctionalTest의 ScenarioId를 실행합니다.");
				Entry.Prerequisites = TEXT("L_PetCommands PIE");
				Entry.Expected = TEXT("시나리오별 자동 단언 통과");
			}
			Panel.Phases.AddUnique(Entry.Phase);
			Panel.Entries.Add(MoveTemp(Entry));
		}
	}
	else if (Panel.WorldKind == EPetQAWorldKind::PetTest)
	{
		Panel.PetTestRunner = MakeUnique<FPetAIWorldScenarioRunner>();
		for (const FPetQAScenarioSpec& Spec : GetRegisteredScenarioSpecs())
		{
			FTestEntry Entry;
			Entry.ActorName = Spec.ActorName;
			Entry.ScenarioId = Spec.ScenarioId;
			Entry.Phase = Spec.Phase;
			Entry.ShortId = Spec.ShortId;
			Entry.Title = Spec.Title;
			Entry.Purpose = Spec.Purpose;
			Entry.Prerequisites = Spec.Prerequisites;
			Entry.Expected = Spec.Expected;
			Entry.Eligibility = Spec.Eligibility;
			Entry.DefaultTimeoutSeconds = Spec.DefaultTimeoutSeconds;
			Panel.Phases.AddUnique(Entry.Phase);
			Panel.Entries.Add(MoveTemp(Entry));
		}
		Panel.BatchNotice = TEXT("PetTest 모드: 안전 시나리오만 직접 실행하며 격리 전용 시나리오는 Skipped(L_PetCommands 안내)로 기록합니다.");
	}

	// 기존 Run All의 ActorName 순서를 유지합니다. 필터는 이 배열을 변경하지 않습니다.
	Panel.Entries.Sort([](const FTestEntry& A, const FTestEntry& B)
	{
		return A.ActorName < B.ActorName;
	});
	Panel.Phases.Sort();
	Panel.SelectedIndex = Panel.Entries.Num() > 0 ? FMath::Clamp(Panel.SelectedIndex, 0, Panel.Entries.Num() - 1) : 0;
}

void FPetQABatchController::CleanupPanel(UWorld* World, FPanelState& Panel)
{
	if (Panel.PetTestRunner && Panel.PetTestRunner->IsRunning())
	{
		Panel.PetTestRunner->AbortScenario(TEXT("월드 정리 또는 패널 종료로 시나리오 중단"));
	}
	Panel.PetTestRunner.Reset();
	Panel.PetTestActiveEntryIndex = INDEX_NONE;
	Panel.bBatchRunning = false;
	Panel.QueuedStartIndex = INDEX_NONE;
}

int32 FPetQABatchController::GetActiveBatchEntry(const FPanelState& Panel)
{
	return Panel.BatchTargets.IsValidIndex(Panel.BatchIndex) ? Panel.BatchTargets[Panel.BatchIndex] : INDEX_NONE;
}

bool FPetQABatchController::IsExecutionBusy(const UWorld* World, const FPanelState& Panel, bool& OutAnotherWorld)
{
	OutAnotherWorld = false;
	if (Panel.WorldKind == EPetQAWorldKind::PetTest)
	{
		OutAnotherWorld = World && !IsValidActiveFunctionalWorld(World);
		return Panel.PetTestRunner && Panel.PetTestRunner->IsRunning();
	}

	IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
	const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
	OutAnotherWorld = !IsValidActiveFunctionalWorld(World) || (Manager && Manager->GetOuter() != World);
	return FunctionalTesting.IsActivationPending() || (Manager && Manager->IsRunning());
}

void FPetQABatchController::SyncDiagnostics(const UWorld* World, FPanelState& Panel)
{
	if (World && FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World))
	{
		Panel.bWorldRequiresReinit = true;
	}

	if (Panel.WorldKind == EPetQAWorldKind::PetTest)
	{
		if (Panel.PetTestRunner && Panel.Entries.IsValidIndex(Panel.PetTestActiveEntryIndex))
		{
			FTestEntry& Entry = Panel.Entries[Panel.PetTestActiveEntryIndex];
			const FPetAIScenarioStatus Status = Panel.PetTestRunner->GetStatus();
			if (Status.Stage != EPetAIScenarioStage::Waiting)
			{
				if (Entry.bAwaitingFreshExecutionId && Status.ExecutionId != Entry.PreviousExecutionId)
				{
					Entry.bAwaitingFreshExecutionId = false;
				}
				Entry.Diagnostic.LastStage = ToQAState(Status.Stage);
				Entry.Diagnostic.ExecutionId = Entry.bAwaitingFreshExecutionId ? FGuid() : Status.ExecutionId;
				Entry.Diagnostic.ElapsedSeconds = Status.ElapsedSeconds;
				Entry.Diagnostic.TimeoutSeconds = Status.TimeoutSeconds;
				Entry.Diagnostic.bCleanupSucceeded = Status.bCleanupSucceeded;
				Entry.Diagnostic.Summary = Status.Summary;
				Entry.Diagnostic.LiveDetail = Status.LiveDetail;
			}
		}
		return;
	}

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

void FPetQABatchController::ClearDiagnostics(FPanelState& Panel)
{
	for (FTestEntry& Entry : Panel.Entries)
	{
		if (const APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
		{
			const FPetAIScenarioStatus Status = Test->GetScenarioStatus();
			Entry.bIgnoreClearedResult = GameQA::IsTerminalStage(ToQAState(Status.Stage));
			Entry.ClearedExecutionId = Status.ExecutionId;
			Entry.ClearedStage = Status.Stage;
			Entry.ClearedSummary = Status.Summary;
		}
		Entry.Diagnostic = GameQA::FGameQATestDiagnostic();
	}
	Panel.BatchTargets.Reset();
	Panel.BatchResults.Reset();
	Panel.BatchIndex = INDEX_NONE;
	Panel.BatchStartedAt = 0.0;
	Panel.BatchElapsedSeconds = 0.0;
	Panel.RequestError.Reset();
	Panel.BatchNotice = TEXT("진단 기록을 삭제했습니다.");
}

void FPetQABatchController::MarkEntrySkippedForEnvironment(FPanelState& Panel, int32 Index)
{
	if (!Panel.Entries.IsValidIndex(Index))
	{
		return;
	}
	FTestEntry& Entry = Panel.Entries[Index];
	Entry.bIgnoreClearedResult = false;
	Entry.bAwaitingFreshExecutionId = false;
	Entry.Diagnostic = GameQA::FGameQATestDiagnostic();
	Entry.Diagnostic.LastStage = GameQA::EGameQATestState::Skipped;
	Entry.Diagnostic.ExecutionId = FGuid::NewGuid();
	Entry.Diagnostic.bCleanupSucceeded = true;
	Entry.Diagnostic.Summary = GetIsolatedLevelRoutingReason(Entry.ScenarioId);
	Entry.Diagnostic.LiveDetail = TEXT("환경 자격 검사: L_PetCommands 전용");
}

bool FPetQABatchController::StartEntryTest(UWorld* World, FPanelState& Panel, int32 Index)
{
	if (!Panel.Entries.IsValidIndex(Index))
	{
		Panel.RequestError = TEXT("유효하지 않은 시험 인덱스입니다.");
		return false;
	}
	if (Panel.bWorldRequiresReinit || (World && FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World)))
	{
		LatchCleanupFailure(World, Panel, Panel.Entries[Index].ActorName);
		return false;
	}

	FTestEntry& Entry = Panel.Entries[Index];
	if (Panel.WorldKind == EPetQAWorldKind::PetTest)
	{
		if (Entry.Eligibility == EPetQAEnvironmentEligibility::IsolatedLevelOnly)
		{
			MarkEntrySkippedForEnvironment(Panel, Index);
			Panel.BatchNotice = Entry.Diagnostic.Summary;
			return true;
		}
		if (!Panel.PetTestRunner)
		{
			Panel.PetTestRunner = MakeUnique<FPetAIWorldScenarioRunner>();
		}
		if (Panel.PetTestRunner->IsRunning() || !IsValid(World) || !IsValidActiveFunctionalWorld(World))
		{
			Panel.RequestError = TEXT("PetTest 시나리오를 시작할 수 없습니다. 현재 실행 상태를 확인하세요.");
			return false;
		}
		UPetBaseDataAsset* PilotData = LoadObject<UPetBaseDataAsset>(nullptr, PilotDataAssetObjectPath);
		if (!IsValid(PilotData))
		{
			Panel.RequestError = TEXT("DA_Pet_AI_Pilot 로드에 실패했습니다.");
			return false;
		}

		Panel.RequestError.Reset();
		Entry.PreviousExecutionId = Panel.PetTestRunner->GetExecutionId();
		Panel.PetTestRunner->ResetStatus();
		Panel.PetTestRunner->BeginAttempt(Entry.ScenarioId, Entry.DefaultTimeoutSeconds);
		Entry.bAwaitingFreshExecutionId = false;
		Entry.bIgnoreClearedResult = false;
		Entry.Diagnostic = GameQA::FGameQATestDiagnostic();

		FString StartError;
		const FVector Anchor = ResolvePetTestAnchorLocation(World);
		if (!Panel.PetTestRunner->StartScenarioInPetTest(World, PilotData, Anchor, StartError))
		{
			Entry.Diagnostic.LastStage = GameQA::EGameQATestState::Failed;
			Entry.Diagnostic.ExecutionId = Panel.PetTestRunner->GetExecutionId();
			Entry.Diagnostic.Summary = StartError;
			Entry.Diagnostic.bCleanupSucceeded = !FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World);
			Panel.RequestError = StartError;
			if (!Entry.Diagnostic.bCleanupSucceeded)
			{
				LatchCleanupFailure(World, Panel, Entry.ActorName);
			}
			return false;
		}

		Panel.PetTestActiveEntryIndex = Index;
		Entry.Diagnostic.LastStage = GameQA::EGameQATestState::Preparing;
		Entry.Diagnostic.ExecutionId = Panel.PetTestRunner->GetExecutionId();
		return true;
	}

	APetCommandsFunctionalTest* Test = Entry.Test.Get();
	IFunctionalTestingModule& FunctionalTesting = IFunctionalTestingModule::Get();
	const UFunctionalTestingManager* Manager = FunctionalTesting.GetCurrentManager();
	if (!IsValid(Test) || !Test->IsEnabled() || Test->IsRunning() || GIsAutomationTesting
		|| !IsValidActiveFunctionalWorld(World) || FunctionalTesting.IsActivationPending()
		|| (Manager && (Manager->GetOuter() != World || Manager->IsRunning())))
	{
		Panel.RequestError = TEXT("시험을 시작할 수 없습니다. 시험 Actor와 기존 실행 상태를 확인하세요.");
		return false;
	}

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
	Entry.Diagnostic = GameQA::FGameQATestDiagnostic();
	return true;
}

bool FPetQABatchController::QueueBatch(FPanelState& Panel, bool bRetryOnly)
{
	if (Panel.bWorldRequiresReinit)
	{
		Panel.RequestError = TEXT("이전 정리 실패로 후속 실행이 차단되었습니다. 월드를 재초기화(PIE 재시작)하세요.");
		return false;
	}
	if (Panel.bBatchRunning || Panel.QueuedStartIndex != INDEX_NONE || Panel.PetTestActiveEntryIndex != INDEX_NONE)
	{
		Panel.RequestError = TEXT("이미 배치가 실행 중이거나 대기 중입니다. 중복 배치 요청을 거부했습니다.");
		return false;
	}

	// 표시/검색 필터와 무관하게 전체 항목(또는 실패/시간초과 항목)을 원본 순서로 큐잉
	TArray<int32> NextTargets;
	for (int32 Index = 0; Index < Panel.Entries.Num(); ++Index)
	{
		if (!bRetryOnly || GameQA::IsFailure(Panel.Entries[Index].Diagnostic.LastStage))
		{
			NextTargets.Add(Index);
		}
	}
	if (NextTargets.IsEmpty())
	{
		Panel.RequestError = bRetryOnly ? TEXT("재실행할 실패 또는 시간 초과 항목이 없습니다.") : TEXT("실행할 시나리오가 없습니다.");
		return false;
	}

	Panel.BatchTargets = MoveTemp(NextTargets);
	Panel.BatchResults.Reset();
	Panel.BatchIndex = INDEX_NONE;
	Panel.BatchElapsedSeconds = 0.0;
	Panel.BatchStartedAt = FPlatformTime::Seconds();
	Panel.bBatchRunning = true;
	Panel.RequestError.Reset();
	Panel.BatchNotice = bRetryOnly ? TEXT("실패 및 시간 초과 시험을 순차 재실행합니다.") : TEXT("전체 시험을 순차 실행합니다.");
	return true;
}

void FPetQABatchController::FinishBatch(FPanelState& Panel, const FString& Notice)
{
	if (Panel.bBatchRunning)
	{
		Panel.BatchElapsedSeconds = FMath::Max(0.0, FPlatformTime::Seconds() - Panel.BatchStartedAt);
	}
	Panel.bBatchRunning = false;
	Panel.BatchIndex = INDEX_NONE;
	Panel.BatchNotice = Notice;
}

bool FPetQABatchController::RecordBatchResult(FPanelState& Panel)
{
	const int32 Index = GetActiveBatchEntry(Panel);
	if (!Panel.Entries.IsValidIndex(Index) || Panel.BatchResults.Num() != Panel.BatchIndex)
	{
		return false;
	}
	const GameQA::EGameQATestState Stage = Panel.Entries[Index].Diagnostic.LastStage;
	if (!GameQA::IsTerminalStage(Stage))
	{
		return false;
	}
	Panel.BatchResults.Add(Stage);
	return true;
}

void FPetQABatchController::LatchCleanupFailure(UWorld* World, FPanelState& Panel, const FString& ActorOrScenarioName)
{
	Panel.bWorldRequiresReinit = true;
	Panel.QueuedStartIndex = INDEX_NONE;
	const FString Reason = ActorOrScenarioName.IsEmpty()
		? TEXT("정리 실패가 감지되어 후속 실행을 모두 차단했습니다. PIE를 종료하고 재초기화하세요.")
		: FString::Printf(TEXT("정리 실패로 배치 즉시 중단 및 재초기화 잠금: %s"), *ActorOrScenarioName);
	Panel.RequestError = Reason;
	FinishBatch(Panel, Reason);
}

void FPetQABatchController::TickPanel(UWorld* World, FPanelState& Panel, float DeltaSeconds)
{
	if (!IsValid(World) || World->bIsTearingDown)
	{
		return;
	}

	// PetTest 전용 러너 진행 및 완료 반영
	if (Panel.WorldKind == EPetQAWorldKind::PetTest && Panel.PetTestRunner && Panel.PetTestRunner->IsRunning())
	{
		const FPetAIScenarioResult StepResult = Panel.PetTestRunner->TickScenario(DeltaSeconds);
		SyncDiagnostics(World, Panel);
		if (StepResult.bFinished)
		{
			if (Panel.Entries.IsValidIndex(Panel.PetTestActiveEntryIndex))
			{
				FTestEntry& ActiveEntry = Panel.Entries[Panel.PetTestActiveEntryIndex];
				ActiveEntry.Diagnostic.LastStage = StepResult.bPassed ? GameQA::EGameQATestState::Passed
					: StepResult.bTimedOut ? GameQA::EGameQATestState::TimedOut
					: StepResult.bAborted ? GameQA::EGameQATestState::Aborted
					: StepResult.bSkipped ? GameQA::EGameQATestState::Skipped
					: GameQA::EGameQATestState::Failed;
				ActiveEntry.Diagnostic.ExecutionId = Panel.PetTestRunner->GetExecutionId();
				ActiveEntry.Diagnostic.bCleanupSucceeded = StepResult.bCleanupSucceeded;
				ActiveEntry.Diagnostic.Summary = StepResult.Summary;
			}
			Panel.PetTestActiveEntryIndex = INDEX_NONE;
			if (!StepResult.bCleanupSucceeded || FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World))
			{
				const FString FailedName = Panel.Entries.IsValidIndex(GetActiveBatchEntry(Panel))
					? Panel.Entries[GetActiveBatchEntry(Panel)].ActorName : TEXT("PetTest");
				if (Panel.bBatchRunning)
				{
					RecordBatchResult(Panel);
				}
				LatchCleanupFailure(World, Panel, FailedName);
				return;
			}
		}
	}
	else
	{
		SyncDiagnostics(World, Panel);
	}

	bool bAnotherWorld = false;
	const bool bBusy = IsExecutionBusy(World, Panel, bAnotherWorld);

	if (Panel.bAbortQueued)
	{
		Panel.QueuedStartIndex = INDEX_NONE;
		if (bAnotherWorld)
		{
			Panel.bAbortQueued = false;
			FinishBatch(Panel, TEXT("다른 월드의 시험은 중단할 수 없습니다."));
			return;
		}
		if (Panel.WorldKind == EPetQAWorldKind::PetTest)
		{
			if (Panel.PetTestRunner && Panel.PetTestRunner->IsRunning())
			{
				const FPetAIScenarioResult AbortRes = Panel.PetTestRunner->AbortScenario(TEXT("ImGui 사용자 중단 요청"));
				if (Panel.Entries.IsValidIndex(Panel.PetTestActiveEntryIndex))
				{
					FTestEntry& ActiveEntry = Panel.Entries[Panel.PetTestActiveEntryIndex];
					ActiveEntry.Diagnostic.LastStage = GameQA::EGameQATestState::Aborted;
					ActiveEntry.Diagnostic.ExecutionId = Panel.PetTestRunner->GetExecutionId();
					ActiveEntry.Diagnostic.bCleanupSucceeded = AbortRes.bCleanupSucceeded;
					ActiveEntry.Diagnostic.Summary = AbortRes.Summary;
				}
				Panel.PetTestActiveEntryIndex = INDEX_NONE;
				if (!AbortRes.bCleanupSucceeded)
				{
					Panel.bAbortQueued = false;
					if (Panel.bBatchRunning)
					{
						RecordBatchResult(Panel);
					}
					LatchCleanupFailure(World, Panel, TEXT("Abort Cleanup"));
					return;
				}
			}
		}
		else
		{
			for (FTestEntry& Entry : Panel.Entries)
			{
				if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
				{
					Test->RequestAbort(TEXT("ImGui 사용자 중단 요청"));
				}
			}
			if (IFunctionalTestingModule::Get().IsActivationPending())
			{
				return;
			}
		}

		Panel.bAbortQueued = false;
		SyncDiagnostics(World, Panel);
		if (Panel.bBatchRunning)
		{
			RecordBatchResult(Panel);
		}
		FinishBatch(Panel, TEXT("배치 및 실행이 중단되었습니다."));
		return;
	}

	if (Panel.bResetQueued || Panel.bClearQueued)
	{
		const bool bReset = Panel.bResetQueued;
		Panel.bResetQueued = false;
		Panel.bClearQueued = false;
		if (bBusy || bAnotherWorld || Panel.bBatchRunning)
		{
			Panel.RequestError = TEXT("시험 실행 중에는 상태 또는 진단을 초기화할 수 없습니다.");
			return;
		}
		Panel.QueuedStartIndex = INDEX_NONE;
		if (bReset)
		{
			if (Panel.WorldKind == EPetQAWorldKind::PetTest && Panel.PetTestRunner)
			{
				Panel.PetTestRunner->ResetStatus();
			}
			for (FTestEntry& Entry : Panel.Entries)
			{
				if (APetCommandsFunctionalTest* Test = Entry.Test.Get(); IsValid(Test))
				{
					Test->ResetRunnerState();
				}
			}
			if (!Panel.bWorldRequiresReinit)
			{
				Panel.RequestError.Reset();
			}
			Panel.BatchNotice = Panel.bWorldRequiresReinit
				? TEXT("실행 상태를 초기화했으나 이전 정리 실패로 재초기화가 필요합니다.")
				: TEXT("실행 상태를 초기화했습니다. 이전 진단 기록은 유지됩니다.");
		}
		else
		{
			ClearDiagnostics(Panel);
		}
		return;
	}

	if (Panel.QueuedStartIndex != INDEX_NONE)
	{
		const int32 TargetIndex = Panel.QueuedStartIndex;
		Panel.QueuedStartIndex = INDEX_NONE;
		StartEntryTest(World, Panel, TargetIndex);
		return;
	}

	if (!Panel.bBatchRunning || bBusy)
	{
		return;
	}
	if (bAnotherWorld)
	{
		FinishBatch(Panel, TEXT("시험 월드가 변경되어 배치를 중단했습니다."));
		return;
	}

	// 이전 시나리오 종료와 정리 성공을 확인한 후 다음 시나리오를 시작합니다.
	const int32 PreviousIndex = GetActiveBatchEntry(Panel);
	if (Panel.BatchIndex != INDEX_NONE)
	{
		if (!Panel.Entries.IsValidIndex(PreviousIndex) || !RecordBatchResult(Panel))
		{
			FinishBatch(Panel, TEXT("이번 실행의 종료 결과를 확인하지 못해 배치를 중단했습니다. Output Log를 확인하세요."));
			return;
		}
		const FTestEntry& Previous = Panel.Entries[PreviousIndex];
		if (!Previous.Diagnostic.bCleanupSucceeded || FPetAIWorldScenarioRunner::IsWorldCleanupFailed(World))
		{
			LatchCleanupFailure(World, Panel, Previous.ActorName);
			return;
		}
	}

	int32 NextIndex = Panel.BatchIndex + 1;
	while (Panel.BatchTargets.IsValidIndex(NextIndex))
	{
		Panel.BatchIndex = NextIndex;
		const int32 EntryIndex = Panel.BatchTargets[NextIndex];
		if (Panel.WorldKind == EPetQAWorldKind::PetTest
			&& Panel.Entries.IsValidIndex(EntryIndex)
			&& Panel.Entries[EntryIndex].Eligibility == EPetQAEnvironmentEligibility::IsolatedLevelOnly)
		{
			MarkEntrySkippedForEnvironment(Panel, EntryIndex);
			RecordBatchResult(Panel);
			++NextIndex;
			continue;
		}
		if (!StartEntryTest(World, Panel, EntryIndex))
		{
			if (!Panel.bWorldRequiresReinit)
			{
				FinishBatch(Panel, TEXT("시험 시작 요청에 실패하여 배치를 중단했습니다."));
			}
			return;
		}
		return;
	}

	FinishBatch(Panel, TEXT("순차 배치 실행이 완료되었습니다."));
}

void FPetQABatchController::DrawPanel(UWorld* World, FPanelState& Panel)
{
	if (!World || World->bIsTearingDown || !ImGui::GetCurrentContext())
	{
		return;
	}

	static const GameQA::FGameQADashboardConfig IsolatedConfig = {
		"Pet QA | Compact v3###PetAI_CompactDashboard_v3", "Pet QA",
		"L_PetCommands",
		"L_PetCommands에 배치된 APetCommandsFunctionalTest 액터가 없습니다.",
		"Alt+Q: ImGui 입력 전환  |  Saved/Logs/BornToEndure.log",
		"Module: BornToEndurePetAITests  |  Map: L_PetCommands"
	};
	static const GameQA::FGameQADashboardConfig PetTestConfig = {
		"Pet QA | Compact v3###PetAI_CompactDashboard_v3", "Pet QA",
		"PetTest (Safe Subset + Routing)",
		"등록된 Pet QA 시나리오가 없습니다.",
		"Alt+Q: ImGui 입력 전환  |  Saved/Logs/BornToEndure.log",
		"Module: BornToEndurePetAITests  |  Map: PetTest (Isolation cases -> L_PetCommands)"
	};

	const GameQA::FGameQADashboardConfig& Config =
		(Panel.WorldKind == EPetQAWorldKind::PetTest) ? PetTestConfig : IsolatedConfig;

	bool bAnotherWorld = false;
	const bool bBusy = IsExecutionBusy(World, Panel, bAnotherWorld);

	GameQA::FGameQADashboardView View{ Config, Panel.Phases, Panel.BatchResults, Panel.RequestError, Panel.BatchNotice };
	View.Entries.Reserve(Panel.Entries.Num());
	for (const FTestEntry& Entry : Panel.Entries)
	{
		View.Entries.Add(&Entry);
	}
	View.bAnotherWorld = bAnotherWorld;
	View.bBusy = bBusy || Panel.bWorldRequiresReinit;
	View.bBatchRunning = Panel.bBatchRunning;
	View.bHasQueuedRequest = Panel.QueuedStartIndex != INDEX_NONE || Panel.bAbortQueued || Panel.bResetQueued || Panel.bClearQueued;
	View.bCanAbort = !View.bAnotherWorld && !Panel.bAbortQueued
		&& (bBusy || View.bBatchRunning || Panel.QueuedStartIndex != INDEX_NONE);
	View.BatchTargetCount = Panel.BatchTargets.Num();
	View.BatchTargets = &Panel.BatchTargets;
	View.PendingEntryIndex = Panel.QueuedStartIndex;
	if (!View.bAnotherWorld)
	{
		if (Panel.WorldKind == EPetQAWorldKind::PetTest)
		{
			View.ActiveEntryIndex = Panel.PetTestActiveEntryIndex != INDEX_NONE
				? Panel.PetTestActiveEntryIndex
				: (Panel.bBatchRunning ? GetActiveBatchEntry(Panel) : Panel.QueuedStartIndex);
		}
		else
		{
			for (int32 Index = 0; Index < Panel.Entries.Num(); ++Index)
			{
				const APetCommandsFunctionalTest* Test = Panel.Entries[Index].Test.Get();
				if (IsValid(Test) && Test->IsRunning())
				{
					View.ActiveEntryIndex = Index;
					break;
				}
			}
			if (View.ActiveEntryIndex == INDEX_NONE)
			{
				View.ActiveEntryIndex = Panel.bBatchRunning ? GetActiveBatchEntry(Panel) : Panel.QueuedStartIndex;
			}
		}
	}
	View.BatchElapsedSeconds = Panel.bBatchRunning ? FMath::Max(0.0, FPlatformTime::Seconds() - Panel.BatchStartedAt) : Panel.BatchElapsedSeconds;

	ApplyDashboardAction(Panel, GameQA::DrawDashboard(View, Panel), bAnotherWorld || bBusy);
}

bool FPetQABatchController::ApplyDashboardAction(FPanelState& Panel, const GameQA::FGameQADashboardAction& Action, bool bAnotherWorldBusy)
{
	using ECommand = GameQA::EGameQADashboardCommand;
	switch (Action.Command)
	{
	case ECommand::None:
		return true;
	case ECommand::RunAll:
		if (bAnotherWorldBusy)
		{
			Panel.RequestError = TEXT("다른 실행이 진행 중이므로 배치 요청을 거부했습니다.");
			return false;
		}
		return QueueBatch(Panel, false);
	case ECommand::RetryFailed:
		if (bAnotherWorldBusy)
		{
			Panel.RequestError = TEXT("다른 실행이 진행 중이므로 재시도 배치 요청을 거부했습니다.");
			return false;
		}
		return QueueBatch(Panel, true);
	case ECommand::RunSelected:
		if (Panel.bWorldRequiresReinit)
		{
			Panel.RequestError = TEXT("이전 정리 실패로 후속 실행이 차단되었습니다. 월드를 재초기화(PIE 재시작)하세요.");
			return false;
		}
		if (bAnotherWorldBusy || Panel.bBatchRunning || Panel.QueuedStartIndex != INDEX_NONE || Panel.PetTestActiveEntryIndex != INDEX_NONE)
		{
			Panel.RequestError = TEXT("이미 실행 중이거나 대기 중인 항목이 있어 중복 실행 요청을 거부했습니다.");
			return false;
		}
		if (!Panel.Entries.IsValidIndex(Action.EntryIndex))
		{
			Panel.RequestError = TEXT("선택한 시나리오 인덱스가 유효하지 않습니다.");
			return false;
		}
		Panel.RequestError.Reset();
		Panel.BatchNotice.Reset();
		Panel.QueuedStartIndex = Action.EntryIndex;
		return true;
	case ECommand::Abort:
		Panel.bAbortQueued = true;
		return true;
	case ECommand::Reset:
		if (bAnotherWorldBusy || Panel.bBatchRunning || Panel.QueuedStartIndex != INDEX_NONE || Panel.PetTestActiveEntryIndex != INDEX_NONE)
		{
			Panel.RequestError = TEXT("실행 중에는 상태를 초기화할 수 없습니다.");
			return false;
		}
		Panel.bResetQueued = true;
		return true;
	case ECommand::ClearDiagnostics:
		if (bAnotherWorldBusy || Panel.bBatchRunning || Panel.QueuedStartIndex != INDEX_NONE || Panel.PetTestActiveEntryIndex != INDEX_NONE)
		{
			Panel.RequestError = TEXT("실행 중에는 진단을 삭제할 수 없습니다.");
			return false;
		}
		Panel.bClearQueued = true;
		return true;
	default:
		return false;
	}
}
