/**
 * @file LegacyFireWeaponFixture.h
 * @brief 운영 무기 설정을 복제해 동기 장착 테스트에서 사용하는 구형 상태이상 입력을 구성합니다.
 */
#pragma once

#include "Algo/Find.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "UObject/StrongObjectPtr.h"

/**
 * 격리 무기 테이블에 이전 전 상태이상 설정을 가진 메모리 사본을 연결합니다.
 * @param WeaponTable 테스트가 소유하는 무기 테이블 사본입니다.
 * @param RowName Fire, Water, Ice 중 구형 입력을 구성할 무기 행입니다.
 * @return 호출자가 테스트 종료까지 보유할 무기 사본입니다. 입력을 준비하지 못하면 비어 있습니다.
 */
inline TStrongObjectPtr<UPetFireWeaponItemDataAsset> InstallLegacyWeaponFixture(UDataTable& WeaponTable, FName RowName)
{
	struct FLegacyWeaponDefinition
	{
		FName RowName;
		const TCHAR* StatusPath;
		float Chance;
	};
	static const FLegacyWeaponDefinition Definitions[] = {
		{TEXT("Weapon_Fire_01"), TEXT("/Game/Data/Status/DA_Status_Burning.DA_Status_Burning"), 0.25f},
		{TEXT("Weapon_Water_01"), TEXT("/Game/Data/Status/DA_Status_Wet.DA_Status_Wet"), 0.5f},
		{TEXT("Weapon_Ice_01"), TEXT("/Game/Data/Status/DA_Status_Frostbite.DA_Status_Frostbite"), 0.25f},
	};

	// 이전 전 상태이상 기준과 운영 무기 정의 조회
	const FLegacyWeaponDefinition* Definition = Algo::FindBy(Definitions, RowName, &FLegacyWeaponDefinition::RowName);
	if (!Definition)
	{
		return {};
	}

	FWeaponItemDataRow* Row = WeaponTable.FindRow<FWeaponItemDataRow>(
		RowName, TEXT("InstallLegacyWeaponFixture"), false);
	UPetFireWeaponItemDataAsset* Source = Row
		? Cast<UPetFireWeaponItemDataAsset>(Row->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
	UCombatStatusEffectDataAsset* Status = LoadObject<UCombatStatusEffectDataAsset>(nullptr, Definition->StatusPath);
	if (!Source || !Status)
	{
		return {};
	}

	// 운영 무기 사본에 구형 상태이상만 설정
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Weapon(
		DuplicateObject<UPetFireWeaponItemDataAsset>(Source, &WeaponTable));
	if (!Weapon)
	{
		return {};
	}

	Weapon->OnHitEffects.Reset();
	Weapon->EventEffects.Reset();
	Weapon->OnDamageStatusEffects = {{Status, Definition->Chance}};
	Row->WeaponItemDataAsset = Weapon.Get();
	return Weapon;
}

inline TStrongObjectPtr<UPetFireWeaponItemDataAsset> InstallLegacyFireWeaponFixture(UDataTable& WeaponTable)
{
	return InstallLegacyWeaponFixture(WeaponTable, TEXT("Weapon_Fire_01"));
}
