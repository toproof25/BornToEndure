/**
 * @file ItemPoolSubsystem.cpp
 * @brief Pet과 아이템 조회 및 회차 내 중복 없는 무기 추첨을 처리합니다.
 */


#include "Subsystem/ItemPoolSubsystem.h"
#include "Engine/DataTable.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"

DEFINE_LOG_CATEGORY(LogItemPoolSubsystem);

void UItemPoolSubsystem::InitializeItemPoolSubsystem(UDataTable* ItemDataTable, int32 DataType)
{
	switch(DataType)
	{
		case 0:
		{
			// 스탯 아이템 직접 조회용 테이블 유지 및 일반 추첨 후보 필터링
			StatDataTable = nullptr;
			StatItemDataList.Reset();
			if (!IsValid(ItemDataTable) || !ItemDataTable->GetRowStruct()
				|| !ItemDataTable->GetRowStruct()->IsChildOf(FStatItemDataRow::StaticStruct()))
			{
				UE_LOG(LogItemPoolSubsystem, Error, TEXT("[UItemPoolSubsystem] Stat 데이터 테이블 또는 행 타입이 올바르지 않습니다."));
				return;
			}

			StatDataTable = ItemDataTable;
			TArray<FStatItemDataRow*> StatRows;
			ItemDataTable->GetAllRows<FStatItemDataRow>(TEXT("InitializeItemPoolSubsystem"), StatRows);
			for (FStatItemDataRow* Row : StatRows)
			{
				if (Row && !Row->bDebugOnly && !Row->ItemID.IsNone())
				{
					StatItemDataList.Add(Row);
				}
			}
			break;
		}
		case 1:
		{
			// 직접 조회용 테이블은 유지하고 일반 추첨 후보만 제한
			WeaponDataTable = nullptr;
			WeaponItemDataList.Reset();
			if (!IsValid(ItemDataTable) || !ItemDataTable->GetRowStruct()
				|| !ItemDataTable->GetRowStruct()->IsChildOf(FWeaponItemDataRow::StaticStruct()))
			{
				UE_LOG(LogItemPoolSubsystem, Error, TEXT("[UItemPoolSubsystem] Weapon 데이터 테이블 또는 행 타입이 올바르지 않습니다."));
				return;
			}

			WeaponDataTable = ItemDataTable;
			TArray<FWeaponItemDataRow*> WeaponRows;
			ItemDataTable->GetAllRows<FWeaponItemDataRow>(TEXT("InitializeItemPoolSubsystem"), WeaponRows);
			for (FWeaponItemDataRow* Row : WeaponRows)
			{
				if (Row && !Row->bDebugOnly && !Row->ItemID.IsNone())
				{
					WeaponItemDataList.Add(Row);
				}
			}
			break;
		}
		default:
			UE_LOG(LogItemPoolSubsystem, Error, TEXT("[UItemPoolSubsystem] InitializeItemPoolSubsystem: 잘못된 DataType 값 (%d) 전달됨"), DataType);
			break;
	}
}

void UItemPoolSubsystem::InitializePetDataTable(UDataTable* InPetDataTable)
{
	PetDataList.Reset();
	PetDataTable = nullptr;
	if (!IsValid(InPetDataTable) || !InPetDataTable->GetRowStruct()
		|| !InPetDataTable->GetRowStruct()->IsChildOf(FPetDataRow::StaticStruct()))
	{
		UE_LOG(LogItemPoolSubsystem, Error, TEXT("[UItemPoolSubsystem] Pet 데이터 테이블 또는 행 타입이 올바르지 않습니다."));
		return;
	}

	PetDataTable = InPetDataTable;
	PetDataTable->GetAllRows<FPetDataRow>(TEXT("InitializePetDataTable"), PetDataList);
}

TArray<FName> UItemPoolSubsystem::GetPetRowNames() const
{
	TArray<FName> RowNames;
	if (IsValid(PetDataTable))
	{
		RowNames = PetDataTable->GetRowNames();
		RowNames.Sort(FNameLexicalLess());
	}

	return RowNames;
}

namespace
{
TArray<FItemDataHandle> DrawUniqueHandles(TArray<FItemDataHandle> Candidates, int32 Count)
{
	TArray<FItemDataHandle> Result;
	const int32 ActualCount = FMath::Min(FMath::Max(0, Count), Candidates.Num());
	Result.Reserve(ActualCount);
	for (int32 Index = 0; Index < ActualCount; ++Index)
	{
		const int32 RandomIndex = FMath::RandRange(0, Candidates.Num() - 1);
		Result.Add(Candidates[RandomIndex]);
		Candidates.RemoveAtSwap(RandomIndex);
	}
	return Result;
}
}

