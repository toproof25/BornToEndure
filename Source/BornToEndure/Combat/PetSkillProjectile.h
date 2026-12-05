/**
 * @file PetSkillProjectile.h
 * @brief 펫의 액티브 스킬 전용 발사체와 비행 연출을 관리합니다.
 */
#pragma once

#include "Item/Projectile/BaseProjectile.h"
#include "PetSkillProjectile.generated.h"

struct FPetSkillProjectileEffect;

UCLASS()
class BORNTOENDURE_API APetSkillProjectile : public ABaseProjectile
{
	GENERATED_BODY()

public:
	APetSkillProjectile();

	/**
	 * 준비된 스킬 연출을 발사체에 설정하고 공격 스냅샷으로 발사합니다.
	 * @return 발사가 수락되면 true입니다. 실패 시 호출자가 발사체를 반환합니다.
	 */
	bool TryFireSkillProjectile(
		const FPetSkillProjectileEffect& Effect, const FPetAttackInfo& AttackInfo, const FVector& Direction);

protected:
	virtual void DeactivateActor_Implementation() override;
};
