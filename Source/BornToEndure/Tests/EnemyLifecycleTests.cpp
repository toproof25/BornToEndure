/**
 * @file EnemyLifecycleTests.cpp
 * @brief 준비된 적의 자산 수명, 사망 콜백과 풀 재사용을 검사합니다.
 */
#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Actors/EnemySpawnDirector.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Component/PlayerExperienceComponent.h"
#include "Item/EnemySpawner.h"
#include "PlayerState/CombatPlayerState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Data/EnemyDataAsset.h"
#include "Data/EnemyPreparedValues.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "Subsystem/ObjectPoolSubsystem.h"

struct FEnemyLifecycleTestAccess
{
	static void Configure(AEnemySpawnDirector& Director, UDataTable& Definitions)
	{
		Director.EnemyClass = ABaseEnemyCharacter::StaticClass();
		Director.EnemyDataTable = &Definitions;
	}

	static uint64 LoadGeneration(const AEnemySpawnDirector& Director) { return Director.PreparationGeneration; }

	static bool Complete(AEnemySpawnDirector& Director, uint64 Generation, int32 Wave)
	{
		if (!Director.PendingAssets)
		{
			return false;
		}
		if (Generation == Director.PreparationGeneration)
		{
			Director.PendingAssets->WaitUntilComplete(2.f);
		}
		Director.OnEnemyAssetsLoaded(Generation, Wave, false);
		return true;
	}

