/**
 * @file BaseProjectile.h
 * @brief 발사체의 세대와 발사 준비 및 공통 명중·반환 계약을 정의합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/Poolable.h"
#include "Delegates/Delegate.h"
#include "Data/CombatTypes.h"
#include "BaseProjectile.generated.h"

class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;
class UDamageType;
class UNiagaraComponent;
class UAudioComponent;
struct FStreamableHandle;
struct FTimerHandle;
struct FPetAttackInfo;
struct FCombatDeliveryLifetime;

// 로그 분류 커스텀
DECLARE_LOG_CATEGORY_EXTERN(LogBaseProjectile, Log, All);

// Delegate 선언
DECLARE_DELEGATE_TwoParams(FOnProjectileHitSound, FName, FVector);
DECLARE_DELEGATE_TwoParams(FOnProjectileHitNiagara, FName, FVector);


UCLASS(Abstract, BlueprintType, Blueprintable)
class BORNTOENDURE_API ABaseProjectile : public AActor, public IPoolable
{
	GENERATED_BODY()

public:
	ABaseProjectile();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ActivateActor_Implementation() override;
	virtual void DeactivateActor_Implementation() override;

public:
	virtual void Tick(float DeltaTime) override;

public:

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile | Mesh")
	TObjectPtr<UStaticMeshComponent> ProjectileMesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile | Damage")
	float ProjectileDamage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile | Lifespan")
	float ProjectileLifespan;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile | Damage")
	TSubclassOf<UDamageType> DamageType;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<AActor> TargetActor;

	// 생명 관리
	FTimerHandle LifeSpanTimerHandle;
	FTimerDelegate TimerDelegate;

	UFUNCTION()
	virtual void OnProjectileHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit
	);

	void SetHomingTarget(AActor* NewTarget);
	/** DA에 지정된 비어 있지 않은 발사체 연출만 일시적으로 덮어씁니다. 풀 반환 시 원복됩니다. */
	void ApplyPresentationOverrides(const FProjectilePresentationOverrides& Overrides);
	/** 적중 시 재생할 통합 선택 큐 오버라이드를 지정합니다. 풀 반환 시 초기화됩니다. */
	void ApplyHitCueOverride(const FPresentationCue& HitCue);
	/** 적중 시 재생할 선택적 Niagara·Sound 오버라이드를 지정합니다. */
	void ApplyHitPresentationOverrides(UNiagaraSystem* HitNiagara, USoundBase* HitSound);
	void FireProjectile(const FProjectileData& ProjectileData, const FPetAttackInfo& AtkInfo, const FVector& Direction);
	/** @return 유한한 발사 입력과 현재 대상이 유효하여 발사를 완료한 경우 true입니다. 실패 후보는 호출자가 반환합니다. */
	bool TryFireProjectile(const FProjectileData& ProjectileData, const FPetAttackInfo& AttackInfo, const FVector& Direction);
	/** 반환할 때 이전 공격·타깃·소유자·유도 상태를 제거합니다. */
	void ResetProjectileContext();

	const FPetAttackInfo& GetCurrentAttackInfo() const { return CurrentAttackInfo; }
protected:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile | Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovementComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile | Components")
	TObjectPtr<USphereComponent> SphereComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile | Components")
	TObjectPtr<UNiagaraComponent> NiagaraComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile | Components")
	TObjectPtr<UAudioComponent> AudioComp;

	FPetAttackInfo CurrentAttackInfo;

	/** 비행 연출 컴포넌트에 큐를 적용하기 전 BP 기본 스냅샷을 확보합니다. */
	void ApplyTravelCue(const FPresentationCue& TravelCue, bool bApplyEmptyAssets);

public:
	/** 준비 단계에서 발사체 기본값의 통합 피격 큐 경로를 조회합니다. */
	void AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const;
	/** 준비 단계에서 발사체 기본값의 레거시 피격 FX 경로를 조회합니다. */
	void AppendImpactEffectAssetIds(TArray<FPrimaryAssetId>& OutIds) const;

private:
	TSharedPtr<const FCombatDeliveryLifetime> ImpactLifetime;
	uint32 ActivationGeneration = 0;
	bool bProjectileActive = false;
	bool bImpactHandled = true;
	/** 수명 타이머나 피격 콜백이 이후 재사용된 발사체를 반환하지 못하게 합니다. */
	void ReturnToPool(uint32 ExpectedGeneration);

	FOnProjectileHitSound OnProjectileHitSound;
	FOnProjectileHitNiagara OnProjectileHitNiagara;

	/** 발사체 BP 기본 적중 연출 큐입니다. DA 오버라이드가 비어 있을 때 사용합니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile | Presentation")
	FPresentationCue DefaultHitCue;

	/** @deprecated DefaultHitCue로 대체. 기존 BP 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile | Legacy", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId HitSoundId;

	/** @deprecated DefaultHitCue로 대체. 기존 BP 호환 폴백 전용입니다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile | Legacy", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId HitNiagaraId;

	TSharedPtr<FStreamableHandle> DefaultHitCueLoadHandle;

	// 풀 반환 시 BP 기본값을 복구하기 위한 초기 스냅샷과 1회 발사 오버라이드
	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> DefaultStaticMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraSystem> DefaultTravelNiagara = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USoundBase> DefaultTravelSound = nullptr;

	FVector DefaultNiagaraRelativeLocation = FVector::ZeroVector;
	FVector DefaultNiagaraRelativeScale = FVector::OneVector;
	float DefaultAudioVolumeMultiplier = 1.0f;
	float DefaultAudioPitchMultiplier = 1.0f;

	bool bDefaultPresentationCaptured = false;
	FPresentationCue ActiveHitCueOverride;
	bool bHasActiveHitCueOverride = false;

	void CaptureDefaultPresentation();
	void RestoreDefaultPresentation();


public:

	UFUNCTION(BlueprintCallable)
	void GetProjectileMovementComponent(UProjectileMovementComponent*& OutProjectileMovementComp) const { OutProjectileMovementComp = ProjectileMovementComp; }
	void GetSphereComponent(USphereComponent*& OutSphereComp) const { OutSphereComp = SphereComp; }

};
