/**
 * @file PetStatComponent.cpp
 * @brief Pet 기본값과 Source별 수정자를 계산하고 변경 완료 후 결과를 알립니다.
 */
#include "Component/PetStatComponent.h"

UPetStatComponent::UPetStatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPetStatComponent::BeginPlay()
{
	Super::BeginPlay();
}

void UPetStatComponent::InitializeBaseStats(const FPetBaseStatSheet& BaseStatSheet)
{
	BaseStats = BaseStatSheet.BaseValues;
	InvalidateCache();
	UE_LOG(LogTemp, Display, TEXT("[UPetStatComponent] [P02][InitializeBaseStats] 기본 스탯 준비 Owner=%s 항목=%d"),
		*GetNameSafe(GetOwner()), BaseStats.Num());
}

float UPetStatComponent::GetFinalStat(EPetStatType StatType) const
{
	if (StatType == EPetStatType::CurrentHealth && bHealthInitialized)
	{
		return CurrentHealth;
	}
	if (!bCacheDirty)
	{
		if (const float* Cached = CachedFinalStats.Find(StatType))
		{
			return *Cached;
		}
	}

	double Additive = 0.0;
	double Multiplier = 1.0;
	TOptional<float> Override;
	for (const FStatModifier& Mod : ActiveStatModifiers)
	{
		if (Mod.StatType != StatType)
		{
			continue;
		}
		switch (Mod.ModType)
		{
		case EStatModifierType::Additive:
			Additive += Mod.Value;
			break;
		case EStatModifierType::Multiplicative:
			Multiplier *= 1.0 + Mod.Value;
			break;
		case EStatModifierType::Override:
			// 배열의 부여 순서를 보존하여 마지막 Override가 우선합니다.
			Override = Mod.Value;
			break;
		}
	}

	const double Computed = Override.IsSet() ? Override.GetValue() : (BaseStats.FindRef(StatType) + Additive) * Multiplier;
	float Result = FMath::IsFinite(Computed) ? static_cast<float>(FMath::Clamp(Computed, 0.0, static_cast<double>(MAX_flt))) : 0.f;
	if (StatType == EPetStatType::CriticalRate)
	{
		Result = FMath::Clamp(Result, 0.f, 1.f);
	}
	CachedFinalStats.Add(StatType, Result);
	return Result;
}

TMap<EPetStatType, float> UPetStatComponent::BuildFinalStatSnapshot() const
{
	TMap<EPetStatType, float> Result;
	const UEnum* Types = StaticEnum<EPetStatType>();
	for (int32 Index = 0; Index < Types->NumEnums() - 1; ++Index)
	{
		const EPetStatType Type = static_cast<EPetStatType>(Types->GetValueByIndex(Index));
		Result.Add(Type, GetFinalStat(Type));
	}
	return Result;
}

const TMap<EPetStatType, float>& UPetStatComponent::GetFinalStats() const
{
	CachedFinalStats = BuildFinalStatSnapshot();
	bCacheDirty = false;
	return CachedFinalStats;
}

void UPetStatComponent::RecalculateStat(EPetStatType StatType)
{
	const float Previous = CachedFinalStats.FindRef(StatType);
	CachedFinalStats.Remove(StatType);
	const float Current = GetFinalStat(StatType);
	if (Previous != Current)
	{
		OnStatChanged.Broadcast(StatType, Current);
	}
}

void UPetStatComponent::InvalidateCache()
{
	CachedFinalStats.Reset();
	bCacheDirty = true;
}

