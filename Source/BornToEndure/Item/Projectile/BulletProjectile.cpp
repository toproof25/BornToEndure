/**
 * @file BulletProjectile.cpp
 * @brief 탄환의 명중을 부모의 공통 피해·반환 경로로 전달합니다.
 */


#include "BulletProjectile.h"

#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"

#include "Character/Enemy/BaseEnemyCharacter.h"

DEFINE_LOG_CATEGORY(LogBulletProjectile);

ABulletProjectile::ABulletProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
}

void ABulletProjectile::BeginPlay()
{
	Super::BeginPlay();
}

void ABulletProjectile::OnProjectileHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit
)
{
	Super::OnProjectileHit(HitComp, OtherActor, OtherComp, NormalImpulse, Hit);
}

void ABulletProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}

