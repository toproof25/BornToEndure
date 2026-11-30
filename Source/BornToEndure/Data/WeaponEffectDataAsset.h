/**
 * @file WeaponEffectDataAsset.h
 * @brief 무기 효과의 하위 타격 목록과 피해 보정·상태이상 페이로드를 정의합니다.
 */
#pragma once

#include "Data/WeaponEffectTypes.h"
#include "Engine/DataAsset.h"
#include "WeaponEffectDataAsset.generated.h"

class FDataValidationContext;
class UCombatStatusEffectDataAsset;

UCLASS(Abstract, BlueprintType)
class BORNTOENDURE_API UWeaponEffectDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 이 효과가 생성한 공격 스펙에 넣는 적중 효과 목록입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	TArray<FWeaponEffectBinding> OnHitEffects;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const;
	virtual bool CanCreateHit() const;
	virtual void AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;

	/** 로드 완료된 효과 그래프의 설정을 검증합니다. 이 함수는 애셋을 로드하지 않습니다. */
	static bool ValidateLoadedBindings(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
		TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& OutErrors);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

	/** 무기 또는 효과의 바인딩과 도달 가능한 효과 정의를 Editor에서 검증합니다. */
	static EDataValidationResult ValidateBindings(
		const UObject& Owner,
		TConstArrayView<FWeaponEffectBinding> OnHitEffects,
		TConstArrayView<FWeaponEffectBinding> EventEffects,
		FDataValidationContext& Context);
#endif
};

UCLASS(BlueprintType)
class BORNTOENDURE_API UWeaponDamageModifierEffectDataAsset : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	/** 수신자의 저항 적용 전 피해에 곱하는 양수 배율입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float DamageMultiplier = 1.f;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
};

UCLASS(BlueprintType)
class BORNTOENDURE_API UStatusWeaponEffectDataAsset : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	TSoftObjectPtr<UCombatStatusEffectDataAsset> StatusDefinition;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
	virtual void AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const override;
};
