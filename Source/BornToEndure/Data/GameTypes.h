/**
 * @file GameTypes.h
 * @brief 게임에서 사용되는 다양한 데이터 타입과 구조체를 정의하는 헤더
 * 
 * - 이 파일은 게임에서 사용되는 다양한 데이터 타입과 구조체를 정의
 * - 경험치, 골드, Pet 관련 데이터 구조체 포함
 * - Level Up 보상과 관련된 데이터 번들 정의 (PlayerController에서 LevelUp 시 Pet 목록과 Item 목록을 하나의 구조체로 담아 전달)
 */

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Delegates/Delegate.h"
#include "Data/CombatDamageEvent.h"
#include "Data/CombatStatisticsTypes.h"
#include "Data/DataTableRow/ItemDataRow.h"

#include "GameTypes.generated.h"

class APetCompanionCharacter;
class UObject;
class UStaticMesh;

typedef TMap<FName, float> FPetDamageMap;

USTRUCT(BlueprintType)
struct BORNTOENDURE_API FEnemyRewardPayload
{
	GENERATED_BODY()

	/** 준비 수명의 지급 키입니다. 레거시 수신자는 빈 키를 사용합니다. */
	FGuid RunId;
	uint64 SpawnSequence = 0;
	FVector DeathLocation = FVector::ZeroVector;
	int32 BonusGold = 0;
	TWeakObjectPtr<UStaticMesh> BonusGoldMesh;
	float ExpReward = 0.f;
	int32 GoldReward = 0;

	// Pet 정보 취합할 때 사용
	FName KillerPetId = NAME_None;
	FGuid KillerPetInstanceId;
	FText KillerPetDisplayName;
	FPetDamageMap PetDamageMap;
	TMap<FGuid, FPetInstanceCombatStats> PetInstanceContributions;
	float TotalDamageReceiced = 0.f;

	//FGameplayTagContainer KillTags;

	void Reset()
	{
		RunId.Invalidate();
		SpawnSequence = 0;
		DeathLocation = FVector::ZeroVector;
		BonusGold = 0;
		BonusGoldMesh.Reset();
		ExpReward = 0.f;
		GoldReward = 0;
		KillerPetId = NAME_None;
		KillerPetInstanceId.Invalidate();
		KillerPetDisplayName = FText::GetEmpty();
		PetDamageMap.Empty();
		PetInstanceContributions.Empty();
		TotalDamageReceiced = 0.f;
	}

	void RegisterDamage(FName DamageCauser, float DamageAmount)
	{
		if (DamageCauser != NAME_None)
		{
			PetDamageMap.FindOrAdd(DamageCauser) += DamageAmount;
			TotalDamageReceiced += DamageAmount;
		}
	}

	/** 개별 Pet 인스턴스(GUID)와 구체적 피해 출처(무기/스킬/무기 효과/상태이상)별로 기여 피해를 누적합니다. */
	void RegisterInstanceDamage(const FCombatDamageContext& Context, float DamageAmount)
	{
		if (!Context.SourcePetInstanceId.IsValid() || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f)
		{
			return;
		}

		FPetInstanceCombatStats& Stats = PetInstanceContributions.FindOrAdd(Context.SourcePetInstanceId);
		Stats.PetInstanceId = Context.SourcePetInstanceId;
		if (Stats.PetRowName.IsNone() && !Context.SourcePetRowName.IsNone())
		{
			Stats.PetRowName = Context.SourcePetRowName;
		}
		if (Stats.PetDisplayName.IsEmpty())
		{
			Stats.PetDisplayName = !Context.SourcePetDisplayName.IsEmpty()
				? Context.SourcePetDisplayName
				: FText::FromName(Context.SourcePetRowName);
		}

		ECombatDamageSourceCategory ResolvedCategory = Context.DamageSourceCategory;
		FName ResolvedId = Context.DamageSourceId;
		if (ResolvedCategory == ECombatDamageSourceCategory::Unknown)
		{
			if (Context.Origin == ECombatAttackOrigin::DamageOverTime)
			{
				ResolvedCategory = ECombatDamageSourceCategory::StatusEffect;
			}
			else if (Context.Origin == ECombatAttackOrigin::EffectChild || Context.Origin == ECombatAttackOrigin::AreaTick)
			{
				ResolvedCategory = ECombatDamageSourceCategory::WeaponEffect;
			}
			else if (Context.Origin == ECombatAttackOrigin::BasicAttack)
			{
				ResolvedCategory = ECombatDamageSourceCategory::Weapon;
			}
		}

		Stats.AddDamage(ResolvedCategory, ResolvedId, Context.DamageSourceDisplayName, DamageAmount, 1);
	}
};

// 적 사망 시 Player에게 Payload를 전달하는 Delegate
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEnemyKilled, const FEnemyRewardPayload&, EnemyRewardPayload);

USTRUCT()
struct FLevelUpDataBundle
{
	GENERATED_BODY()

public:

	// 각 PetCharacter를 참조하는 TArray를 만들고, 해당 Gettter에서 이름 등을 가져오기?
	UPROPERTY()
	TArray<TObjectPtr<APetCompanionCharacter>> PetList;

	// Item에 대한 정보들 
	UPROPERTY()
	TArray<FItemDataHandle> RandomItemHandles;
};
