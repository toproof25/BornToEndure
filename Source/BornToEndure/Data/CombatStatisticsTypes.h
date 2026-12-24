/**
 * @file CombatStatisticsTypes.h
 * @brief Pet 인스턴스(GUID)별 누적 피해, 처치 수 및 출처별 세부 피해 통계 구조체를 정의합니다.
 */

#pragma once

#include "CoreMinimal.h"

#include "CombatStatisticsTypes.generated.h"

/** Pet 전투 통계에서 피해 출처를 구분하는 상위 분류입니다. */
UENUM(BlueprintType)
enum class ECombatDamageSourceCategory : uint8
{
	Unknown UMETA(DisplayName = "Unknown"),
	Weapon UMETA(DisplayName = "Weapon"),
	ActiveSkill UMETA(DisplayName = "ActiveSkill"),
	WeaponEffect UMETA(DisplayName = "WeaponEffect"),
	StatusEffect UMETA(DisplayName = "StatusEffect")
};

/** 특정 피해 출처를 고유하게 식별하는 (분류, 식별자) 복합 키입니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FCombatDamageSourceKey
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	ECombatDamageSourceCategory Category = ECombatDamageSourceCategory::Unknown;

	UPROPERTY(BlueprintReadOnly)
	FName SourceId = NAME_None;

	bool operator==(const FCombatDamageSourceKey& Other) const
	{
		return Category == Other.Category && SourceId == Other.SourceId;
	}
};

FORCEINLINE uint32 GetTypeHash(const FCombatDamageSourceKey& Key)
{
	return HashCombineFast(GetTypeHash(static_cast<uint8>(Key.Category)), GetTypeHash(Key.SourceId));
}

/** 단일 피해 출처(특정 무기·스킬·무기 효과·상태이상)의 누적 피해와 적중 횟수입니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FCombatDamageSourceStat
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	ECombatDamageSourceCategory Category = ECombatDamageSourceCategory::Unknown;

	UPROPERTY(BlueprintReadOnly)
	FName SourceId = NAME_None;

	UPROPERTY(BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(BlueprintReadOnly)
	float TotalDamage = 0.f;

	UPROPERTY(BlueprintReadOnly)
	int32 HitCount = 0;
};

/** 개별 Pet 인스턴스(GUID 기준)의 총 피해, 처치 수, 출처별 세부 피해 집계입니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FPetInstanceCombatStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FGuid PetInstanceId;

	UPROPERTY(BlueprintReadOnly)
	FName PetRowName = NAME_None;

	UPROPERTY(BlueprintReadOnly)
	FText PetDisplayName;

	/** 동일 종(PetRowName)의 여러 인스턴스를 구분하기 위한 1-based 순번입니다. */
	UPROPERTY(BlueprintReadOnly)
	int32 InstanceOrdinal = 0;

	UPROPERTY(BlueprintReadOnly)
	float TotalDamage = 0.f;

	UPROPERTY(BlueprintReadOnly)
	int32 KillCount = 0;

	/** (분류, 출처 ID)별 누적 피해 맵입니다. */
	TMap<FCombatDamageSourceKey, FCombatDamageSourceStat> DamageBySource;

	void AddDamage(
		ECombatDamageSourceCategory Category,
		FName SourceId,
		const FText& SourceDisplayName,
		float Amount,
		int32 Hits = 1);

	void MergeFrom(const FPetInstanceCombatStats& Other);

	/** 피해량 내림차순(동률 시 분류·ID 오름차순)으로 정렬된 세부 내역을 반환합니다. */
	TArray<FCombatDamageSourceStat> GetSortedDamageBreakdown() const;

	float GetDamageForSource(ECombatDamageSourceCategory Category, FName SourceId) const;
	float GetCategoryTotalDamage(ECombatDamageSourceCategory Category) const;

	static FText GetCategoryDisplayLabel(ECombatDamageSourceCategory Category);
	static FText FormatWeaponEffectDisplayName(FName AssetName);
};
