/**
 * @file PetAINavigationTests.cpp
 * @brief Pet 복귀·배회 설정, 이동 요청 수명(Test Double) 및 목적별 도착·Guard 경계 판정을 검증합니다.
 */
#include "AI/Pet/PetStateTreeTasks.h"
#include "Data/PetBaseDataAsset.h"
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetReturnSettingsTest,
	"BornToEndure.PetAI.P04.T04d.ReturnSettings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetReturnSettingsTest::RunTest(const FString& Parameters)
{
	const FPetReturnSettings DefaultSettings;
	TestTrue(TEXT("기본 복귀 설정"), DefaultSettings.IsValid());

	FPetReturnSettings Settings = DefaultSettings;
	Settings.ReturnStartRadius = Settings.ArrivalRadius;
	TestFalse(TEXT("복귀 히스테리시스 부재"), Settings.IsValid());

	Settings = DefaultSettings;
	Settings.RecheckSeconds = 0.f;
	TestFalse(TEXT("0초 재검사 간격"), Settings.IsValid());
	Settings.RecheckSeconds = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("NaN 재검사 간격"), Settings.IsValid());

	Settings = DefaultSettings;
	Settings.FollowOffsets.SetNum(3);
	TestFalse(TEXT("고정 슬롯 수와 오프셋 불일치"), Settings.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetRoamSettingsTest,
	"BornToEndure.PetAI.P04.T04d.RoamSettings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetRoamSettingsTest::RunTest(const FString& Parameters)
{
	const FPetRoamSettings DefaultSettings;
	TestTrue(TEXT("기본 배회 설정"), DefaultSettings.IsValid());

	FPetRoamSettings Settings = DefaultSettings;
	Settings.MinRoamDistance = Settings.RoamSearchRadius + 10.f;
	TestFalse(TEXT("최소 이동 거리가 탐색 반경 초과"), Settings.IsValid());

	Settings = DefaultSettings;
	Settings.RoamSearchRadius = std::numeric_limits<float>::quiet_NaN();
	TestFalse(TEXT("NaN 탐색 반경"), Settings.IsValid());

	Settings = DefaultSettings;
	Settings.MaxRoamAttempts = 0;
	TestFalse(TEXT("0회 최대 시도 상한"), Settings.IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetMoveLifecycleDoubleTest,
	"BornToEndure.PetAI.P04.T04e.MoveLifecycleDouble", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetMoveLifecycleDoubleTest::RunTest(const FString& Parameters)
{
	// 1. MoveTo 반환 전 조기 완료 통지 대조
	FPetMoveRequestTracker Tracker;
	FPetAIExecutionKey Key1;
	Key1.Action = EPetAIAction::Returning;
	Key1.ApproachPurpose = EPetAIApproachPurpose::Return;
	Key1.LifeGeneration = 1;
	Key1.DestinationRevision = 1;

	Tracker.BeginIssue(Key1, 10);
	Tracker.RecordCompletion(FAIRequestID(999), false);
	Tracker.RecordCompletion(FAIRequestID(101), true);
	TestTrue(TEXT("조기 완료 커밋 성공"), Tracker.CommitIssuedRequest(Key1, 10, FAIRequestID(101), true, false));
	TestTrue(TEXT("일치하는 조기 완료 결과 채택"), Tracker.HasResult() && Tracker.GetResultValue());

	// 이미 종결된 요청에 중복/오래된 완료 통지 주입 시 기존 결과 보존
	Tracker.RecordCompletion(FAIRequestID(101), false);
	TestTrue(TEXT("중복 완료 통지 무시"), Tracker.GetResultValue());

	// 2. MoveTo 반환 후 완료 통지 및 동기 교체 중 Abort 재진입
	FPetAIExecutionKey Key2 = Key1;
	Key2.DestinationRevision = 2;

	Tracker.BeginIssue(Key1, 10);
	TestTrue(TEXT("진행 중 요청 커밋"), Tracker.CommitIssuedRequest(Key1, 10, FAIRequestID(201), true, false));
	TestTrue(TEXT("반환 후 진행 중 상태"), Tracker.IsInFlight() && !Tracker.HasResult());

	// 교체 시 소유권을 먼저 해제하고 추출된 구 ID의 동기 Abort 콜백을 모의
	const FAIRequestID AbortedId = Tracker.ResetAndExtractInFlightRequest();
	TestEqual(TEXT("교체 대상 구 요청 ID 추출"), static_cast<uint32>(AbortedId), 201u);

	Tracker.BeginIssue(Key2, 10);
	// 구 ID의 동기 Abort 통지가 신 요청 발행 중 도착해도 신 요청 결과를 오염시키지 않음
	Tracker.RecordCompletion(AbortedId, false);
	TestTrue(TEXT("신규 요청 커밋 성공"), Tracker.CommitIssuedRequest(Key2, 10, FAIRequestID(202), true, false));
	TestTrue(TEXT("신규 요청은 구 Abort 영향 없이 진행 중 유지"), Tracker.IsInFlight() && !Tracker.HasResult());

	// 구 Leaf의 늦은 ExitState가 Matches 검사에 의해 차단됨
	TestFalse(TEXT("구 키의 늦은 ExitState 차단"), Tracker.Matches(Key1, 10));
	TestFalse(TEXT("구 세대의 늦은 ExitState 차단"), Tracker.Matches(Key2, 9));
	TestTrue(TEXT("현재 활성 키·세대만 일치"), Tracker.Matches(Key2, 10));

	// 신규 요청의 정상 완료 1회 기록
	Tracker.RecordCompletion(FAIRequestID(202), true);
	TestTrue(TEXT("신규 요청 최종 완료 1회 기록"), Tracker.HasResult() && Tracker.GetResultValue());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPetArrivalPredicatesTest,
	"BornToEndure.PetAI.P04.T04f.ArrivalPredicates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPetArrivalPredicatesTest::RunTest(const FString& Parameters)
{
	// 동일 투영 지점에서 목적별 도착 판정 차이 확인
	FPetArrivalCheckInput Input;
	Input.DistanceXYCm = 450.f;
	Input.Distance3DCm = 480.f;
	Input.AttackRangeCm = 500.f;
	Input.SkillCastRangeCm = 400.f;
	Input.InteractionRangeCm = 200.f;
	Input.ArrivalRadiusCm = 250.f;
	Input.RoamAcceptanceRadiusCm = 120.f;
	Input.bHasLineOfSight = true;
	Input.bSkillSightValid = true;
	Input.bSkillReady = true;
	Input.bInteractionEligible = true;
	Input.bHasCompletePath = true;
	Input.bWithinGuardBoundary = true;

	TestTrue(TEXT("NormalAttack: XY 사거리·시야·Guard 충족"), EvaluatePetApproachArrival(EPetAIApproachPurpose::NormalAttack, Input));
	TestFalse(TEXT("ActiveSkill: 3D 거리 > 스킬 시전 사거리"), EvaluatePetApproachArrival(EPetAIApproachPurpose::ActiveSkill, Input));
	TestFalse(TEXT("Interaction: 3D 거리 > 상호작용 범위"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, Input));
	TestFalse(TEXT("Return: 3D 거리 > 완료 반경"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Return, Input));

	// 시야 차단 시 공격 실패, 스킬 사거리 확대 시 스킬 성공
	Input.bHasLineOfSight = false;
	Input.SkillCastRangeCm = 500.f;
	TestFalse(TEXT("NormalAttack: 시야 차단 시 미도착"), EvaluatePetApproachArrival(EPetAIApproachPurpose::NormalAttack, Input));
	TestTrue(TEXT("ActiveSkill: 사거리·시야·준비 충족"), EvaluatePetApproachArrival(EPetAIApproachPurpose::ActiveSkill, Input));

	// 상호작용 자격 상실 시 거리가 가까워도 미도착
	Input.Distance3DCm = 100.f;
	Input.bInteractionEligible = false;
	TestFalse(TEXT("Interaction: 자격 상실 시 미도착"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, Input));
	Input.bInteractionEligible = true;
	TestTrue(TEXT("Interaction: 범위·자격 충족"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Interaction, Input));

	// Return/Roam은 완전 경로 필수
	Input.bHasCompletePath = false;
	TestFalse(TEXT("Return: 부분 경로는 도착 불가"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Return, Input));
	TestFalse(TEXT("Roam: 부분 경로는 도착 불가"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Roam, Input));
	Input.bHasCompletePath = true;
	TestTrue(TEXT("Return: 반경·완전 경로 충족"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Return, Input));
	TestTrue(TEXT("Roam: 수락 반경·완전 경로 충족"), EvaluatePetApproachArrival(EPetAIApproachPurpose::Roam, Input));

	// Guard 외부→내부 복귀 경로 vs 일반 전투 내부 경계 제한 구분
	TestTrue(TEXT("Guard 외부→내부 Return 허용"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::Return, false, true));
	TestFalse(TEXT("Guard 외부 목적지 Return 거부"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::Return, false, false));
	TestFalse(TEXT("Guard 외부에서 일반 전투 이동 거부"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::NormalAttack, false, true));
	TestFalse(TEXT("Guard 내부→외부 일반 전투 이동 거부"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::NormalAttack, true, false));
	TestTrue(TEXT("Guard 내부 일반 전투 이동 허용"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::NormalAttack, true, true));
	TestTrue(TEXT("D06: Interaction 일시 경계 예외 허용"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::Interaction, false, false));
	TestFalse(TEXT("Guard 중 Roam 불가"), EvaluatePetGuardBoundary(EPetAIApproachPurpose::Roam, true, true));
	return true;
}
#endif
