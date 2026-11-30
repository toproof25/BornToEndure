/**
 * @file PetWeaponItemDataAsset.h
 * @brief Pet 무기의 클래스와 외형 및 공격 속성을 설정하는 공통 데이터입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/PetItemDataAsset.h"
#include "Data/WeaponEffectTypes.h"
#include "UObject/PrimaryAssetId.h"

#include "PetWeaponItemDataAsset.generated.h"

class ABaseWeapon;
class UStaticMesh;
class UCombatStatusEffectDataAsset;

USTRUCT(BlueprintType)
struct FWeaponStatusApplication
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UCombatStatusEffectDataAsset> Effect = nullptr;

	UPROPERTY(EditDefaultsOnly, meta = (ClampMin = "0", ClampMax = "1"))
	float Chance = 1.f;
};

USTRUCT(BlueprintType)
struct BORNTOENDURE_API FWeaponPrimaryAssetIds
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "WeaponItem|Sound", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId SpawnSoundId;
	UPROPERTY(EditDefaultsOnly, Category = "WeaponItem|Niagara", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId SpawnNiagaraId;
	UPROPERTY(EditDefaultsOnly, Category = "WeaponItem|Sound", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId AttackSoundId;
	UPROPERTY(EditDefaultsOnly, Category = "WeaponItem|Niagara", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId AttackNiagaraId;
};

/**
 * @brief 실제로 인스턴스가 되며 공격을 변환하는 아이템 DataAsset
 */
UCLASS(BlueprintType)
class BORNTOENDURE_API UPetWeaponItemDataAsset : public UPetItemDataAsset
{
	GENERATED_BODY()

public:
	/** 빈 값은 Normal이며 시너지 태그와 독립적인 무기의 단일 공격 속성입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data", meta = (Categories = "Combat.Element"))
	FGameplayTag AttackElement;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data")
	TArray<FWeaponStatusApplication> OnDamageStatusEffects;

	/** 피해 전후에 평가할 효과 바인딩입니다. 기존 상태이상 목록과 함께 저장됩니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data|Effects")
	TArray<FWeaponEffectBinding> OnHitEffects;

	/** 장착, 공격 확정, 시너지 변경 시점의 바인딩입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data|Effects")
	TArray<FWeaponEffectBinding> EventEffects;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	TSubclassOf<ABaseWeapon> WeaponClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	TSoftObjectPtr<UStaticMesh> WeaponStaticMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	FWeaponPrimaryAssetIds WeaponPrimaryAssetIds;


#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	virtual void ApplyToComponent(UPetItemComponent* ItemComp) const override;
	virtual void RemoveFromComponent(UPetItemComponent* ItemComp, const FGuid& InstanceId) const override;
};
