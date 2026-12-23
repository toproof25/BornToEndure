/**
 * @file EnemyCombatFunctionalTest.h
 * @brief 저장된 적 전투 맵에서 네 가지 시나리오의 실행 및 정리를 검증합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "FunctionalTest.h"
#include "EnemyCombatFunctionalTest.generated.h"

class ABaseEnemyCharacter;
class ABornToEndureGameModeBase;
class APetCompanionCharacter;
class APlayerCharacter;
class ACombatExtensionReceiver;
class ABaseProjectile;
class AWeaponAreaActor;
class UObject;
class FAutomationTestBase;

UENUM()
enum class EEnemyCombatScenario : uint8
{
	Waves,
	Contact,
	Chain,
	Rewards
};

UCLASS()
class BORNTOENDUREPETAITESTS_API AEnemyCombatFunctionalTest : public AFunctionalTest
{
	GENERATED_BODY()

public:
	AEnemyCombatFunctionalTest();
	bool IsEditorOnlyLoadedInPIE() const override { return true; }

	UPROPERTY(EditInstanceOnly, Category = "Enemy Combat")
	EEnemyCombatScenario Scenario = EEnemyCombatScenario::Waves;

	static FString GetScenarioActorName(EEnemyCombatScenario InScenario);

protected:
	void BeginPlay() override;
	void PrepareTest() override;
	void CleanUp() override;
	bool IsReady_Implementation() override;
	void StartTest() override;
	void Tick(float DeltaSeconds) override;
	void FinishTest(EFunctionalTestResult TestResult, const FString& Message) override;
	void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<ABornToEndureGameModeBase> Mode;
	TMap<TWeakObjectPtr<ABaseEnemyCharacter>, uint32> SeenLives;
	TMap<TWeakObjectPtr<ABaseEnemyCharacter>, FVector> SpawnPositions;
	FGuid AttemptId;
	int32 ExpectedWave = 1;
	int32 ReadyCountPeak = 0;
	bool bSawWest = false;
	bool bSawEast = false;
	bool bSawNormal = false;
	bool bSawSwift = false;
	bool bSawRunner = false;
	bool bOwnsRun = false;
	bool bPIEBeganUnderAutomation = false;
	bool bSawReuse = false;
	bool bProvedCap = false;
	bool bSawMotion = false;
	double CapReachedAt = 0.0;
	FDelegateHandle AutomationEndHandle;
	FAutomationTestBase* OwningTest = nullptr;
	FGuid PendingPetSpawn;

	TWeakObjectPtr<APlayerCharacter> Player;
	TWeakObjectPtr<APetCompanionCharacter> Pet;
	TWeakObjectPtr<ABaseEnemyCharacter> Subject;
	TWeakObjectPtr<ACombatExtensionReceiver> Receiver;
	TWeakObjectPtr<AActor> Wall;
	TWeakObjectPtr<ABaseProjectile> Projectile;
	TArray<TWeakObjectPtr<AActor>> FixtureActors;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> FixtureDefinitions;
	TArray<double> HitTimes;
	TArray<float> HitHealth;
	FVector FirstPosition;
	double StepStarted = 0.0;
	float PreviousHealth = 0.f;
	float PreviousPetHealth = 0.f;
	float InitialSpeed = 0.f;
	float InitialExp = 0.f;
	float InitialPetDamage = 0.f;
	float ExpectedPetDamage = 0.f;
	int32 InitialGold = 0;
	int32 Confirmations = 0;
	int32 Step = 0;
	uint32 SubjectGeneration = 0;
	bool bInitialInvincibility = false;
	bool bOwnsPet = false;
	bool bCompetingHitRejected = false;

	bool IsExpectedWorld() const;
	bool CleanupRun();
	void StartGameplayScenario();
	void BeginGameplayScenario();
	void TickGameplayScenario();
	void CleanupGameplayScenario();
	void TickContact(double Elapsed);
	void TickChain(double Elapsed);
	void TickRewards(double Elapsed);
	void AdvanceStep();
	bool Require(bool bCondition, const TCHAR* Failure);
	void AbortAttempt();
	void DetachAttempt();
	void OnAutomationEnded(FAutomationTestBase* Test);
	bool RequestPIECancellation(const TCHAR* Phase);
	void AddAttemptEvidence(const TCHAR* Phase, const TCHAR* Outcome, const TCHAR* Assertions,
		const TCHAR* Cleanup, const FString& Detail) const;
};
