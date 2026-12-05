/**
 * @file PetWeaponActiveSkillEffectDataAsset.cpp
 * @brief 장착 보너스와 스킬 교체 조건의 이벤트 및 에셋 검증을 담당합니다.
 */
#include "Data/PetWeaponActiveSkillEffectDataAsset.h"

#include "Data/PetActiveSkillDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

bool UPetWeaponActiveSkillEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnEquip || Trigger == EWeaponEffectTrigger::OnUnequip
		|| Trigger == EWeaponEffectTrigger::OnSynergyChanged;
}

void UPetWeaponActiveSkillEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	Super::AppendRequiredAssetPaths(OutPaths);
	if (!ActiveSkillOverride.IsNull())
	{
		OutPaths.AddUnique(ActiveSkillOverride.ToSoftObjectPath());
	}
}

#if WITH_EDITOR
EDataValidationResult UPetWeaponActiveSkillEffectDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	if (Super::IsDataValid(Context) == EDataValidationResult::Invalid)
	{
		return EDataValidationResult::Invalid;
	}

	if (!FMath::IsFinite(FireDamageBonus) || !RequiredTag.IsValid() || RequiredCount <= 0
		|| !RequiredSpecialty.IsValid() || !ActiveSkillOverride.LoadSynchronous())
	{
		Context.AddError(FText::FromString(TEXT("화염 보너스 또는 액티브 스킬 교체 설정이 유효하지 않습니다.")));
		return EDataValidationResult::Invalid;
	}
	return EDataValidationResult::Valid;
}
#endif
