/**
 * @file WeaponEquipTestFixture.h
 * @brief 운영 무기 설정을 복제해 동기 장착 테스트의 리소스 입력을 격리합니다.
 */
#pragma once

#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Engine/DataTable.h"
#include "UObject/StrongObjectPtr.h"

/**
 * 적중·이벤트 효과가 없는 무기 사본을 테스트용 테이블에 연결합니다.
 * @param WeaponTable 테스트가 소유하는 무기 테이블 사본입니다.
 * @param RowName 복제할 무기 행입니다.
 * @return 테스트가 보유할 무기 사본입니다. 행이나 정의를 읽지 못하면 비어 있습니다.
 */
inline TStrongObjectPtr<UPetFireWeaponItemDataAsset> InstallEffectlessWeaponFixture(UDataTable& WeaponTable, FName RowName)
{
	FWeaponItemDataRow* Row = WeaponTable.FindRow<FWeaponItemDataRow>(
		RowName, TEXT("InstallEffectlessWeaponFixture"), false);
	UPetFireWeaponItemDataAsset* Source = Row
		? Cast<UPetFireWeaponItemDataAsset>(Row->WeaponItemDataAsset.LoadSynchronous()) : nullptr;
	if (!Source)
	{
		return {};
	}

	// 동기 장착을 위해 테스트 사본의 효과 참조 제거
	TStrongObjectPtr<UPetFireWeaponItemDataAsset> Weapon(
		DuplicateObject<UPetFireWeaponItemDataAsset>(Source, &WeaponTable));
	if (!Weapon)
	{
		return {};
	}

	Weapon->OnHitEffects.Reset();
	Weapon->EventEffects.Reset();
	Row->WeaponItemDataAsset = Weapon.Get();
	return Weapon;
}
