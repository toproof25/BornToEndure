/**
 * @file EnemyCombatFunctionalTest.cpp
 * @brief 실제 PIE 월드에서 준비된 웨이브, 두 스폰 원점과 데이터 전용 변형을 검증합니다.
 */
#include "Tests/EnemyCombatFunctionalTest.h"

#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "AIController.h"
#include "Actors/EnemySpawnDirector.h"
#include "Combat/CombatHitResolver.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Editor.h"
#include "Engine/CurveTable.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Item/EnemySpawner.h"
#include "Misc/AutomationTest.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace
{
	constexpr TCHAR ExpectedMap[] = TEXT("/Game/Tests/Enemies/L_EnemyCombat");
	constexpr TCHAR TestPrefix[] = TEXT("Project.Functional Tests.Tests.Enemies.L_EnemyCombat.");

	bool CheckSixCurves(const ABornToEndureGameModeBase& Mode)
	{
		const FWaveDifficultyValues& Actual = Mode.GetCurrentWaveDifficulty();
		const TPair<FName, float> Curves[] = {
			{ TEXT("HealthCurve"), Actual.HealthMultiplier }, { TEXT("AttackCurve"), Actual.AttackMultiplier },
			{ TEXT("DefenseCurve"), Actual.DefenseMultiplier }, { TEXT("SpeedCurve"), Actual.SpeedMultiplier },
			{ TEXT("ExpCurve"), Actual.ExpMultiplier }, { TEXT("GoldCurve"), Actual.GoldMultiplier }
		};
		for (const auto& Curve : Curves)
		{
			const FStructProperty* Property = FindFProperty<FStructProperty>(Mode.GetClass(), Curve.Key);
			float Expected = 0.f;
			if (!Property || !Property->ContainerPtrToValuePtr<FCurveTableRowHandle>(&Mode)
				->Eval(Mode.GetCurrentWave(), &Expected, TEXT("EnemyCombatWaves"))
				|| !FMath::IsNearlyEqual(Expected, Curve.Value))
			{
				return false;
			}
		}
		return true;
	}
}

FString AEnemyCombatFunctionalTest::GetScenarioActorName(EEnemyCombatScenario InScenario)
{
	return TEXT("FT_EnemyCombat_") + StaticEnum<EEnemyCombatScenario>()->GetNameStringByValue(static_cast<int64>(InScenario));
}

AEnemyCombatFunctionalTest::AEnemyCombatFunctionalTest()
{
	PrimaryActorTick.bCanEverTick = true;
	TimeLimit = 100.f;
}

void AEnemyCombatFunctionalTest::BeginPlay()
{
	bPIEBeganUnderAutomation = GIsAutomationTesting
		&& FAutomationTestFramework::Get().GetCurrentTestFullPath().StartsWith(TestPrefix, ESearchCase::CaseSensitive);
	Super::BeginPlay();
}

void AEnemyCombatFunctionalTest::PrepareTest()
{
	SetTimeLimit(Scenario == EEnemyCombatScenario::Waves ? 95.f : 32.f, EFunctionalTestResult::Failed);
	AttemptId = FGuid::NewGuid();
	FAutomationTestFramework& Framework = FAutomationTestFramework::Get();
	OwningTest = Framework.GetCurrentTest();
	if (OwningTest)
	{
		AutomationEndHandle = Framework.OnTestEndEvent.AddUObject(this, &AEnemyCombatFunctionalTest::OnAutomationEnded);
	}
	AddAttemptEvidence(TEXT("Prepare"), TEXT("Waiting"), TEXT("NotRun"), TEXT("NotRun"), FString());
	Super::PrepareTest();
}

bool AEnemyCombatFunctionalTest::IsExpectedWorld() const
{
	const UWorld* World = GetWorld();
	return World && World->WorldType == EWorldType::PIE
		&& UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) == ExpectedMap
		&& GetFName() == FName(*GetScenarioActorName(Scenario));
}

bool AEnemyCombatFunctionalTest::IsReady_Implementation()
{
	if (!IsExpectedWorld())
	{
		return true;
	}
	const APlayerCharacter* ReadyPlayer = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	return ReadyPlayer && ReadyPlayer->GetPlayerHealthComp() && FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
}

