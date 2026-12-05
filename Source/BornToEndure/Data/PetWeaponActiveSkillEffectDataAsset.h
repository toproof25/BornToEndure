/**
 * @file PetWeaponActiveSkillEffectDataAsset.h
 * @brief 펫 무기의 장착 화염 보너스와 조건부 액티브 스킬 교체를 정의합니다.
 */
#pragma once

#include "Data/WeaponEffectDataAsset.h"
#include "GameplayTagContainer.h"
#include "PetWeaponActiveSkillEffectDataAsset.generated.h"

class UPetActiveSkillDataAsset;

UCLASS(BlueprintType)
class UPetWeaponActiveSkillEffectDataAsset : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	float FireDamageBonus = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	FGameplayTag RequiredTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	int32 RequiredCount = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	FGameplayTag RequiredSpecialty;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	TSoftObjectPtr<UPetActiveSkillDataAsset> ActiveSkillOverride;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Skill")
	int32 ActiveSkillPriority = 0;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
	virtual void AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const override;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