	static double RemainingCooldownAfterRateChange(ABaseEnemyCharacter& Enemy)
	{
		Enemy.EffectiveContactInterval = 3.f;
		const double Now = Enemy.GetWorld()->GetTimeSeconds();
		Enemy.ContactDeadline = Now + 1.5;
		Enemy.AttackCooldown = 2.4f;
		Enemy.RefreshPreparedContactRate();
		return Enemy.ContactDeadline - Now;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBTEEnemyLifecycleTest, "BornToEndure.Enemy.Lifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBTEEnemyLifecycleTest::RunTest(const FString& Parameters)
{
	const FPrimaryAssetId AssetId(TEXT("EnemyData"), TEXT("DA_TestEnemy"));
	UAssetManager& Assets = UAssetManager::Get();
	TArray<FSoftObjectPath> Paths;
	if (!TestTrue(TEXT("Historical EnemyData Game bundle registered"),
		Assets.GetPrimaryAssetLoadList(Paths, AssetId, {FName(TEXT("Game"))}, false)))
	{
		return false;
	}
	TSharedPtr<FStreamableHandle> Bundle = Assets.GetStreamableManager().RequestSyncLoad(Paths);
	if (!TestTrue(TEXT("Historical presentation loaded"), Bundle.IsValid()))
	{
		return false;
	}

	UGameInstance* Instance = NewObject<UGameInstance>(GEngine);
	Instance->AddToRoot();
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	bool bCleanupPassed = false;
	const FGuid Attempt = FGuid::NewGuid();
	ON_SCOPE_EXIT
	{
		if (World)
		{
			World->EndPlay(EEndPlayReason::EndPlayInEditor);
			Instance->Shutdown();
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			bCleanupPassed = GEngine->GetWorldContextFromWorld(World) == nullptr;
		}
		Instance->RemoveFromRoot();
		TestTrue(TEXT("Isolated world context removed"), bCleanupPassed);
		AddInfo(FString::Printf(TEXT("TestId=BornToEndure.Enemy.Lifecycle AttemptId=%s Assertions=%s Cleanup=%s Outcome=%s"),
			*Attempt.ToString(EGuidFormats::Digits), HasAnyErrors() ? TEXT("Failed") : TEXT("Passed"),
			bCleanupPassed ? TEXT("Passed") : TEXT("Failed"), HasAnyErrors() ? TEXT("Failed") : TEXT("Passed")));
	};
	const FURL URL(nullptr, TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	if (!TestNotNull(TEXT("Test world"), World) || !TestTrue(TEXT("GameMode setup"), World->SetGameMode(URL)))
	{
		return false;
	}
	World->CreateAISystem();
	World->InitializeActorsForPlay(URL);
	World->BeginPlay();
	UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
	if (!TestNotNull(TEXT("World pool"), Pool))
	{
		return false;
	}
	const TSubclassOf<AActor> EnemyClass = ABaseEnemyCharacter::StaticClass();
	Pool->InitializePoolForClass(EnemyClass, 1);
	ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Pool->RequestPoolActor(EnemyClass));
	if (!TestNotNull(TEXT("Pool checkout"), Enemy))
	{
		return false;
	}

	// 준비 중 피격 금지, 준비한 외형의 현재 세대 소유 확인
	FEnemyPreparedValues Values;
	Values.Health = 12.f;
	Values.ContactInterval = 3.f;
	Values.bSwift = true;
	const TWeakPtr<FStreamableHandle> Lifetime = Bundle;
	TestTrue(TEXT("Initialize current life"), Enemy->TryInitializePreparedEnemy(AssetId, Values, Bundle));
	Bundle.Reset();
	TestTrue(TEXT("Life retains streamed presentation"), Lifetime.IsValid());
	TestFalse(TEXT("Initialization leaves combat disabled"), Enemy->IsCombatReady());
	TestTrue(TEXT("Life becomes ready"), Enemy->MarkEnemyCombatReady());
	const FCombatTargetRef Old = FCombatTargetRef::Capture(Enemy);
	int32 Notifications = 0;
	const FDelegateHandle DeathBinding = Enemy->OnEnemyDeathConfirmed.AddLambda(
		[this, &Notifications, &Old, Pool](ABaseEnemyCharacter* Victim, uint32 Life)
		{
			++Notifications;
			TestEqual(TEXT("Death identity before callback"), Life, Old.ActivationGeneration);
			TestTrue(TEXT("Lethal result committed before callback"), Old.WasKilled());
			Pool->ReturnPoolActor(Victim);
			TestTrue(TEXT("Callback return deferred"), Victim->IsActiveEnemyGeneration(Life));
		});

	const FDamageEvent Generic;
	TestEqual(TEXT("Lethal HP commit"), Enemy->TakeDamage(20.f, Generic, nullptr, nullptr), 12.f);
	TestEqual(TEXT("One death callback"), Notifications, 1);
	TestFalse(TEXT("Old life no longer targetable"), Old.IsCurrent());
	TestFalse(TEXT("Retirement releases presentation ownership"), Lifetime.IsValid());
	Enemy->OnEnemyDeathConfirmed.Remove(DeathBinding);

	Bundle = Assets.GetStreamableManager().RequestSyncLoad(Paths);
	ABaseEnemyCharacter* Reused = Cast<ABaseEnemyCharacter>(Pool->RequestPoolActor(EnemyClass));
	TestTrue(TEXT("Same actor recycled"), Reused == Enemy);
	if (!TestNotNull(TEXT("Reused actor"), Reused))
	{
		return false;
	}
	Values.bSwift = false;
	TestTrue(TEXT("Same definition starts a clean life"), Reused->TryInitializePreparedEnemy(AssetId, Values, Bundle));
	TestTrue(TEXT("Reused life becomes ready"), Reused->MarkEnemyCombatReady());
	TestEqual(TEXT("Same-definition scale reset"), Reused->GetMesh()->GetRelativeScale3D(), FVector::OneVector);
	TestFalse(TEXT("Old reference cannot target new life"), Old.IsCurrent());
	TestTrue(TEXT("Cooldown rate change preserves remaining fraction"),
		FMath::IsNearlyEqual(FEnemyLifecycleTestAccess::RemainingCooldownAfterRateChange(*Reused), 1.2, 0.001));
	Pool->ReturnPoolActor(Reused);

	// 확정 사망 콜백 중 지급해도 후속 리스너와 안전망은 같은 키를 사용
	ABaseEnemyCharacter* Credited = Cast<ABaseEnemyCharacter>(Pool->RequestPoolActor(EnemyClass));
	ACombatPlayerState* Recipient = World->SpawnActor<ACombatPlayerState>();
	UPlayerExperienceComponent* Experience = Recipient ? Recipient->FindComponentByClass<UPlayerExperienceComponent>() : nullptr;
	if (!TestNotNull(TEXT("Credited Enemy"), Credited) || !TestNotNull(TEXT("Progression recipient"), Experience))
	{
		return false;
	}
	const FGuid RunId = FGuid::NewGuid();
	Experience->BeginEnemyRewardRun(RunId);
	Values.RewardExp = 2.f;
	Values.RewardGold = 7;
	TestTrue(TEXT("Initialize reward life"), Credited->TryInitializePreparedEnemy(AssetId, Values, Bundle));
	TestTrue(TEXT("Register current run key"), Credited->RegisterPreparedReward(*Experience, RunId));
	TestTrue(TEXT("Ready reward life"), Credited->MarkEnemyCombatReady());
	const FEnemyRewardPayload ClaimIdentity = Credited->EnemyRewardPayload;
	const FDelegateHandle Reentry = Credited->OnEnemyDeathConfirmed.AddLambda(
		[this, Experience, ClaimIdentity](ABaseEnemyCharacter*, uint32)
		{
			TestTrue(TEXT("Committed key is available during death callback"), Experience->TrySettleEnemyReward(ClaimIdentity));
		});
	FCombatDamageContext Credit;
	Credit.AttackId = FGuid::NewGuid();
	Credit.Target = FCombatTargetRef::Capture(Credited);
	Credit.CreditRunId = RunId;
	Credit.CreditPlayerState = Recipient;
	Credit.Origin = ECombatAttackOrigin::DamageOverTime;
	const FCombatDamageEvent OwnedHit(Credit);
	TestEqual(TEXT("Delayed owned hit commits"), Credited->TakeDamage(20.f, OwnedHit, nullptr, nullptr), 12.f);
	TestEqual(TEXT("Reentrant reward paid only once"), Experience->GetCurrentGold(), 7);
	TestEqual(TEXT("Reentrant XP paid only once"), Experience->GetCurrentEXP(), 2.f);
	Credited->OnEnemyDeathConfirmed.Remove(Reentry);
	Experience->EndEnemyRewardRun(RunId);

	// 취소한 준비 콜백은 새 요청의 결과를 게시할 수 없음
	World->SpawnActor<AEnemySpawner>();
	UDataTable* Definitions = NewObject<UDataTable>();
	Definitions->RowStruct = FEnemyDataRow::StaticStruct();
	FEnemyDataRow Row;
	Row.EnemyID = TEXT("TestEnemy");
	Row.EnemyPrimaryDataAsset = AssetId;
	Definitions->AddRow(Row.EnemyID, Row);
	AEnemySpawnDirector* Director = World->SpawnActorDeferred<AEnemySpawnDirector>(
		AEnemySpawnDirector::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Spawn director fixture"), Director))
	{
		return false;
	}
	FEnemyLifecycleTestAccess::Configure(*Director, *Definitions);
	Director->FinishSpawning(FTransform::Identity);
	FSpawnEnemyDataRow Wave;
	Wave.Enemies = {{Row.EnemyID, 1.f}};
	Director->SetSpawnEnemies(1, Wave, FWaveDifficultyValues());
	const uint64 StaleGeneration = FEnemyLifecycleTestAccess::LoadGeneration(*Director);
	Director->StopWeaveSpawning();
	Director->SetSpawnEnemies(2, Wave, FWaveDifficultyValues());
	TestEqual(TEXT("Loading does not start the wave clock"), Director->GetPreparedDuration(2), 0.f);
	TestTrue(TEXT("Deliver stale callback with a current request pending"), FEnemyLifecycleTestAccess::Complete(*Director, StaleGeneration, 1));
	TestEqual(TEXT("Stale callback did not publish"), Director->GetPreparedDuration(1), 0.f);
	TestEqual(TEXT("Stale callback did not consume next request"), Director->GetPreparedDuration(2), 0.f);
	TestTrue(TEXT("Complete current loaded request"), FEnemyLifecycleTestAccess::Complete(*Director,
		FEnemyLifecycleTestAccess::LoadGeneration(*Director), 2));
	TestEqual(TEXT("Only current generation publishes"), Director->GetPreparedDuration(2), 60.f);
	Director->StopWeaveSpawning();
	TestEqual(TEXT("Stop retires prepared wave"), Director->GetPreparedDuration(2), 0.f);
	Director->Destroy();
	Pool->RemovePoolActor(EnemyClass);
	return !HasAnyErrors();
}

#endif