TArray<FItemDataHandle> UItemPoolSubsystem::GetRandomItemData(int32 Count)
{
	// 유효한 비디버그 스탯·무기 후보 통합 수집
	TArray<FItemDataHandle> Candidates;
	Candidates.Reserve(StatItemDataList.Num() + WeaponItemDataList.Num());

	for (const FItemDataRow* Row : StatItemDataList)
	{
		if (Row && !Row->ItemID.IsNone())
		{
			Candidates.Add({EItemType::Stat, Row->ItemID});
		}
	}
	for (const FItemDataRow* Row : WeaponItemDataList)
	{
		if (Row && !Row->ItemID.IsNone())
		{
			Candidates.Add({EItemType::Weapon, Row->ItemID});
		}
	}

	return DrawUniqueHandles(MoveTemp(Candidates), Count);
}

TArray<FItemDataHandle> UItemPoolSubsystem::GetRandomStoreItemData(int32 Count)
{
	// 상점 판매 가능한(가격 0 이상) 스탯·무기 후보 수집
	TArray<FItemDataHandle> Candidates;
	Candidates.Reserve(StatItemDataList.Num() + WeaponItemDataList.Num());

	for (const FItemDataRow* Row : StatItemDataList)
	{
		if (Row && !Row->ItemID.IsNone() && Row->ItemCost >= 0)
		{
			Candidates.Add({EItemType::Stat, Row->ItemID});
		}
	}
	for (const FItemDataRow* Row : WeaponItemDataList)
	{
		if (Row && !Row->ItemID.IsNone() && Row->ItemCost >= 0)
		{
			Candidates.Add({EItemType::Weapon, Row->ItemID});
		}
	}

	return DrawUniqueHandles(MoveTemp(Candidates), Count);
}

TArray<FItemDataHandle> UItemPoolSubsystem::GetRandomWeaponItemData(int32 Count)
{
	TArray<FItemDataHandle> Candidates;
	Candidates.Reserve(WeaponItemDataList.Num());

	for (const FItemDataRow* Row : WeaponItemDataList)
	{
		if (Row && !Row->ItemID.IsNone())
		{
			Candidates.Add({EItemType::Weapon, Row->ItemID});
		}
	}

	return DrawUniqueHandles(MoveTemp(Candidates), Count);
}

const FPetDataRow* UItemPoolSubsystem::GetPetDataRowByID(const FName& PetID)
{
	if (!IsValid(PetDataTable) || PetID.IsNone())
	{
		return nullptr;
	}

	return PetDataTable->FindRow<FPetDataRow>(PetID, TEXT("GetPetDataRowByID"), false);
}

const FItemDataRow* UItemPoolSubsystem::GetItemDataRowByID(const EItemType ItemType, const FName& ItemID)
{
	switch (ItemType)
	{
	case EItemType::Stat:
		return GetStatItemDataRowByID(ItemID);
	case EItemType::Weapon:
		return GetWeaponItemDataRowByID(ItemID);
	default:
		return nullptr;
	}
}



const FStatItemDataRow* UItemPoolSubsystem::GetStatItemDataRowByID(const FName& ItemID)
{
	if (ItemID.IsNone() || !IsValid(StatDataTable) || !StatDataTable->GetRowStruct()
		|| !StatDataTable->GetRowStruct()->IsChildOf(FStatItemDataRow::StaticStruct()))
	{
		return nullptr;
	}
	return StatDataTable->FindRow<FStatItemDataRow>(ItemID, TEXT("GetStatItemDataRowByID"), false);
}

const FWeaponItemDataRow* UItemPoolSubsystem::GetWeaponItemDataRowByID(const FName& ItemID)
{
	if (ItemID.IsNone() || !IsValid(WeaponDataTable) || !WeaponDataTable->GetRowStruct()
		|| !WeaponDataTable->GetRowStruct()->IsChildOf(FWeaponItemDataRow::StaticStruct()))
	{
		return nullptr;
	}
	return WeaponDataTable->FindRow<FWeaponItemDataRow>(ItemID, TEXT("GetWeaponItemDataRowByID"), false);
}
