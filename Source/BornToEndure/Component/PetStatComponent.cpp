/**
 * @file PetStatComponent.cpp
 * @brief Pet 기본값과 Source별 수정자를 계산하고 변경 완료 후 결과를 알립니다.
 */
#include "Component/PetStatComponent.h"
#include "GameFramework/Actor.h"

DEFINE_LOG_CATEGORY_STATIC(LogPetStatSynergy, Log, All);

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

bool UPetStatComponent::IsValidStatModifier(const FStatModifier& Modifier)
{
	const UEnum* StatTypes = StaticEnum<EPetStatType>();
	const UEnum* ModifierTypes = StaticEnum<EStatModifierType>();
	const int64 StatType = static_cast<int64>(Modifier.StatType);
	const int64 ModifierType = static_cast<int64>(Modifier.ModType);
	return FMath::IsFinite(Modifier.Value)
		&& StatTypes->IsValidEnumValue(StatType) && StatType != StatTypes->GetMaxEnumValue()
		&& ModifierTypes->IsValidEnumValue(ModifierType) && ModifierType != ModifierTypes->GetMaxEnumValue();
}

bool UPetStatComponent::ApplyModifierBatch(TConstArrayView<FPetStatSourceUpdate> Updates,
	TConstArrayView<FGuid> OrderedSynergySources, TMap<EPetStatType, float>& OutChangedStats, bool bEndPlayCleanup)
{
	OutChangedStats.Reset();

	// 배치 전체 검증
	if ((bStatMutationInProgress && !bEndPlayCleanup) || (bEndPlayCleanup && !OrderedSynergySources.IsEmpty()))
	{
		UE_LOG(LogPetStatSynergy, Warning, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 배치 거부 Pet=%s 사유=재진입 또는 종료 요청 범위"),
			*GetNameSafe(GetOwner()));
		return false;
	}

	TSet<FGuid> SeenUpdates;
	for (const FPetStatSourceUpdate& Update : Updates)
	{
		if (!Update.SourceId.IsValid() || SeenUpdates.Contains(Update.SourceId)
			|| (bEndPlayCleanup && (!Update.Modifiers.IsEmpty() || !SynergySourceOrder.Contains(Update.SourceId))))
		{
			UE_LOG(LogPetStatSynergy, Warning, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 배치 거부 Pet=%s Source=%s 사유=무효·중복·범위 밖 Source"),
				*GetNameSafe(GetOwner()), *Update.SourceId.ToString());
			return false;
		}
		SeenUpdates.Add(Update.SourceId);
		for (const FStatModifier& Modifier : Update.Modifiers)
		{
			if (!IsValidStatModifier(Modifier))
			{
				UE_LOG(LogPetStatSynergy, Warning, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 배치 거부 Pet=%s Source=%s 스탯=%d 연산=%d 값=%g"),
					*GetNameSafe(GetOwner()), *Update.SourceId.ToString(), static_cast<int32>(Modifier.StatType),
					static_cast<int32>(Modifier.ModType), Modifier.Value);
				return false;
			}
		}
	}
	if (bEndPlayCleanup && SeenUpdates.Num() != SynergySourceOrder.Num())
	{
		UE_LOG(LogPetStatSynergy, Warning, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 종료 배치 거부 Pet=%s 요청=%d 활성Source=%d"),
			*GetNameSafe(GetOwner()), SeenUpdates.Num(), SynergySourceOrder.Num());
		return false;
	}

	TMap<FGuid, int32> SynergyRanks;
	for (int32 Index = 0; Index < OrderedSynergySources.Num(); ++Index)
	{
		const FGuid& Source = OrderedSynergySources[Index];
		if (!Source.IsValid() || SynergyRanks.Contains(Source))
		{
			UE_LOG(LogPetStatSynergy, Warning, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 배치 거부 Pet=%s 순서=%d 사유=무효·중복 시너지 Source"),
				*GetNameSafe(GetOwner()), Index);
			return false;
		}
		SynergyRanks.Add(Source, Index);
	}

	const TArray<FGuid> NewSynergyOrder(OrderedSynergySources);
	const bool bSynergyChanged = NewSynergyOrder != SynergySourceOrder;
	if (Updates.IsEmpty() && !bSynergyChanged)
	{
		return true;
	}

	// 기존 Source 순서와 단계별 우선순위 반영
	TGuardValue<bool> MutationGuard(bStatMutationInProgress, true);
	const TMap<EPetStatType, float> Previous = BuildFinalStatSnapshot();
	for (const FPetStatSourceUpdate& Update : Updates)
	{
		const int32 ExistingIndex = ActiveStatModifiers.IndexOfByPredicate(
			[&Update](const FStatModifier& Modifier) { return Modifier.SourceId == Update.SourceId; });
		ActiveStatModifiers.RemoveAll([&Update](const FStatModifier& Modifier) { return Modifier.SourceId == Update.SourceId; });
		int32 InsertIndex = ExistingIndex == INDEX_NONE ? ActiveStatModifiers.Num() : ExistingIndex;
		for (FStatModifier Modifier : Update.Modifiers)
		{
			Modifier.SourceId = Update.SourceId;
			ActiveStatModifiers.Insert(Modifier, InsertIndex++);
		}
	}
	if (!SynergyRanks.IsEmpty())
	{
		ActiveStatModifiers.StableSort([&SynergyRanks](const FStatModifier& A, const FStatModifier& B)
		{
			const int32* RankA = SynergyRanks.Find(A.SourceId);
			const int32* RankB = SynergyRanks.Find(B.SourceId);
			return (RankA ? *RankA : INDEX_NONE) < (RankB ? *RankB : INDEX_NONE);
		});
	}
	SynergySourceOrder = NewSynergyOrder;

	// 최종 최대 HP 제한 및 변경값 계산
	InvalidateCache();
	if (bHealthInitialized)
	{
		CurrentHealth = FMath::Min(CurrentHealth, GetFinalStat(EPetStatType::MaxHealth));
	}
	CachedFinalStats = BuildFinalStatSnapshot();
	bCacheDirty = false;
	for (const auto& Pair : CachedFinalStats)
	{
		const float PreviousValue = Previous.FindRef(Pair.Key);
		if (PreviousValue != Pair.Value)
		{
			OutChangedStats.Add(Pair.Key, Pair.Value);
			if (bSynergyChanged)
			{
				UE_LOG(LogPetStatSynergy, Verbose, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 최종 스탯 변경 Pet=%s 스탯=%s 이전=%g 현재=%g"),
					*GetNameSafe(GetOwner()), *StaticEnum<EPetStatType>()->GetNameStringByValue(static_cast<int64>(Pair.Key)),
					PreviousValue, Pair.Value);
			}
		}
	}
	if (bSynergyChanged || bEndPlayCleanup)
	{
		UE_LOG(LogPetStatSynergy, Display, TEXT("[UPetStatComponent] [P06][ApplyModifierBatch] 스탯 배치 반영 Pet=%s 변경Source=%d 활성Source=%d 변경스탯=%d 종료=%d"),
			*GetNameSafe(GetOwner()), Updates.Num(), SynergySourceOrder.Num(), OutChangedStats.Num(), bEndPlayCleanup);
	}
	return true;
}

