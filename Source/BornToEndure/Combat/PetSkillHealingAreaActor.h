/**
 * @file PetSkillHealingAreaActor.h
 * @brief 범위 안의 소유 펫을 주기적으로 회복하고 장판 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "PetSkillHealingAreaActor.generated.h"

class APetCompanionCharacter;
class FPetActiveSkillAssetLease;
class UNiagaraComponent;
struct FPetSkillHealingAreaEffect;

UCLASS()
class APetSkillHealingAreaActor : public AActor
{
	GENERATED_BODY()

public:
	APetSkillHealingAreaActor();

	/** 고정된 월드 좌표에서 첫 회복 주기를 예약합니다. */
	bool InitializeArea(APetCompanionCharacter& Source, const FVector& Center,
		const FPetSkillHealingAreaEffect& Effect, TSharedPtr<const FPetActiveSkillAssetLease> AssetLease);
	void StopArea();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ProcessHealTick();

	TWeakObjectPtr<APetCompanionCharacter> SourcePet;
	FTimerHandle HealTimer;
	double ExpiresAt = 0.0;
	double NextHealAt = 0.0;
	float HealPerTick = 0.f;
	float RadiusCm = 0.f;
	float IntervalSeconds = 0.f;
	TSharedPtr<const FPetActiveSkillAssetLease> SkillAssetLease;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> AreaFx;
};
