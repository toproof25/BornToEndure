/**
 * @file PetActiveSkillEffectTypes.h
 * @brief 펫 액티브 스킬의 효과별 설정과 연출 참조를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/CombatTypes.h"
#include "Stat/PetStatTypes.h"
#include "PetActiveSkillEffectTypes.generated.h"

class ABaseProjectile;
class UNiagaraSystem;
class USoundBase;

USTRUCT()
struct FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> Niagara;

	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> Sound;
};

USTRUCT()
struct FPetSkillProjectileEffect : public FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	TSoftClassPtr<ABaseProjectile> ProjectileClass;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	FProjectileData ProjectileData{};

	UPROPERTY(EditDefaultsOnly, Category = "Damage")
	float Damage = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Damage")
	FGameplayTag ElementTag;

	UPROPERTY(EditDefaultsOnly, Category = "Damage")
	TArray<FWeaponEffectBinding> OnHitEffects;
};

USTRUCT()
struct FPetSkillHealingAreaEffect : public FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Healing Area")
	float RadiusCm = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Healing Area")
	float HealPerTick = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Healing Area")
	float DurationSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Healing Area")
	float TickIntervalSeconds = 1.f;
};

USTRUCT()
struct FPetSkillAreaDamageEffect : public FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Area Damage")
	float RadiusCm = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Area Damage")
	float Damage = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Area Damage")
	FGameplayTag ElementTag;

	UPROPERTY(EditDefaultsOnly, Category = "Area Damage")
	TArray<FWeaponEffectBinding> OnHitEffects;
};

USTRUCT()
struct FPetSkillSelfStatEffect : public FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Self Stat")
	float DurationSeconds = 0.f;

	UPROPERTY(EditDefaultsOnly, Category = "Self Stat")
	TArray<FStatModifier> Modifiers;
};

USTRUCT()
struct FPetSkillGuaranteedHitEffects : public FPetActiveSkillEffect
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, Category = "Hit Effects")
	float DurationSeconds = 0.f;
};