void UPetStatComponent::BroadcastStatChanges(const TMap<EPetStatType, float>& Changes)
{
	if (bStatMutationInProgress)
	{
		return;
	}

	// 통지 중 재진입 및 종료 이후 방송 차단
	TGuardValue<bool> MutationGuard(bStatMutationInProgress, true);
	const AActor* Owner = GetOwner();
	const bool bWasBegunPlay = IsValid(Owner) && Owner->HasActorBegunPlay();
	TArray<EPetStatType> ChangedTypes;
	Changes.GetKeys(ChangedTypes);
	ChangedTypes.Sort();
	for (EPetStatType Type : ChangedTypes)
	{
		if (Owner && (!IsValid(Owner) || Owner->IsActorBeingDestroyed() || (bWasBegunPlay && !Owner->HasActorBegunPlay())))
		{
			break;
		}
		OnStatChanged.Broadcast(Type, Changes.FindChecked(Type));
	}
}

void UPetStatComponent::ReplaceModifiersForSource(const FGuid& SourceId, TConstArrayView<FStatModifier> Modifiers)
{
	if (!SourceId.IsValid() || IsApplyingModifiers())
	{
		return;
	}

	const FPetStatSourceUpdate Update{SourceId, TArray<FStatModifier>(Modifiers)};
	TMap<EPetStatType, float> ChangedStats;
	if (ApplyModifierBatch(MakeArrayView(&Update, 1), SynergySourceOrder, ChangedStats))
	{
		BroadcastStatChanges(ChangedStats);
		UE_LOG(LogTemp, Display, TEXT("[UPetStatComponent] [P02][ReplaceModifiersForSource] 반영 완료 Owner=%s Source=%s 수정자=%d 통지=%d"),
			*GetNameSafe(GetOwner()), *Update.SourceId.ToString(), Update.Modifiers.Num(), ChangedStats.Num());
	}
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
