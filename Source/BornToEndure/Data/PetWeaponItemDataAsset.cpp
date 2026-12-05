/**
 * @file PetWeaponItemDataAsset.cpp
 * @brief Pet 무기 데이터를 아이템 인터페이스에 연결하고 효과 바인딩을 검증합니다.
 */
#include "Data/PetWeaponItemDataAsset.h"

#include "Component/PetItemComponent.h"
#include "Data/WeaponEffectDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult UPetWeaponItemDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Parent = Super::IsDataValid(Context);
	const EDataValidationResult Effects = UWeaponEffectDataAsset::ValidateBindings(*this, OnHitEffects, EventEffects, Context);
	return CombineDataValidationResults(Parent, Effects);
}
#endif


void UPetWeaponItemDataAsset::ApplyToComponent(UPetItemComponent* ItemComp) const
{
	//ItemComp->AddWeaponModifier(WeaponModifier, ItemComp->GetLastAddedInstanceId());
}

void UPetWeaponItemDataAsset::RemoveFromComponent(UPetItemComponent* ItemComp, const FGuid& InstanceId) const
{
	//ItemComp->RemoveWeaponModifier(InstanceId);
}
