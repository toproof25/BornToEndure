/**
 * @file EnemySettlementTests.cpp
 * @brief 적 보상 지급 키의 재진입, 보너스 만료와 오버플로를 확인합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Component/PlayerExperienceComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "PlayerState/CombatPlayerState.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemySettlementTest, "BornToEndure.Enemy.Settlement",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemySettlementTest::RunTest(const FString& Parameters)
{
	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	Instance->AddToRoot();
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	const FGuid Attempt = FGuid::NewGuid();
	ON_SCOPE_EXIT
	{
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		Instance->RemoveFromRoot();
		const bool bClean = World && GEngine->GetWorldContextFromWorld(World) == nullptr;
		TestTrue(TEXT("Remove settlement test world"), bClean);
		AddInfo(FString::Printf(TEXT("TestId=BornToEndure.Enemy.Settlement AttemptId=%s Assertions=%s Cleanup=%s Outcome=%s"),
			*Attempt.ToString(EGuidFormats::Digits), HasAnyErrors() ? TEXT("Failed") : TEXT("Passed"),
			bClean ? TEXT("Passed") : TEXT("Failed"), HasAnyErrors() ? TEXT("Failed") : TEXT("Passed")));
	};
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!TestNotNull(TEXT("Test world"), World) || !TestTrue(TEXT("GameMode setup"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	ACombatPlayerState* State = World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* XP = State ? State->FindComponentByClass<UPlayerExperienceComponent>() : nullptr;
	if (!TestNotNull(TEXT("Test progression component"), XP))
	{
		return false;
	}

	const FGuid Run = FGuid::NewGuid();
	XP->BeginEnemyRewardRun(Run);
	FEnemyRewardPayload Kill;
	Kill.RunId = Run;
	Kill.SpawnSequence = XP->OpenEnemyReward(Run);
	Kill.ExpReward = 3.5f;
	Kill.GoldReward = 17;
	Kill.BonusGold = 5;
	TestFalse(TEXT("Open claims cannot pay"), XP->TrySettleEnemyReward(Kill));
	TestTrue(TEXT("Stage eligible lethal snapshot"), XP->StageEnemyReward(Kill));
	TestFalse(TEXT("Duplicate commit cannot replace snapshot"), XP->StageEnemyReward(Kill));
	FEnemyRewardPayload EditedNotification = Kill;
	EditedNotification.GoldReward = 200;
	XP->OnEnemyKilledHandler(EditedNotification);
	TestFalse(TEXT("Post-broadcast fallback cannot pay twice"), XP->TrySettleEnemyReward(Kill));
	TestEqual(TEXT("Base XP commits once"), XP->GetCurrentEXP(), 3.5f);
	TestEqual(TEXT("Base gold uses staged snapshot"), XP->GetCurrentGold(), 17);

	// 풀은 별도 보너스 청구를 수집 또는 만료 전까지 보류
	const double Start = World->GetTimeSeconds();
	uint64 Frame = GFrameCounter;
	for (int32 Step = 0; Step < 180 && World->GetTimeSeconds() < Start + 16.0; ++Step)
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, ++Frame);
		World->Tick(LEVELTICK_All, 0.1f);
	}
	TestTrue(TEXT("Fixture advanced through expiry"), World->GetTimeSeconds() >= Start + 15.5);
	TestEqual(TEXT("Expiry pays once"), XP->GetCurrentGold(), 22);
	TestFalse(TEXT("No collection after expiry"), XP->TryClaimEnemyBonus(Run, Kill.SpawnSequence));

	FEnemyRewardPayload Large = Kill;
	Large.SpawnSequence = XP->OpenEnemyReward(Run);
	Large.ExpReward = 1.f;
	Large.GoldReward = MAX_int32;
	Large.BonusGold = 0;
	TestTrue(TEXT("Stage second eligible kill"), XP->StageEnemyReward(Large));
	TestFalse(TEXT("Gold overflow rejects entire base settlement"), XP->TrySettleEnemyReward(Large));
	TestEqual(TEXT("Overflow did not pay XP"), XP->GetCurrentEXP(), 3.5f);
	TestEqual(TEXT("Overflow did not change gold"), XP->GetCurrentGold(), 22);
	TestTrue(TEXT("Spend existing gold safely"), XP->TrySpendGold(22));
	TestFalse(TEXT("Spending retries the retained claim exactly once"), XP->TrySettleEnemyReward(Large));
	TestEqual(TEXT("Overflow recovery gold"), XP->GetCurrentGold(), MAX_int32);
	TestEqual(TEXT("Overflow recovery XP once"), XP->GetCurrentEXP(), 4.5f);

	FEnemyRewardPayload ForcedReturn = Kill;
	ForcedReturn.SpawnSequence = XP->OpenEnemyReward(Run);
	XP->DiscardEnemyReward(Run, ForcedReturn.SpawnSequence);
	TestFalse(TEXT("Forced return cannot become a kill"), XP->StageEnemyReward(ForcedReturn));
	XP->EndEnemyRewardRun(Run);
	XP->BeginEnemyRewardRun(FGuid::NewGuid());
	TestFalse(TEXT("Old run cannot claim or reopen"), XP->TryClaimEnemyBonus(Run, Kill.SpawnSequence));
	TestEqual(TEXT("No claim sequence in old run"), XP->OpenEnemyReward(Run), static_cast<uint64>(0));
	return !HasAnyErrors();
}

#endif
