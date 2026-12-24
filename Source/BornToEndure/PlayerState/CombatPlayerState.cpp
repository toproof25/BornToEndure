
/**
 * @file CombatPlayerState.cpp
 * @brief Pet 인스턴스(GUID)별 피해·처치·출처별 통계 집계와 초기화를 구현합니다.
 */

#include "PlayerState/CombatPlayerState.h"

#include "Component/PlayerExperienceComponent.h"
#include "Data/GameTypes.h"

DEFINE_LOG_CATEGORY(LogCombatPlayerState);

ACombatPlayerState::ACombatPlayerState()
{
	PlayerExperienceComponent = CreateDefaultSubobject<UPlayerExperienceComponent>(TEXT("PlayerExperienceComponent"));
}

void ACombatPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ResetCombatStats();
	Super::EndPlay(EndPlayReason);
}

void ACombatPlayerState::UpdateDamageStats(FName KillerPetName, const FPetDamageMap& PetDamageMap, float TotalDamageReceiced)
{
	for (const TPair<FName, float>& Pet : PetDamageMap)
	{
		if (FMath::IsFinite(Pet.Value) && Pet.Value > 0.f)
		{
			PetDamageStats.FindOrAdd(Pet.Key) += Pet.Value;
		}
	}
}

void ACombatPlayerState::RecordEnemyRewardStats(const FEnemyRewardPayload& Payload)
{
	// 기존 행별 피해 통계 호환 유지
	UpdateDamageStats(Payload.KillerPetId, Payload.PetDamageMap, Payload.TotalDamageReceiced);

	auto EnsureInstanceEntry = [this](const FGuid& InstanceId, FName RowName, const FText& DisplayName) -> FPetInstanceCombatStats&
	{
		FPetInstanceCombatStats* Existing = PetInstanceCombatStats.Find(InstanceId);
		if (Existing)
		{
			if (Existing->PetRowName.IsNone() && !RowName.IsNone())
			{
				Existing->PetRowName = RowName;
			}
			if (Existing->PetDisplayName.IsEmpty() && !DisplayName.IsEmpty())
			{
				Existing->PetDisplayName = DisplayName;
			}
			return *Existing;
		}

		FPetInstanceCombatStats& Created = PetInstanceCombatStats.Add(InstanceId);
		Created.PetInstanceId = InstanceId;
		Created.PetRowName = RowName;
		Created.PetDisplayName = !DisplayName.IsEmpty() ? DisplayName : FText::FromName(RowName);
		const FName CounterKey = RowName.IsNone() ? FName(TEXT("UnknownPet")) : RowName;
		Created.InstanceOrdinal = ++PetRowOrdinalCounters.FindOrAdd(CounterKey);
		return Created;
	};

	// Pet 인스턴스별 세부 피해 내역 병합
	for (const TPair<FGuid, FPetInstanceCombatStats>& Pair : Payload.PetInstanceContributions)
	{
		if (!Pair.Key.IsValid())
		{
			continue;
		}
		FPetInstanceCombatStats& Dest = EnsureInstanceEntry(Pair.Key, Pair.Value.PetRowName, Pair.Value.PetDisplayName);
		Dest.MergeFrom(Pair.Value);
	}

	// 처치 결정타 Pet 인스턴스의 킬 수 1 증가
	if (Payload.KillerPetInstanceId.IsValid())
	{
		FPetInstanceCombatStats& KillerEntry = EnsureInstanceEntry(
			Payload.KillerPetInstanceId,
			Payload.KillerPetId,
			Payload.KillerPetDisplayName);
		++KillerEntry.KillCount;
	}
}

void ACombatPlayerState::ResetCombatStats()
{
	PetDamageStats.Empty();
	PetInstanceCombatStats.Empty();
	PetRowOrdinalCounters.Empty();
}

TArray<FPetInstanceCombatStats> ACombatPlayerState::GetSortedPetInstanceCombatStats() const
{
	TArray<FPetInstanceCombatStats> Result;
	Result.Reserve(PetInstanceCombatStats.Num());
	for (const TPair<FGuid, FPetInstanceCombatStats>& Pair : PetInstanceCombatStats)
	{
		Result.Add(Pair.Value);
	}

	Result.Sort([](const FPetInstanceCombatStats& A, const FPetInstanceCombatStats& B)
	{
		if (!FMath::IsNearlyEqual(A.TotalDamage, B.TotalDamage, 0.01f))
		{
			return A.TotalDamage > B.TotalDamage;
		}
		if (A.KillCount != B.KillCount)
		{
			return A.KillCount > B.KillCount;
		}
		if (A.PetRowName != B.PetRowName)
		{
			return A.PetRowName.LexicalLess(B.PetRowName);
		}
		return A.InstanceOrdinal < B.InstanceOrdinal;
	});
	return Result;
}

float ACombatPlayerState::GetTotalRunDamage() const
{
	float Sum = 0.f;
	for (const TPair<FGuid, FPetInstanceCombatStats>& Pair : PetInstanceCombatStats)
	{
		Sum += Pair.Value.TotalDamage;
	}
	return Sum;
}

int32 ACombatPlayerState::GetTotalRunKills() const
{
	int32 Sum = 0;
	for (const TPair<FGuid, FPetInstanceCombatStats>& Pair : PetInstanceCombatStats)
	{
		Sum += Pair.Value.KillCount;
	}
	return Sum;
}
