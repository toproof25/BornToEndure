/**
 * @file CombatHitResolver.h
 * @brief 공통 피격 요청을 적 수신자에게 전달하고 활성화 세대별 결과를 반환하는 계약입니다.
 */
#pragma once

#include "Data/CombatDamageEvent.h"
#include "Templates/SubclassOf.h"

class UDamageType;
class FWeaponEffectAssetLease;
struct FCombatAttackSpec;
struct FRootAttackRuntimeState;

struct BORNTOENDURE_API FCombatHitRequest
{
	FCombatTargetRef Target;

	/** 같은 대상의 같은 타격을 재시도할 때 유지하는 식별자입니다. */
	FGuid AttackId;
	TSubclassOf<UDamageType> DamageTypeClass;
	TWeakObjectPtr<AActor> DamageCauser;

	/** 범위 효과의 중심으로 쓰는 월드 충돌점(cm)입니다. */
	TOptional<FVector> ImpactPoint;

	/** 지속 효과가 장착 준비 리소스의 수명을 연장할 때 공유하는 참조입니다. */
	TSharedPtr<const FWeaponEffectAssetLease> AssetLease;
};

struct BORNTOENDURE_API FCombatHitResolver
{
	/**
	 * @brief 요청의 대상 세대가 유효하면 적의 TakeDamage를 한 번 호출합니다.
	 * @param Request 대상과 타격 ID를 지정합니다. 유효한 AttackId가 필요합니다.
	 * @param AttackSpec 발사 시 고정된 피해와 출처 및 효과를 담은 공격 스펙입니다.
	 * @param State 같은 연쇄의 발동 결과와 예산입니다. 기본 공격은 상태 없이도 처리합니다.
	 * @return 피격 적격성, 실제 HP 감소량, 해당 세대에서 확정된 처치 결과입니다.
	 */
	static FCombatHitResult ResolveHit(const FCombatHitRequest& Request, const FCombatAttackSpec& AttackSpec,
		FRootAttackRuntimeState* State = nullptr);
};
