/**
 * @file EnemyDataRow.cpp
 * @brief 웨이브 적 행의 식별자, 스탯과 속성 입력을 검증합니다.
 */
#include "Data/DataTableRow/EnemyDataRow.h"

#include "Combat/CombatDamageMath.h"

bool FEnemyDataRow::ValidateForWave(FName RowName, FString& OutError) const
{
	OutError.Reset();
	if (RowName.IsNone() || EnemyID != RowName || !EnemyPrimaryDataAsset.IsValid()
		|| EnemyPrimaryDataAsset.PrimaryAssetType != FPrimaryAssetType(TEXT("EnemyData")))
	{
		OutError = TEXT("웨이브 적 행 ID 또는 EnemyData 기본 에셋 ID 오류");
		return false;
	}

	// 전투 입력과 보상 범위 확인
	const auto IsNonNegative = [](float Value) { return FMath::IsFinite(Value) && Value >= 0.f; };
	const auto IsPositive = [](float Value) { return FMath::IsFinite(Value) && Value > 0.f; };
	const auto IsChance = [&IsNonNegative](float Value) { return IsNonNegative(Value) && Value <= 1.f; };
	if (!IsPositive(Health) || !IsNonNegative(AttackPower) || !IsNonNegative(DefensePower)
		|| !IsNonNegative(MovementSpeed) || !IsPositive(ContactInterval) || !IsNonNegative(ContactReach)
		|| (ContactElement.IsValid() && !BTECombatDamage::IsElement(ContactElement))
		|| !IsChance(SwiftChance) || !IsPositive(SwiftSpeedMultiplier) || !IsPositive(SwiftCooldownMultiplier)
		|| !IsPositive(SwiftGoldMultiplier) || !IsNonNegative(RewardExp) || RewardGold < 0
		|| !IsChance(BonusGoldChance) || BonusGoldAmount < 0 || (BonusGoldChance > 0.f && BonusGoldAmount == 0))
	{
		OutError = TEXT("웨이브 적 스탯, 접촉 또는 보상 범위 오류");
		return false;
	}

	// 정확한 속성 태그당 한 항목만 허용
	TSet<FGameplayTag> Elements;
	for (const FEnemyElementResistanceEntry& Entry : ElementResistances)
	{
		if (!BTECombatDamage::IsElement(Entry.ElementTag) || !IsChance(Entry.ResistanceValue)
			|| Elements.Contains(Entry.ElementTag))
		{
			OutError = TEXT("웨이브 적 저항 태그, 값 또는 중복 오류");
			return false;
		}
		Elements.Add(Entry.ElementTag);
	}
	return true;
}
