/**
 * @file CombatStatusEffectTypes.h
 * @brief 상태이상 에셋과 공격 스냅샷 사이의 값 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "CombatStatusEffectTypes.generated.h"

UENUM(BlueprintType)
enum class ECombatStatusStackPolicy : uint8
{
	Ignore,
	Refresh,
	AddUpToCap
};

UENUM(BlueprintType)
enum class ECombatPeriodicDamageMode : uint8
{
	Fixed,
	FractionOfMaxHealth
};

UENUM(BlueprintType)
enum class ECombatMoveSpeedReductionMode : uint8
{
	Fixed,
	Fraction
};

USTRUCT(BlueprintType)
struct FCombatPeriodicDamageSpec
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	bool bEnabled = false;

	UPROPERTY(EditDefaultsOnly)
	ECombatPeriodicDamageMode Mode = ECombatPeriodicDamageMode::Fixed;

	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0"))
	float Magnitude = 0.f;

	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0.001"))
	float IntervalSeconds = 1.f;

	/** 0이면 지속 시간과 수명으로만 제한합니다. */
	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0"))
	int32 MaxExecutions = 0;

	UPROPERTY(EditDefaultsOnly)
	bool bExecuteOnApply = false;

	UPROPERTY(EditDefaultsOnly, meta = (Categories = "Combat.Element"))
	FGameplayTag Element;
};

USTRUCT(BlueprintType)
struct FCombatMoveSpeedEffectSpec
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	bool bEnabled = false;

	UPROPERTY(EditDefaultsOnly)
	ECombatMoveSpeedReductionMode Mode = ECombatMoveSpeedReductionMode::Fixed;

	/** 고정 감소는 cm/s, 비율 감소는 0~1입니다. */
	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0"))
	float Reduction = 0.f;
};

USTRUCT(BlueprintType)
struct FCombatStatusEffectSpec
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, meta = (Categories = "Combat.Status"))
	FGameplayTag StatusTag;

	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0.001"))
	float DurationSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "1"))
	int32 MaxStacks = 1;

	UPROPERTY(EditDefaultsOnly)
	ECombatStatusStackPolicy StackPolicy = ECombatStatusStackPolicy::Ignore;

	UPROPERTY(EditDefaultsOnly)
	FCombatPeriodicDamageSpec PeriodicDamage;

	UPROPERTY(EditDefaultsOnly)
	FCombatMoveSpeedEffectSpec MoveSpeed;
};

USTRUCT()
struct FCombatStatusApplication
{
	GENERATED_BODY()

	UPROPERTY()
	FCombatStatusEffectSpec EffectSpec;

	UPROPERTY()
	float Chance = 1.f;
};
