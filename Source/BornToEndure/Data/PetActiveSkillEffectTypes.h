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

	/** 시전 시작 시 펫 위치에 재생할 선택적 연출입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Cast")
	TSoftObjectPtr<UNiagaraSystem> CastNiagara;

	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Cast")
	TSoftObjectPtr<USoundBase> CastSound;

	/** 발사·발동 완료 시 펫 위치에 재생할 선택적 연출입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Launch")
	TSoftObjectPtr<UNiagaraSystem> LaunchNiagara;

	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Launch")
	TSoftObjectPtr<USoundBase> LaunchSound;

	/** 비행·장판 유지 또는 기본 발동 연출입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> Niagara;

	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> Sound;

	/** 적중 대상 또는 충돌 지점에 재생할 선택적 연출입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Hit")
	TSoftObjectPtr<UNiagaraSystem> HitNiagara;

	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Hit")
	TSoftObjectPtr<USoundBase> HitSound;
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
