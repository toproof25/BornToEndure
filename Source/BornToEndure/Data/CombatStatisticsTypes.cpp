/**
 * @file CombatStatisticsTypes.cpp
 * @brief Pet 인스턴스별 전투 통계 누적, 병합, 정렬 및 표시 문자열 유틸리티를 구현합니다.
 */

#include "Data/CombatStatisticsTypes.h"

void FPetInstanceCombatStats::AddDamage(
	ECombatDamageSourceCategory Category,
	FName SourceId,
	const FText& SourceDisplayName,
	float Amount,
	int32 Hits)
{
	if (!FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return;
	}

	TotalDamage += Amount;

	const FName NormalizedId = SourceId.IsNone() ? FName(TEXT("Unknown")) : SourceId;
	const FCombatDamageSourceKey Key{Category, NormalizedId};
	FCombatDamageSourceStat& Entry = DamageBySource.FindOrAdd(Key);
	Entry.Category = Category;
	Entry.SourceId = NormalizedId;
	if (Entry.DisplayName.IsEmpty())
	{
		Entry.DisplayName = SourceDisplayName.IsEmpty()
			? FText::FromName(NormalizedId)
			: SourceDisplayName;
	}
	Entry.TotalDamage += Amount;
	Entry.HitCount += FMath::Max(0, Hits);
}

void FPetInstanceCombatStats::MergeFrom(const FPetInstanceCombatStats& Other)
{
	if (!PetInstanceId.IsValid() && Other.PetInstanceId.IsValid())
	{
		PetInstanceId = Other.PetInstanceId;
	}
	if (PetRowName.IsNone() && !Other.PetRowName.IsNone())
	{
		PetRowName = Other.PetRowName;
	}
	if (PetDisplayName.IsEmpty() && !Other.PetDisplayName.IsEmpty())
	{
		PetDisplayName = Other.PetDisplayName;
	}

	if (FMath::IsFinite(Other.TotalDamage) && Other.TotalDamage > 0.f)
	{
		TotalDamage += Other.TotalDamage;
	}
	KillCount += FMath::Max(0, Other.KillCount);

	for (const TPair<FCombatDamageSourceKey, FCombatDamageSourceStat>& Pair : Other.DamageBySource)
	{
		const FCombatDamageSourceStat& Source = Pair.Value;
		if (!FMath::IsFinite(Source.TotalDamage) || Source.TotalDamage <= 0.f)
		{
			continue;
		}
		FCombatDamageSourceStat& Dest = DamageBySource.FindOrAdd(Pair.Key);
		Dest.Category = Source.Category;
		Dest.SourceId = Source.SourceId;
		if (Dest.DisplayName.IsEmpty())
		{
			Dest.DisplayName = Source.DisplayName.IsEmpty()
				? FText::FromName(Source.SourceId)
				: Source.DisplayName;
		}
		Dest.TotalDamage += Source.TotalDamage;
		Dest.HitCount += FMath::Max(0, Source.HitCount);
	}
}

TArray<FCombatDamageSourceStat> FPetInstanceCombatStats::GetSortedDamageBreakdown() const
{
	TArray<FCombatDamageSourceStat> Result;
	Result.Reserve(DamageBySource.Num());
	for (const TPair<FCombatDamageSourceKey, FCombatDamageSourceStat>& Pair : DamageBySource)
	{
		Result.Add(Pair.Value);
	}

	Result.Sort([](const FCombatDamageSourceStat& A, const FCombatDamageSourceStat& B)
	{
		if (!FMath::IsNearlyEqual(A.TotalDamage, B.TotalDamage, 0.01f))
		{
			return A.TotalDamage > B.TotalDamage;
		}
		if (A.Category != B.Category)
		{
			return static_cast<uint8>(A.Category) < static_cast<uint8>(B.Category);
		}
		return A.SourceId.LexicalLess(B.SourceId);
	});
	return Result;
}

float FPetInstanceCombatStats::GetDamageForSource(ECombatDamageSourceCategory Category, FName SourceId) const
{
	const FCombatDamageSourceKey Key{Category, SourceId.IsNone() ? FName(TEXT("Unknown")) : SourceId};
	const FCombatDamageSourceStat* Entry = DamageBySource.Find(Key);
	return Entry ? Entry->TotalDamage : 0.f;
}

float FPetInstanceCombatStats::GetCategoryTotalDamage(ECombatDamageSourceCategory Category) const
{
	float Sum = 0.f;
	for (const TPair<FCombatDamageSourceKey, FCombatDamageSourceStat>& Pair : DamageBySource)
	{
		if (Pair.Key.Category == Category)
		{
			Sum += Pair.Value.TotalDamage;
		}
	}
	return Sum;
}

FText FPetInstanceCombatStats::GetCategoryDisplayLabel(ECombatDamageSourceCategory Category)
{
	switch (Category)
	{
	case ECombatDamageSourceCategory::Weapon:
		return FText::FromString(TEXT("무기"));
	case ECombatDamageSourceCategory::ActiveSkill:
		return FText::FromString(TEXT("스킬"));
	case ECombatDamageSourceCategory::WeaponEffect:
		return FText::FromString(TEXT("효과"));
	case ECombatDamageSourceCategory::StatusEffect:
		return FText::FromString(TEXT("상태"));
	default:
		return FText::FromString(TEXT("기타"));
	}
}

FText FPetInstanceCombatStats::FormatWeaponEffectDisplayName(FName AssetName)
{
	FString NameStr = AssetName.ToString();
	NameStr.RemoveFromStart(TEXT("DA_WeaponEffect_"));
	NameStr.RemoveFromStart(TEXT("DA_"));
	NameStr.ReplaceInline(TEXT("_"), TEXT(" "));
	return FText::FromString(NameStr.IsEmpty() ? AssetName.ToString() : NameStr);
}
