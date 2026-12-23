/**
* @file EnemyDataRow.h
* @date 2026-05-16
* @author toproof (kmnlmn123@gmail.com)
* @brief 적 데이터 테이블 행 구조체 정의하는 파일로 DataTable의 데이터들을 정의하기 위해 작성
*/


#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "UObject/PrimaryAssetId.h"
#include "GameplayTagContainer.h"

#include "EnemyDataRow.generated.h"


USTRUCT()
struct FEnemyElementResistanceEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Enemy Element Resistance")
	FGameplayTag ElementTag;

	UPROPERTY(EditAnywhere, Category = "Enemy Element Resistance")
	float ResistanceValue = 0.f;
};


USTRUCT(BlueprintType)
struct BORNTOENDURE_API FEnemyDataRow : public FTableRowBase
{
	GENERATED_BODY()


public:

	// 적에 대한 고유 ID, Name, 설명, 체력, 공격력, 방어력, 이동 속도, 아이콘, DataAsset(사운드, 나이아가라, 매쉬 등)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	FName EnemyID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	FText EnemyName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	FText Description;

	//UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	//int32 SpawnLevel;

	/**
	 * @brief 적이 사용하는 Mesh, Sound, Niagara 등의 데이터를 담고 있는 DataAsset에 대한 SoftObjectPtr
	 * - DataTable은 로드할 때 TObjectPtr을 사용하면 모두 로드한 상태가 됨 (성능 저하 및 메모리 낭비)
	 * - TSoftObjectPtr을 사용하면 실제로 필요한 시점에 로드할 수 있다
	 */
	//UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	//TSoftObjectPtr<UDataAsset> EnemyDataAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	FPrimaryAssetId EnemyPrimaryDataAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	float Health = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	float AttackPower = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	float DefensePower = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	float MovementSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	float RewardExp = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy Data")
	int32 RewardGold = 0;

	UPROPERTY(EditAnywhere, Category = "Enemy Data")
	TArray<FEnemyElementResistanceEntry> ElementResistances;

	/** 접촉 공격 간격(초)과 캡슐 표면 기준 추가 사거리(cm). */
	UPROPERTY(EditAnywhere, Category = "Enemy Data|Contact")
	float ContactInterval = 3.f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Contact")
	float ContactReach = 12.f;

	/** 비워 둔 레거시 행은 Normal로 해석합니다. */
	UPROPERTY(EditAnywhere, Category = "Enemy Data|Contact", meta = (Categories = "Combat.Element"))
	FGameplayTag ContactElement;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Enhancement")
	float SwiftChance = 0.f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Enhancement")
	float SwiftSpeedMultiplier = 1.25f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Enhancement")
	float SwiftCooldownMultiplier = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Enhancement")
	float SwiftGoldMultiplier = 2.f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Reward")
	float BonusGoldChance = 0.f;

	UPROPERTY(EditAnywhere, Category = "Enemy Data|Reward")
	int32 BonusGoldAmount = 0;

	/** 웨이브에서 참조할 행과 게임플레이 입력을 검증합니다. */
	bool ValidateForWave(FName RowName, FString& OutError) const;
};