void AEnemyCombatFunctionalTest::StartTest()
{
	SeenLives.Reset();
	SpawnPositions.Reset();
	ExpectedWave = 1;
	ReadyCountPeak = 0;
	bSawWest = false;
	bSawEast = false;
	bSawNormal = false;
	bSawSwift = false;
	bSawRunner = false;
	bSawReuse = false;
	bSawMotion = false;
	bProvedCap = false;
	Step = 0;
	CapReachedAt = 0.0;
	Super::StartTest();

	const FString TestId = TestPrefix + GetScenarioActorName(Scenario);
	// 저장된 지정 액터만 실제 PIE 환경에서 시작
	Mode = bPIEBeganUnderAutomation && IsExpectedWorld() && FAutomationTestFramework::Get().GetCurrentTestFullPath() == TestId
		? GetWorld()->GetAuthGameMode<ABornToEndureGameModeBase>() : nullptr;
	ABornToEndureGameModeBase* Run = Mode.Get();
	if (!Run || Run->GetGameState() == EGameState::Playing || !UGameplayStatics::GetPlayerPawn(this, 0))
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("지정 PIE 월드, 플레이어 또는 새 런 준비 실패"));
		return;
	}
	bOwnsRun = true;
	StepStarted = GetWorld()->GetTimeSeconds();
	AddAttemptEvidence(TEXT("Start"), TEXT("Running"), TEXT("NotRun"), TEXT("NotRun"), FString());
	if (Scenario != EEnemyCombatScenario::Waves)
	{
		StartGameplayScenario();
		return;
	}

	Player = Cast<APlayerCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Require(Player.IsValid() && Player->GetPlayerHealthComp() && !Player->GetPlayerHealthComp()->GetIsDead(),
		TEXT("Waves에 유효한 새 Player 생명 필요")))
	{
		return;
	}
	bInitialInvincibility = Player->GetPlayerHealthComp()->GetIsInvincible();
	int32 OriginCount = 0;
	for (TActorIterator<AEnemySpawner> Point(GetWorld()); Point; ++Point)
	{
		if (Point->GetActorLocation().Equals(FVector(2500, 0, 100))
			|| Point->GetActorLocation().Equals(FVector(-2500, 0, 100)))
		{
			++OriginCount;
		}
	}
	if (!Require(OriginCount == 2, TEXT("PIE 스포너의 East/West 원점 변환 불일치")))
	{
		return;
	}
	AEnemySpawnDirector* Director = Cast<AEnemySpawnDirector>(
		UGameplayStatics::GetActorOfClass(this, AEnemySpawnDirector::StaticClass()));
	FIntProperty* SpawnSeed = Director ? FindFProperty<FIntProperty>(Director->GetClass(), TEXT("SpawnSeed")) : nullptr;
	if (!Require(SpawnSeed != nullptr, TEXT("결정적 Swift 시험용 Director seed 누락")))
	{
		return;
	}
	// 저장된 행의 5% 규칙을 유지한 채 첫 생성이 Swift인 PIE 전용 seed 선택
	int32 Seed = 0;
	while (FRandomStream(static_cast<int32>(HashCombineFast(HashCombineFast(GetTypeHash(Seed),
		GetTypeHash(1)), GetTypeHash(1u)))).GetFraction() >= 0.05f)
	{
		++Seed;
	}
	SpawnSeed->SetPropertyValue_InContainer(Director, Seed);
	Run->StartGame();
	Run->EndGame();
	Run->StartGame();
	if (!Run->SkipToNextWave() || Run->GetCurrentWave() != 1)
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("준비 중 스킵은 현재 웨이브 번호 유지 필요"));
	}
}

void AEnemyCombatFunctionalTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsRunning() || !bOwnsRun)
	{
		return;
	}
	ABornToEndureGameModeBase* Run = Mode.Get();
	if (Scenario != EEnemyCombatScenario::Waves)
	{
		TickGameplayScenario();
		return;
	}
	if (!Run || !Player.IsValid() || Run->GetGameState() != EGameState::Playing || Run->GetCurrentWave() != ExpectedWave
		|| !CheckSixCurves(*Run))
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("기대 웨이브 상태를 유지하지 못함"));
		return;
	}

	// 실제 풀 활성 세대를 관찰하고 이전 웨이브 생존자는 새 스폰과 구별
	int32 ReadyCount = 0;
	bool bSawNewLife = false;
	int32 ControlledCount = 0;
	int32 PathRequests = 0;
	const ABaseEnemyCharacter* ObservedEnemy = nullptr;
	for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ABaseEnemyCharacter& Enemy = **It;
		if (!Enemy.IsCombatReady() || !Enemy.UsesPreparedPursuit())
		{
			continue;
		}
		++ReadyCount;
		ObservedEnemy = &Enemy;
		if (const AAIController* Controller = Cast<AAIController>(Enemy.GetController()))
		{
			++ControlledCount;
			PathRequests += Controller->GetMoveStatus() != EPathFollowingStatus::Idle ? 1 : 0;
		}
		const uint32 Generation = Enemy.GetActivationGeneration();
		uint32& Previous = SeenLives.FindOrAdd(&Enemy);
		if (Generation == Previous)
		{
			bSawMotion |= FVector::Dist2D(SpawnPositions.FindChecked(&Enemy), Enemy.GetActorLocation()) > 100.f;
			continue;
		}
		bSawReuse |= Previous != 0;
		Previous = Generation;
		SpawnPositions.Add(&Enemy, Enemy.GetActorLocation());
		bSawNewLife = true;
		bSawWest |= Enemy.GetActorLocation().X < -500.f;
		bSawEast |= Enemy.GetActorLocation().X > 500.f;
		const bool bSwift = Enemy.GetMesh()->GetRelativeScale3D().X > 1.1;
		bSawSwift |= bSwift;
		bSawNormal |= !bSwift;
		const float SpeedFactor = Run->GetCurrentWaveDifficulty().SpeedMultiplier * (bSwift ? 1.25f : 1.f);
		bSawRunner |= ExpectedWave >= 3 && FMath::IsNearlyEqual(Enemy.GetCharacterMovement()->MaxWalkSpeed,
			390.f * SpeedFactor, 0.01f);
	}
	const bool bFirstSpawn = ReadyCountPeak == 0 && bSawNewLife;
	ReadyCountPeak = FMath::Max(ReadyCountPeak, ReadyCount);
	if (bFirstSpawn && (ReadyCount != 1 || GetWorld()->GetTimeSeconds() - StepStarted < 0.9))
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("이전 준비 또는 스폰 타이머가 첫 생성 주기를 침범"));
	}
	else if (ReadyCount > 50)
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("전역 적 수 제한 초과"));
	}
	else if (ExpectedWave == 1 && bSawNewLife && !bSawSwift)
	{
		FinishTest(EFunctionalTestResult::Failed, TEXT("강제 Swift 첫 스폰 또는 오래된 준비 콜백 검증 실패"));
	}
	else if (bSawNewLife && ExpectedWave < 4
		&& (ExpectedWave != 1 || (bSawMotion && bSawNormal && bSawEast && bSawWest))
		&& (ExpectedWave < 3 || bSawRunner))
	{
		Player->GetPlayerHealthComp()->SetInvincible(true);
		++ExpectedWave;
		StepStarted = GetWorld()->GetTimeSeconds();
		if (!Run->SkipToNextWave() || Run->GetCurrentWave() != ExpectedWave)
		{
			FinishTest(EFunctionalTestResult::Failed, TEXT("활성 웨이브 전환 실패"));
		}
	}
	else if (ExpectedWave < 4 && GetWorld()->GetTimeSeconds() - StepStarted >= 13.)
	{
		FinishTest(EFunctionalTestResult::Failed, FString::Printf(
			TEXT("Wave=%d Ready=%d Controllers=%d MoveRequests=%d Motion=%d West=%d East=%d Normal=%d Swift=%d Runner=%d Player=%s Enemy=%s"),
			ExpectedWave, ReadyCount, ControlledCount, PathRequests, bSawMotion, bSawWest, bSawEast, bSawNormal, bSawSwift, bSawRunner,
			*Player->GetActorLocation().ToCompactString(), ObservedEnemy ? *ObservedEnemy->GetActorLocation().ToCompactString() : TEXT("None")));
	}
	else if (ExpectedWave == 4)
	{
		const double Now = GetWorld()->GetTimeSeconds();
		if (ReadyCount == 50 && CapReachedAt == 0.0)
		{
			CapReachedAt = Now;
		}
		else if (ReadyCount == 50 && !bProvedCap && Now - CapReachedAt >= 1.25)
		{
			bProvedCap = true;
			// 여유 슬롯이 생겨도 두 원점의 후보가 차폐되면 활성화되지 않아야 함
			AActor* Obstacle = GetWorld()->SpawnActor<AActor>();
			if (!Require(Obstacle != nullptr, TEXT("스폰 차폐 액터 생성 실패")))
			{
				return;
			}
			FixtureActors.Add(Obstacle);
			Wall = Obstacle;
			UBoxComponent* Blocker = NewObject<UBoxComponent>(Obstacle);
			Obstacle->SetRootComponent(Blocker);
			Blocker->SetBoxExtent(FVector(4500, 1900, 500));
			Blocker->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Blocker->SetCollisionResponseToAllChannels(ECR_Block);
			Blocker->SetCanEverAffectNavigation(false);
			Blocker->RegisterComponent();
			AdvanceStep();
			for (const auto& Entry : SeenLives)
			{
				ABaseEnemyCharacter* Enemy = Entry.Key.Get();
				if (Enemy && Enemy->IsCombatReady())
				{
					const FDamageEvent DamageEvent;
					if (!Require(Enemy->TakeDamage(100000.f, DamageEvent, Player->GetController(), Player.Get()) > 0.f,
						TEXT("풀 재사용 시험용 적 처치 실패")))
					{
						return;
					}
					break;
				}
			}
		}
		else if (Step == 1 && Require(ReadyCount == 49, TEXT("차폐된 스폰 지점에서 활성 슬롯 생성")))
		{
			if (Now - StepStarted >= 2.1)
			{
				Wall->Destroy();
				AdvanceStep();
			}
		}
		else if (Step == 2 && ReadyCount == 50 && bSawReuse)
		{
			FinishTest(EFunctionalTestResult::Succeeded, FString::Printf(
				TEXT("Waves 1–4, six curves, forced Swift and normal spawn, Runner, two origins, pursuit, blocked placement and recycled slot; peak=%d"),
				ReadyCountPeak));
		}
	}
}

