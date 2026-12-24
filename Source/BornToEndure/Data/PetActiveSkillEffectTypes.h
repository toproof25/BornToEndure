/**
 * @file PetActiveSkillEffectTypes.h
 * @brief 펫 액티브 스킬의 효과별 설정과 연출 참조를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Data/CombatTypes.h"
#include "Data/PresentationCueTypes.h"
#include "Stat/PetStatTypes.h"
#include "PetActiveSkillEffectTypes.generated.h"

class ABaseProjectile;
class UNiagaraSystem;
class USoundBase;

USTRUCT()
struct FPetActiveSkillEffect
{
	GENERATED_BODY()

	/** 시전 시작 시 펫 위치에 재생할 선택적 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	FPresentationCue CastCue;

	/** 발사·발동 완료 시 펫 위치에 재생할 선택적 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	FPresentationCue LaunchCue;

	/** 비행·장판 유지 또는 기본 발동 시 재생할 선택적 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	FPresentationCue SustainedCue;

	/** 적중 대상 또는 충돌 지점에 재생할 선택적 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation")
	FPresentationCue HitCue;

	/** @deprecated SustainedCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Legacy")
	TSoftObjectPtr<UNiagaraSystem> Niagara;

	/** @deprecated SustainedCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Presentation|Legacy")
	TSoftObjectPtr<USoundBase> Sound;

	/** 통합 SustainedCue와 레거시 Niagara/Sound 폴백을 병합합니다. */
	FPresentationCue ResolveSustainedCue() const
	{
		return SustainedCue.WithFallbackAssets(Niagara, Sound);
	}

	/** 스킬의 모든 단계별 선택 연출 경로를 중복 없이 수집합니다. */
	void AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const
	{
		CastCue.AppendAssetPaths(OutPaths);
		LaunchCue.AppendAssetPaths(OutPaths);
		ResolveSustainedCue().AppendAssetPaths(OutPaths);
		HitCue.AppendAssetPaths(OutPaths);
	}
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
