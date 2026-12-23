/**
 * @file CombatContractTestProbe.h
 * @brief 엔진 피해·겹침과 기존 보상 콜백을 수집하는 에디터 시험 프로브입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Data/GameTypes.h"
#include "Engine/HitResult.h"
#include "UObject/Object.h"
#include "CombatContractTestProbe.generated.h"

class AActor;
class AController;
class UDamageType;
class UPrimitiveComponent;

UCLASS()
class UCombatContractTestProbe : public UObject
{
	GENERATED_BODY()

public:
	int32 AnyCount = 0;
	int32 PointCount = 0;
	int32 RadialCount = 0;
	float AnyDamage = 0.f;
	float PointDamage = 0.f;
	float RadialDamage = 0.f;
	FVector Location = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;
	FName HitBone = NAME_None;
	TWeakObjectPtr<UPrimitiveComponent> Component;
	TFunction<void()> OnAny;
	TFunction<void()> OnPoint;
	TFunction<void()> OnRadial;
	TFunction<void()> OnOverlapEnded;
	TFunction<void()> OnReward;

	UFUNCTION()
	void ReceiveAny(AActor* Target, float Damage, const UDamageType* Type, AController* Instigator, AActor* Causer);

	UFUNCTION()
	void ReceivePoint(AActor* Target, float Damage, AController* Instigator, FVector HitLocation,
		UPrimitiveComponent* HitComponent, FName Bone, FVector ShotDirection, const UDamageType* Type, AActor* Causer);

	UFUNCTION()
	void ReceiveRadial(AActor* Target, float Damage, const UDamageType* Type, FVector Origin,
		const FHitResult& Hit, AController* Instigator, AActor* Causer);

	UFUNCTION()
	void ReceiveOverlapEnd(AActor* Target, AActor* Other);

	UFUNCTION()
	void ReceiveReward(const FEnemyRewardPayload& Payload);
};

UCLASS()
class ACombatContractForwardingEnemy : public ABaseEnemyCharacter
{
	GENERATED_BODY()

public:
	TFunction<void()> OnForwarding;
	bool bPassZeroToSuper = false;
	bool bSaveForwardedEvent = false;
	TOptional<FCombatDamageEvent> SavedForwardedEvent;
	float TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;
};

UCLASS()
class ACombatContractForwardingPet : public APetCompanionCharacter
{
	GENERATED_BODY()

public:
	bool bRejectForwardedDamage = false;
	float TakeDamage(float Amount, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;
};
