/**
 * @file WeaponEffectTypes.h
 * @brief 무기와 효과 정의가 공유하는 발동 조건, 확률 범위와 참조 형식을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPtr.h"
#include "WeaponEffectTypes.generated.h"

class UWeaponEffectDataAsset;

UENUM(BlueprintType)
enum class EWeaponEffectTrigger : uint8
{
	OnEquip,
	OnUnequip,
	OnAttackCommitted,
	BeforeDamage,
	OnHitConfirmed,
	OnDamageApplied,
	OnKill,
	OnSynergyChanged
};

UENUM(BlueprintType)
enum class EWeaponProcScope : uint8
{
	PerHitTarget,
	PerAttack,
	PerWeaponCooldown
};

/** 같은 효과 정의를 사용해도 각 소유자의 BindingId마다 독립적으로 발동을 판정합니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FWeaponEffectBinding
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	FName EffectId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	FName BindingId = NAME_None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	EWeaponEffectTrigger Trigger = EWeaponEffectTrigger::OnDamageApplied;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Chance = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	EWeaponProcScope ProcScope = EWeaponProcScope::PerHitTarget;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect", meta = (ClampMin = "0.0"))
	float CooldownSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	TSoftObjectPtr<UWeaponEffectDataAsset> EffectDefinition;
};
