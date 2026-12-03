/**
 * @file CombatStatusEffectTypes.h
 * @brief 상태이상의 수명과 주기 피해·스탯 보정 항목의 데이터 계약을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "StructUtils/InstancedStruct.h"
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

UENUM(BlueprintType)
enum class ECombatStatusStat : uint8
{
	MoveSpeed,
	AttackPower,
	Defense,
	AttackSpeed
};

UENUM(BlueprintType)
enum class ECombatStatModifierMode : uint8
{
	Fixed,
	Fraction
};

USTRUCT()
struct FCombatStatusEffectEntry
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Periodic Damage"))
struct FCombatPeriodicDamageEntry : public FCombatStatusEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	FCombatPeriodicDamageSpec Damage{};
};

USTRUCT(meta = (DisplayName = "Stat Modifier"))
struct FCombatStatModifierEntry : public FCombatStatusEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	ECombatStatusStat Stat = ECombatStatusStat::MoveSpeed;

	UPROPERTY(EditDefaultsOnly)
	ECombatStatModifierMode Mode = ECombatStatModifierMode::Fixed;

	/** 음수는 감소, 양수는 증가입니다. 비율 모드에서 0.2는 20%입니다. */
	UPROPERTY(EditDefaultsOnly)
	float Magnitude = 0.f;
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

	/** 기존 에셋의 주기 피해와 이동 보정은 Effects가 비어 있을 때 사용합니다. */
	UPROPERTY()
	FCombatPeriodicDamageSpec PeriodicDamage;

	UPROPERTY()
	FCombatMoveSpeedEffectSpec MoveSpeed;

	/** 모든 항목은 이 상태의 만료와 중첩 정책을 공유합니다. */
	UPROPERTY(EditDefaultsOnly, meta = (BaseStruct = "/Script/BornToEndure.CombatStatusEffectEntry", ExcludeBaseStruct))
	TArray<FInstancedStruct> Effects{};

	/** 저장된 정의의 공통 수명과 적용할 항목을 검증합니다. */
	bool IsValid() const
	{
		const FGameplayTag StatusRoot = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status"));
		const FGameplayTag ElementRoot = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element"));
		if (!StatusTag.MatchesTag(StatusRoot) || StatusTag == StatusRoot
			|| !FMath::IsFinite(DurationSeconds) || DurationSeconds <= 0.f
			|| MaxStacks <= 0 || StackPolicy > ECombatStatusStackPolicy::AddUpToCap)
		{
			return false;
		}

		// 주기 피해 항목의 공통 수치와 속성 검증
		const auto IsDamageValid = [ElementRoot](const FCombatPeriodicDamageSpec& Damage)
		{
			return !Damage.bEnabled || (Damage.Mode <= ECombatPeriodicDamageMode::FractionOfMaxHealth
				&& FMath::IsFinite(Damage.Magnitude) && Damage.Magnitude > 0.f
				&& (Damage.Mode == ECombatPeriodicDamageMode::Fixed || Damage.Magnitude <= 1.f)
				&& FMath::IsFinite(Damage.IntervalSeconds) && Damage.IntervalSeconds >= 0.001f
				&& Damage.MaxExecutions >= 0
				&& (!Damage.Element.IsValid() || (Damage.Element.MatchesTag(ElementRoot) && Damage.Element != ElementRoot)));
		};

		if (Effects.IsEmpty())
		{
			return IsDamageValid(PeriodicDamage)
				&& (!MoveSpeed.bEnabled || (MoveSpeed.Mode <= ECombatMoveSpeedReductionMode::Fraction
					&& FMath::IsFinite(MoveSpeed.Reduction) && MoveSpeed.Reduction > 0.f
					&& (MoveSpeed.Mode == ECombatMoveSpeedReductionMode::Fixed || MoveSpeed.Reduction <= 1.f)));
		}

		// 사용자가 선택한 배열 항목의 타입과 값 검증
		for (const FInstancedStruct& Entry : Effects)
		{
			if (const FCombatPeriodicDamageEntry* DamageEntry = Entry.GetPtr<FCombatPeriodicDamageEntry>())
			{
				if (!IsDamageValid(DamageEntry->Damage))
				{
					return false;
				}
				continue;
			}

			const FCombatStatModifierEntry* StatEntry = Entry.GetPtr<FCombatStatModifierEntry>();
			if (!StatEntry || StatEntry->Stat > ECombatStatusStat::AttackSpeed
				|| StatEntry->Mode > ECombatStatModifierMode::Fraction || !FMath::IsFinite(StatEntry->Magnitude))
			{
				return false;
			}
		}
		return true;
	}
};
