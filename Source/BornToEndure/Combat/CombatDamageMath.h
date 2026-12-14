/**
 * @file CombatDamageMath.h
 * @brief 속성 정규화와 체력 한도를 적용하는 공통 피해 계산입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

namespace BTECombatDamage
{
	inline bool IsElement(const FGameplayTag& Tag)
	{
		const FGameplayTag Root = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element"));
		return Tag.IsValid() && Tag != Root
			&& FGameplayTag::RequestGameplayTag(Tag.GetTagName(), false).IsValid() && Tag.MatchesTag(Root);
	}

	inline FGameplayTag NormalizeElement(const FGameplayTag& Tag)
	{
		return IsElement(Tag) ? Tag : FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	}

	/** 유한한 원시 피해를 저항과 방어로 완화한 뒤 남은 HP로 제한합니다. */
	inline float Calculate(float Amount, float Resistance, double Defense, float Health)
	{
		if (!FMath::IsFinite(Amount) || Amount <= 0.f || !FMath::IsFinite(Health) || Health <= 0.f)
		{
			return 0.f;
		}

		const double ClampedResistance = FMath::IsFinite(Resistance) ? FMath::Clamp(static_cast<double>(Resistance), 0.0, 1.0) : 0.0;
		const double ClampedDefense = FMath::IsFinite(Defense) ? FMath::Max(0.0, Defense) : 0.0;
		const double Resolved = static_cast<double>(Amount) * (1.0 - ClampedResistance) * (100.0 / (100.0 + ClampedDefense));
		return static_cast<float>(FMath::Min(Resolved, static_cast<double>(Health)));
	}
}
