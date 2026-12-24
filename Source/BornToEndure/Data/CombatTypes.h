/**
 * @file CombatTypes.h
 * @brief Pet의 공격 계보와 효과 설정, 발사체 실행에 필요한 전투 데이터를 정의합니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Data/PresentationCueTypes.h"
#include "Data/CombatDamageEvent.h"
#include "Data/WeaponEffectTypes.h"
#include "Templates/SharedPointer.h"
#include "CombatTypes.generated.h"

struct FRootAttackRuntimeState;
class FWeaponEffectAssetLease;
class FPetActiveSkillAssetLease;
class UStaticMesh;
class UNiagaraSystem;
class USoundBase;

/** 발사 시점의 피해 문맥과 공격 계보를 보존합니다. 대상별 AttackId는 피격 요청에서 발급합니다. */
struct BORNTOENDURE_API FCombatAttackSpec
{
	FCombatDamageContext DamageContext;
	float DamageBeforeTargetModifiers = 0.f;
	FGuid RootAttackId;

	/** 전달체가 발사를 승인할 때 이 전달체의 식별자를 발급합니다. */
	FGuid AttackInstanceId;
	FGuid ProcAttackScopeId;
	FGuid CascadeId;

	// 발사 시 고정할 효과 소유자와 피격 단계별 바인딩
	FSoftObjectPath EffectOwnerId;
	TArray<FWeaponEffectBinding> OnHitEffects;
	TArray<FWeaponEffectBinding> BeforeDamageEffects;
	int32 EffectDepth = 0;

	/** 공격 확정 시점의 적중 확률 보정과 스킬 에셋 참조입니다. */
	bool bGuaranteeEligibleHitEffects = false;
	TSharedPtr<const FPetActiveSkillAssetLease> ActiveSkillAssetLease;
	TSharedPtr<struct FCombatAttackContinuation> Continuation;
};

 /**
  * @brief 공격 정보를 담는 구조체
  * @details
  * - 공격 데미지, 크리티컬 여부, 속성 태그, 발사체 구성 등 공격 실행에 필요한 모든 정보를 포함
  * - 매 공격 시 스탯과 아이템 정보를 조합하여 BuildAttackInfo()에서 생성되며, 최종적으로 발사체에 전달됨
  * - 생성된 후 버려지기에 스탯이 중간에 변경되어서 이미 공격된 공격은 영향을 받지 않음
  */
USTRUCT()
struct BORNTOENDURE_API FPetAttackInfo
{
	GENERATED_BODY()

	FCombatAttackSpec AttackSpec;
	TSharedPtr<FRootAttackRuntimeState> RuntimeState;
	TSharedPtr<const FWeaponEffectAssetLease> AssetLease;

	// 치명타 결과
	bool bIsCritical = false;
	float CriticalMultiplier = 1.5f;

	// 속성
	FGameplayTag ElementTag;
	float FireDamageBonus = 0.f;
	float IceDamageBonus = 0.f;
	float WindDamageBonus = 0.f;
	float PoisonDamageBonus = 0.f;
	float BleedDamageBonus = 0.f;
};

USTRUCT(BlueprintType)
struct BORNTOENDURE_API FProjectileData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "1"))
	int32 ProjectileCount = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.0"))
	float ProjectileSpeed = 1200.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile", meta = (ClampMin = "0.01"))
	float ProjectileSize = 1.f;
};

/** 무기 DA 단위로 발사체 메시·비행·적중 연출을 선택적으로 덮어쓰기 위한 설정입니다. */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FProjectilePresentationOverrides
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Presentation")
	TSoftObjectPtr<UStaticMesh> MeshOverride;

	/** 비행 중 부착 컴포넌트에 덮어쓸 선택적 연출 큐입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Presentation")
	FPresentationCue TravelCueOverride;

	/** 적중 시 발사체 기본 피격 큐보다 우선 재생할 선택적 연출 큐입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Presentation")
	FPresentationCue HitCueOverride;

	void AppendAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
	{
		if (!MeshOverride.IsNull())
		{
			OutPaths.AddUnique(MeshOverride.ToSoftObjectPath());
		}
		TravelCueOverride.AppendAssetPaths(OutPaths);
		HitCueOverride.AppendAssetPaths(OutPaths);
	}
};