void UPetStatComponent::ReplaceModifiersForSource(const FGuid& SourceId, TConstArrayView<FStatModifier> Modifiers)
{
	const FGuid SourceKey = SourceId;
	if (!SourceKey.IsValid() || bStatMutationInProgress)
	{
		return;
	}
	for (const FStatModifier& Mod : Modifiers)
	{
		if (!FMath::IsFinite(Mod.Value) || (!StaticEnum<EPetStatType>()->IsValidEnumValue(static_cast<int64>(Mod.StatType))
				|| static_cast<int64>(Mod.StatType) == StaticEnum<EPetStatType>()->GetMaxEnumValue())
			|| (!StaticEnum<EStatModifierType>()->IsValidEnumValue(static_cast<int64>(Mod.ModType))
				|| static_cast<int64>(Mod.ModType) == StaticEnum<EStatModifierType>()->GetMaxEnumValue()))
		{
			UE_LOG(LogTemp, Warning, TEXT("[UPetStatComponent] [P02][ReplaceModifiersForSource] 유효하지 않은 수정자 거부 Source=%s"), *SourceKey.ToString());
			return;
		}
	}

	const TArray<FStatModifier> SourceSnapshot(Modifiers);
	TGuardValue<bool> MutationGuard(bStatMutationInProgress, true);
	const TMap<EPetStatType, float> Previous = BuildFinalStatSnapshot();
	const int32 ExistingIndex = ActiveStatModifiers.IndexOfByPredicate(
		[&SourceKey](const FStatModifier& Mod) { return Mod.SourceId == SourceKey; });
	ActiveStatModifiers.RemoveAll([&SourceKey](const FStatModifier& Mod) { return Mod.SourceId == SourceKey; });
	int32 InsertIndex = ExistingIndex == INDEX_NONE ? ActiveStatModifiers.Num() : ExistingIndex;
	for (FStatModifier Mod : SourceSnapshot)
	{
		Mod.SourceId = SourceKey;
		ActiveStatModifiers.Insert(Mod, InsertIndex++);
	}
	InvalidateCache();
	// 최대 HP 감소 반영
	if (bHealthInitialized)
	{
		CurrentHealth = FMath::Min(CurrentHealth, GetFinalStat(EPetStatType::MaxHealth));
	}
	const TMap<EPetStatType, float> Current = BuildFinalStatSnapshot();
	CachedFinalStats = Current;
	bCacheDirty = false;
	int32 Notifications = 0;
	for (const auto& Pair : Current)
	{
		if (Previous.FindRef(Pair.Key) != Pair.Value)
		{
			++Notifications;
			OnStatChanged.Broadcast(Pair.Key, Pair.Value);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetStatComponent] [P02][ReplaceModifiersForSource] 반영 완료 Owner=%s Source=%s 수정자=%d 통지=%d"),
		*GetNameSafe(GetOwner()), *SourceKey.ToString(), Modifiers.Num(), Notifications);
}

void UPetStatComponent::RemoveModifiersForSource(const FGuid& SourceId)
{
	ReplaceModifiersForSource(SourceId, TConstArrayView<FStatModifier>());
}

void UPetStatComponent::InitializeHealthFromBase()
{
	if (bHealthInitialized)
	{
		return;
	}

	// 초기 HP와 유효 범위 확정
	const float MaxHealth = GetFinalStat(EPetStatType::MaxHealth);
	const float* InitialHealth = BaseStats.Find(EPetStatType::CurrentHealth);
	CurrentHealth = InitialHealth && FMath::IsFinite(*InitialHealth)
		? FMath::Clamp(*InitialHealth, 0.f, MaxHealth) : MaxHealth;
	bHealthInitialized = true;
	InvalidateCache();
}

float UPetStatComponent::ApplyHealthDamage(float ResolvedDamage)
{
	if (!bHealthInitialized || bStatMutationInProgress || !FMath::IsFinite(ResolvedDamage) || ResolvedDamage <= 0.f)
	{
		return 0.f;
	}

	const float Previous = CurrentHealth;
	CurrentHealth = FMath::Max(0.f, Previous - ResolvedDamage);
	CachedFinalStats.Add(EPetStatType::CurrentHealth, CurrentHealth);
	return Previous - CurrentHealth;
}

float UPetStatComponent::ApplyHealthHealing(float Amount)
{
	if (!bHealthInitialized || bStatMutationInProgress || !FMath::IsFinite(Amount) || Amount <= 0.f)
	{
		return 0.f;
	}

	// 최대 HP 제한 및 현재 HP 캐시 갱신
	const float Previous = CurrentHealth;
	const float MissingHealth = FMath::Max(0.f, GetFinalStat(EPetStatType::MaxHealth) - Previous);
	CurrentHealth += FMath::Min(Amount, MissingHealth);
	CachedFinalStats.Add(EPetStatType::CurrentHealth, CurrentHealth);
	return CurrentHealth - Previous;
}
