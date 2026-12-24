/**
 * @file WeaponEffectDataAsset.h
 * @brief 무기 효과의 하위 타격 목록과 피해 보정·상태이상·범위 피해 설정을 정의합니다.
 */
#pragma once

#include "Data/PresentationCueTypes.h"
#include "Data/WeaponEffectTypes.h"
#include "Engine/DataAsset.h"
#include "WeaponEffectDataAsset.generated.h"

class FDataValidationContext;
class UCombatStatusEffectDataAsset;
class UNiagaraSystem;
class USoundBase;
class FWeaponEffectExecution;

UCLASS(Abstract, BlueprintType)
class BORNTOENDURE_API UWeaponEffectDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 이 효과가 생성한 공격 스펙에 넣는 적중 효과 목록입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	TArray<FWeaponEffectBinding> OnHitEffects;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const;
	virtual bool SupportsScope(EWeaponProcScope Scope) const;
	virtual bool CanCreateHit() const;
	virtual void AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
	virtual void AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;
	virtual void ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const;

	/** 피해 확정 전에 UObject 변경이나 외부 콜백 없이 유효한 후보값을 계산합니다. */
	virtual float ModifyDamage(float Damage) const;
	virtual bool PrepareOnHit(FWeaponEffectExecution& Execution) const;
	virtual void ExecuteOnHit(FWeaponEffectExecution& Execution) const;

	/** 로드 완료된 효과 그래프의 설정을 검증합니다. 이 함수는 애셋을 로드하지 않습니다. */
	static bool ValidateLoadedBindings(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
		TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& OutErrors, bool bHasCooldownOwner = true);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

	/** 무기 또는 효과의 바인딩과 도달 가능한 효과 정의를 Editor에서 검증합니다. */
	static EDataValidationResult ValidateBindings(
		const UObject& Owner,
		TConstArrayView<FWeaponEffectBinding> OnHitEffects,
		TConstArrayView<FWeaponEffectBinding> EventEffects,
		FDataValidationContext& Context, bool bHasCooldownOwner = true);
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
	void ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const override;
	float ModifyDamage(float Damage) const override;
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
	virtual void AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const override;
	void ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const override;
	bool PrepareOnHit(FWeaponEffectExecution& Execution) const override;
	void ExecuteOnHit(FWeaponEffectExecution& Execution) const override;
};

UCLASS(BlueprintType)
class BORNTOENDURE_API UExplosionWeaponEffectDataAsset : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	/** 월드 범위 조회에 사용하는 구체의 반경(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float RadiusCm = 0.f;

	/** 발사 스냅샷의 대상 보정 전 피해에 적용하는 배율입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float DamageMultiplier = 1.f;

	/** 생존 대상에 적용하는 수평 넉백 속도(cm/s)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float KnockbackSpeedCmPerSecond = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	bool bRequireClearPath = false;

	/** 충돌점에서 폭발당 한 번 재생할 통합 선택 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect|Presentation")
	FPresentationCue ExplosionCue;

	/** @deprecated ExplosionCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect|Legacy")
	TSoftObjectPtr<UNiagaraSystem> ExplosionNiagara;

	/** @deprecated ExplosionCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect|Legacy")
	TSoftObjectPtr<USoundBase> ExplosionSound;

	/** 통합 ExplosionCue와 레거시 폴백 필드를 채널별로 병합합니다. */
	FPresentationCue ResolveExplosionCue() const;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
	bool SupportsScope(EWeaponProcScope Scope) const override;
	virtual bool CanCreateHit() const override;

	void AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const override;
	void ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const override;
	bool PrepareOnHit(FWeaponEffectExecution& Execution) const override;
	void ExecuteOnHit(FWeaponEffectExecution& Execution) const override;

	/** 반경과 배율은 유한한 양수, 넉백 속도는 유한한 0 이상이어야 합니다. */
	bool HasValidParameters() const;
};

UCLASS(BlueprintType)
class BORNTOENDURE_API UAreaWeaponEffectDataAsset : public UWeaponEffectDataAsset
{
	GENERATED_BODY()

public:
	/** 피해 조회 구체의 반경(cm)입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float RadiusCm = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float DamageMultiplier = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float DurationSeconds = 30.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	float TickIntervalSeconds = 1.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect")
	int32 MaxActivePerSourceAndEffect = 3;

	/** 장판 유지 중 재생할 통합 선택 연출 큐입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect|Presentation")
	FPresentationCue AreaCue;

	/** @deprecated AreaCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Effect|Legacy")
	TSoftObjectPtr<UNiagaraSystem> AreaNiagara;

	/** 통합 AreaCue와 레거시 AreaNiagara 폴백을 병합합니다. */
	FPresentationCue ResolveAreaCue() const;

	virtual bool SupportsTrigger(EWeaponEffectTrigger Trigger) const override;
	bool SupportsScope(EWeaponProcScope Scope) const override;
	virtual bool CanCreateHit() const override;
	void AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const override;
	void ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const override;
	bool PrepareOnHit(FWeaponEffectExecution& Execution) const override;
	void ExecuteOnHit(FWeaponEffectExecution& Execution) const override;

	/** 피해·반경·수명·주기·상한을 검증하고 수명이 정수 개의 주기로 나뉘는지 확인합니다. */
	bool HasValidParameters() const;
};
