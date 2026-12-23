/**
 * @file CombatExtensionFixture.h
 * @brief 일반 적 상속과 공통 디스패치 확장 없이 전투 계약을 사용하는 시험 대상입니다.
 */
#pragma once

#include "Combat/CombatReceiver.h"
#include "Data/WeaponEffectDataAsset.h"
#include "GameFramework/Actor.h"
#include "CombatExtensionFixture.generated.h"

class UCombatStatusEffectComponent;
class USphereComponent;

UCLASS()
class ACombatExtensionReceiver : public AActor, public ICombatReceiver
{
	GENERATED_BODY()

public:
	ACombatExtensionReceiver();
	float TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;
	uint32 GetCombatGeneration() const override { return Generation; }
	bool IsCombatLifeReady() const override { return Health > 0.f; }
	ECombatSide GetCombatSide() const override { return ECombatSide::Enemy; }
	bool WasCombatGenerationKilled(uint32 InGeneration) const override;
	bool SupportsCombatStatus() const override { return true; }
	bool TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context) override;

	void ReuseLife();
	float GetHealth() const { return Health; }
	const FCombatDamageContext& GetLastSource() const { return LastSource; }
	USphereComponent* GetSphere() const { return Sphere; }
	UCombatStatusEffectComponent* GetStatus() const { return Status; }
	bool bBlockHealthWrite = false;
	bool bBlockEffectChild = false;
	TFunction<void()> OnCommitted;

private:
	bool CanWriteCombatHealth(const FCombatDamageContext& Context, AController* EventInstigator, AActor* Causer) const override;
	FCombatHitResult CommitCombatHit(float Amount, const FCombatDamageContext& Context, const FDamageEvent& Event,
		AController* EventInstigator, AActor* Causer) override;

	UPROPERTY()
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY()
	TObjectPtr<UCombatStatusEffectComponent> Status;
	FCombatDamageContext LastSource;
	float Health = 100.f;
	uint32 Generation = 1;
	uint32 KilledGeneration = 0;
};

UCLASS()
class UCombatExtensionSingleHopEffect : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
	bool SupportsScope(EWeaponProcScope Scope) const override;
	bool CanCreateHit() const override { return true; }
	bool PrepareOnHit(FWeaponEffectExecution& Execution) const override;
	void ExecuteOnHit(FWeaponEffectExecution& Execution) const override;

	bool bProbeUnauthorizedPreparation = false;
};