bool AEnemyCombatFunctionalTest::CleanupRun()
{
	if (!bOwnsRun)
	{
		return true;
	}
	bOwnsRun = false;
	CleanupGameplayScenario();
	ABornToEndureGameModeBase* Run = Mode.Get();
	if (!Run)
	{
		return false;
	}
	Run->EndGame();
	if (GetWorldTimerManager().IsTimerActive(Run->GetWaveTimerHandle()))
	{
		return false;
	}
	for (TActorIterator<ABaseEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsCombatReady() && It->UsesPreparedPursuit())
		{
			return false;
		}
	}
	Mode.Reset();
	SeenLives.Reset();
	SpawnPositions.Reset();
	return true;
}

void AEnemyCombatFunctionalTest::FinishTest(EFunctionalTestResult TestResult, const FString& Message)
{
	const bool bEndOwnedPIE = bOwnsRun && bPIEBeganUnderAutomation && GEditor && GEditor->PlayWorld == GetWorld();
	const bool bClean = CleanupRun();
	const bool bPassed = bClean && TestResult == EFunctionalTestResult::Succeeded;
	AddAttemptEvidence(TEXT("Terminal"), bPassed ? TEXT("Passed") : TEXT("Failed"),
		TestResult == EFunctionalTestResult::Succeeded ? TEXT("Passed") : TEXT("Failed"),
		bClean ? TEXT("Passed") : TEXT("Failed"), Message);
	DetachAttempt();
	Super::FinishTest(bClean ? TestResult : EFunctionalTestResult::Failed, Message);
	if (bEndOwnedPIE)
	{
		// 네이티브 실행기가 같은 맵을 재사용하기 전에 사망·위치·입력 상태가 담긴 PIE 종료
		GEditor->RequestEndPlayMap();
	}
}

void AEnemyCombatFunctionalTest::AddAttemptEvidence(const TCHAR* Phase, const TCHAR* Outcome,
	const TCHAR* Assertions, const TCHAR* Cleanup, const FString& Detail) const
{
	const FString Evidence = FString::Printf(
		TEXT("Phase=%s TestId=\"%s\" AttemptId=%s World=%s Actor=%s Scenario=%s %s"),
		Phase, *(TestPrefix + GetScenarioActorName(Scenario)), *AttemptId.ToString(EGuidFormats::Digits),
		*GetWorld()->GetPackage()->GetName(), *GetPathName(),
		*StaticEnum<EEnemyCombatScenario>()->GetNameStringByValue(static_cast<int64>(Scenario)),
		*Detail);
	if (OwningTest)
	{
		OwningTest->AddInfo(FCString::Strcmp(Phase, TEXT("Terminal")) == 0 ? FString::Printf(
			TEXT("%s Outcome=%s Assertions=%s Cleanup=%s"), *Evidence, Outcome, Assertions, Cleanup) : Evidence);
	}
}

void AEnemyCombatFunctionalTest::DetachAttempt()
{
	if (AutomationEndHandle.IsValid())
	{
		FAutomationTestFramework::Get().OnTestEndEvent.Remove(AutomationEndHandle);
		AutomationEndHandle.Reset();
	}
	OwningTest = nullptr;
}

void AEnemyCombatFunctionalTest::AbortAttempt()
{
	if (OwningTest)
	{
		const bool bHadStarted = bOwnsRun;
		const bool bClean = CleanupRun();
		AddAttemptEvidence(TEXT("Terminal"), TEXT("Aborted"), bHadStarted ? TEXT("Incomplete") : TEXT("NotRun"),
			bClean ? TEXT("Passed") : TEXT("Failed"), TEXT("Native execution ended before scenario completion"));
	}
	DetachAttempt();
}

void AEnemyCombatFunctionalTest::OnAutomationEnded(FAutomationTestBase* Test)
{
	if (Test == OwningTest)
	{
		AbortAttempt();
	}
}

void AEnemyCombatFunctionalTest::CleanUp()
{
	AbortAttempt();
	Super::CleanUp();
}

void AEnemyCombatFunctionalTest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AbortAttempt();
	Super::EndPlay(EndPlayReason);
}
