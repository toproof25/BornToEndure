/**
 * @file CombatStatusEffectDataAsset.h
 * @brief 여러 무기와 스킬이 공유하는 상태이상 설정과 표시 정보를 보관합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/CombatStatusEffectTypes.h"
#include "CombatStatusEffectDataAsset.generated.h"

UCLASS(BlueprintType)
class BORNTOENDURE_API UCombatStatusEffectDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FCombatStatusEffectSpec EffectSpec;

	/** 공격 설정에 복사할 수 있는 정의인지 검사합니다. */
	bool IsEffectSpecValid() const
	{
		const FGameplayTag StatusRoot = FGameplayTag::RequestGameplayTag(TEXT("Combat.Status"));
		const FGameplayTag ElementRoot = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element"));
		const FCombatPeriodicDamageSpec& Damage = EffectSpec.PeriodicDamage;
		const FCombatMoveSpeedEffectSpec& Move = EffectSpec.MoveSpeed;

		return EffectSpec.StatusTag.MatchesTag(StatusRoot) && EffectSpec.StatusTag != StatusRoot
			&& FMath::IsFinite(EffectSpec.DurationSeconds) && EffectSpec.DurationSeconds > 0.f
			&& EffectSpec.MaxStacks > 0 && EffectSpec.StackPolicy <= ECombatStatusStackPolicy::AddUpToCap
			&& (!Damage.bEnabled || (Damage.Mode <= ECombatPeriodicDamageMode::FractionOfMaxHealth
				&& FMath::IsFinite(Damage.Magnitude) && Damage.Magnitude > 0.f
				&& (Damage.Mode == ECombatPeriodicDamageMode::Fixed || Damage.Magnitude <= 1.f)
				&& FMath::IsFinite(Damage.IntervalSeconds) && Damage.IntervalSeconds >= 0.001f
				&& Damage.MaxExecutions >= 0
				&& (!Damage.Element.IsValid() || (Damage.Element.MatchesTag(ElementRoot) && Damage.Element != ElementRoot))))
			&& (!Move.bEnabled || (Move.Mode <= ECombatMoveSpeedReductionMode::Fraction
				&& FMath::IsFinite(Move.Reduction) && Move.Reduction > 0.f
				&& (Move.Mode == ECombatMoveSpeedReductionMode::Fixed || Move.Reduction <= 1.f)));
	}
};
