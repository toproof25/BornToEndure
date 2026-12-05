/**
 * @file ElementCombatComponent.cpp
 * @brief 활성화별 저항을 갱신하고 유한한 비음수 속성 피해를 계산합니다.
 */
#include "Component/ElementCombatComponent.h"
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
		if (!Entry.ElementTag.IsValid() || !FMath::IsFinite(Entry.ResistanceValue))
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
	if (!FMath::IsFinite(BaseDamage) || BaseDamage <= 0.f)
	{
		return 0.f;
	}
	FGameplayTag Element = ElementTag;
	const FName Name = Element.GetTagName();
	if (Name != TEXT("Combat.Element.Fire") && Name != TEXT("Combat.Element.Water")
		&& Name != TEXT("Combat.Element.Ice") && Name != TEXT("Combat.Element.Poison")
		&& Name != TEXT("Combat.Element.Bleed") && Name != TEXT("Combat.Element.Normal"))
	{
		Element = FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	}
	const float Resistance = ElementResistanceMap.FindRef(Element);
	const float FinalDamage = BaseDamage * (1.f - Resistance);
	UE_LOG(LogTemp, Verbose, TEXT("[UElementCombatComponent] [P03][CalculateDamageWithElementResistance] 속성=%s 원본=%.2f 저항=%.2f 결과=%.2f"), *Element.ToString(), BaseDamage, Resistance, FinalDamage);
	return FinalDamage;
}
