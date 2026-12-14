/**
 * @file ElementCombatComponent.cpp
 * @brief 활성화별 저항을 갱신하고 유한한 비음수 속성 피해를 계산합니다.
 */
#include "Component/ElementCombatComponent.h"
#include "Combat/CombatDamageMath.h"
#include "GameplayTagContainer.h"
#include "Data/DataTableRow/EnemyDataRow.h"

UElementCombatComponent::UElementCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UElementCombatComponent::InitializeElementResistance(const TArray<FEnemyElementResistanceEntry>& ElementResistances)
{
	ElementResistanceMap.Reset();
	for (const FEnemyElementResistanceEntry& Entry : ElementResistances)
	{
		if (!BTECombatDamage::IsElement(Entry.ElementTag) || !FMath::IsFinite(Entry.ResistanceValue))
		{
			UE_LOG(LogTemp, Warning, TEXT("[UElementCombatComponent] [P03][InitializeElementResistance] 저항 거부 태그=%s 값=%f"), *Entry.ElementTag.ToString(), Entry.ResistanceValue);
			continue;
		}
		ElementResistanceMap.Add(Entry.ElementTag, FMath::Clamp(Entry.ResistanceValue, 0.f, 1.f));
	}
	UE_LOG(LogTemp, Display, TEXT("[UElementCombatComponent] [P03][InitializeElementResistance] 저항 갱신 Owner=%s 항목=%d"), *GetNameSafe(GetOwner()), ElementResistanceMap.Num());
}

float UElementCombatComponent::CalculateDamageWithElementResistance(float BaseDamage, const FGameplayTag& ElementTag) const
{
	return BTECombatDamage::Calculate(BaseDamage, GetElementResistance(ElementTag), 0.0, MAX_flt);
}

float UElementCombatComponent::GetElementResistance(const FGameplayTag& ElementTag) const
{
	return ElementResistanceMap.FindRef(BTECombatDamage::NormalizeElement(ElementTag));
}
