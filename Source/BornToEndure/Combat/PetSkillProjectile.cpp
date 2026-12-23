/**
 * @file PetSkillProjectile.cpp
 * @brief 공통 발사체 동작 위에서 스킬 Data Asset의 비행 연출을 실행하고 풀 반환 시 해제합니다.
 */
#include "Combat/PetSkillProjectile.h"

#include "Components/AudioComponent.h"
#include "Components/SphereComponent.h"
#include "Data/PetActiveSkillEffectTypes.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

APetSkillProjectile::APetSkillProjectile()
{
	ProjectileLifespan = 3.f;

	// 프로젝트의 발사체 채널과 적·지형 충돌 설정
	SphereComp->SetCollisionObjectType(ECC_GameTraceChannel2);
	SphereComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	SphereComp->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block);
	SphereComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	SphereComp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
}

bool APetSkillProjectile::TryFireSkillProjectile(
	const FPetSkillProjectileEffect& Effect, const FPetAttackInfo& AttackInfo, const FVector& Direction)
{
	// 발사체에 연결된 컴포넌트로 비행·적중 연출 준비
	NiagaraComp->SetAsset(Effect.Niagara.Get());
	AudioComp->SetSound(Effect.Sound.Get());
	ApplyHitPresentationOverrides(Effect.HitNiagara.Get(), Effect.HitSound.Get());

	return TryFireProjectile(Effect.ProjectileData, AttackInfo, Direction);
}

void APetSkillProjectile::DeactivateActor_Implementation()
{
	Super::DeactivateActor_Implementation();

	// 반환한 발사체의 연출 리소스 해제
	NiagaraComp->SetAsset(nullptr);
	AudioComp->SetSound(nullptr);
}
