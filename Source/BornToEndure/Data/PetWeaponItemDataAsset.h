/**
 * @file PetWeaponItemDataAsset.h
 * @brief Pet 무기의 클래스와 외형 및 공격 속성을 설정하는 공통 데이터입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/PetItemDataAsset.h"
#include "Data/PresentationCueTypes.h"
#include "Data/WeaponEffectTypes.h"
#include "UObject/PrimaryAssetId.h"

#include "PetWeaponItemDataAsset.generated.h"

class ABaseWeapon;
class UStaticMesh;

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

	/** 적중 처리 중 지정된 트리거에서 평가할 효과 바인딩입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data|Effects")
	TArray<FWeaponEffectBinding> OnHitEffects;

	/** 장착, 공격 확정, 시너지 변경 시점의 바인딩입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WeaponItem Data|Effects")
	TArray<FWeaponEffectBinding> EventEffects;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	TSubclassOf<ABaseWeapon> WeaponClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data")
	TSoftObjectPtr<UStaticMesh> WeaponStaticMesh;

	/** 공격 시 무기 위치에 재생할 통합 선택 연출 큐입니다. 비어 있는 채널만 WeaponPrimaryAssetIds로 폴백합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data|Presentation")
	FPresentationCue AttackCue;

	/** @deprecated AttackCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "WeaponItem Data|Legacy")
	FWeaponPrimaryAssetIds WeaponPrimaryAssetIds;


#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

	virtual void ApplyToComponent(UPetItemComponent* ItemComp) const override;
	virtual void RemoveFromComponent(UPetItemComponent* ItemComp, const FGuid& InstanceId) const override;
};
