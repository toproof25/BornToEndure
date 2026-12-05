/**
* @file WeaponItemDataRow.h
* @date 2026-08-26
* @brief 무기의 공용 아이템 정보, 공격 정의 참조와 디버그 전용 구분을 제공하는 데이터 테이블 행입니다.
*/
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Data/DataTableRow/ItemDataRow.h"

#include "WeaponItemDataRow.generated.h"

class UPetWeaponItemDataAsset;

UENUM(BlueprintType)
enum class EWeaponType : uint8
{
	None UMETA(DisplayName = "None"),
	Fire UMETA(DisplayName = "Fire"),
	Melee UMETA(DisplayName = "Melee"),
	Beam UMETA(DisplayName = "Beam"),
};


USTRUCT(BlueprintType)
struct FWeaponItemDataRow : public FItemDataRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data", meta = (AllowedClasses = "/Script/BornToEndure.PetWeaponItemDataAsset"))
	TSoftObjectPtr<UPetWeaponItemDataAsset> WeaponItemDataAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	EWeaponType WeaponType;

	/** 테스트용 직접 지급에서 사용할 수 있지만 상점과 레벨업 무기 추첨에는 포함하지 않습니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	bool bDebugOnly = false;
};
