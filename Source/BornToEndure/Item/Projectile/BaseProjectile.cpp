/**
 * @file BaseProjectile.cpp
 * @brief 공격 문맥 준비 이후 발사하고 활성화별 명중과 반환을 한 번만 처리합니다.
 */
#include "Item/Projectile/BaseProjectile.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/EffectSubsystem.h"
#include "NiagaraComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/GameInstance.h"
#include "Delegates/Delegate.h"
#include "UObject/PrimaryAssetId.h"
#include "Component/PetCombatComponent.h"
#include "Data/CombatTypes.h"
#include "Data/CombatDamageEvent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "GameFramework/DamageType.h"

DEFINE_LOG_CATEGORY(LogBaseProjectile);

ABaseProjectile::ABaseProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	// 각 필요 컴포넌트를 생성
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));
	check(ProjectileMesh != nullptr);

	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMesh->SetCollisionProfileName(TEXT("NoCollision"));

	ProjectileMovementComp = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovementComp"));
	check(ProjectileMovementComp != nullptr);

	NiagaraComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("NiagaraComp"));
	check(NiagaraComp != nullptr);

	AudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("AudioComp"));
	check(AudioComp != nullptr);

	SphereComp = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	check(SphereComp != nullptr);

	// 발사체 Mesh, Niagara, Audio를 콜리젼 자식으로 설정
	ProjectileMesh->SetupAttachment(SphereComp);
	NiagaraComp->SetupAttachment(SphereComp);
	AudioComp->SetupAttachment(SphereComp);

	// 콜리젼 초기 크기 설정 및 충돌 채널 설정
	SphereComp->InitSphereRadius(5.0f);

	// 루트 컴포넌트를 콜리젼 컴포넌트로 설정
	RootComponent = SphereComp;

	// 이동, 충돌 연산을 ShpereComp에 적용하도록 설정
	ProjectileMovementComp->UpdatedComponent = SphereComp;

	// 발사체 초기 설정
	ProjectileMovementComp->InitialSpeed = 3000.f;
	ProjectileMovementComp->MaxSpeed = 3000.f;
	ProjectileMovementComp->bRotationFollowsVelocity = true;
	ProjectileMovementComp->bSweepCollision = true;
	ProjectileMovementComp->ProjectileGravityScale = 0.f;

	ProjectileMovementComp->SetAutoActivate(false);
	NiagaraComp->SetAutoActivate(false);
	AudioComp->SetAutoActivate(false);
	ProjectileMovementComp->bShouldBounce = false;
	ProjectileMovementComp->Bounciness = 0.0f;
	ProjectileMovementComp->Friction = 0.0f;


	SphereComp->SetSimulatePhysics(false);
	SphereComp->SetCollisionProfileName(TEXT("Projectile"));
	SphereComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ABaseProjectile::BeginPlay()
{
	Super::BeginPlay();

	UWorld* world = GetWorld();
	check(world);
	UObjectPoolSubsystem* ObjectPoolSubsystem = world->GetSubsystem<UObjectPoolSubsystem>();
	check(ObjectPoolSubsystem);
	UEffectSubsystem* EffectSubsystem = world->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

	SetActorEnableCollision(false);
	SphereComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (SphereComp)
	{
		SphereComp->OnComponentHit.AddDynamic(this, &ABaseProjectile::OnProjectileHit);
	}

	// 사용하는 Asset Preload
	FPrimaryAssetType SoundAssetType(FName(TEXT("SoundDataAsset")));
	FPrimaryAssetType NiagaraAssetType(FName(TEXT("NiagaraDataAsset")));

	FPrimaryAssetId SoundAssetId(SoundAssetType, HitSoundId.PrimaryAssetName);
	FPrimaryAssetId NiagaraAssetId(NiagaraAssetType, HitNiagaraId.PrimaryAssetName);

	EffectSubsystem->PreloadEffectAssets(SoundAssetId);
	EffectSubsystem->PreloadEffectAssets(NiagaraAssetId);

	OnProjectileHitSound.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnSoundAtLocation);
	OnProjectileHitNiagara.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnNiagaraAtLocation);;
}

void ABaseProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bProjectileActive = false;
	bImpactHandled = true;
	++ActivationGeneration;
	TimerDelegate.Unbind();
	ResetProjectileContext();
	// 타이머 초기화
	GetWorld()->GetTimerManager().ClearTimer(LifeSpanTimerHandle);

	UWorld* world = GetWorld();
	check(world);
	UEffectSubsystem* EffectSubsystem = world->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

	// 사용하는 Asset Unload
	FPrimaryAssetType SoundAssetType(FName(TEXT("SoundDataAsset")));
	FPrimaryAssetType NiagaraAssetType(FName(TEXT("NiagaraDataAsset")));

	FPrimaryAssetId SoundAssetId(SoundAssetType, HitSoundId.PrimaryAssetName);
	FPrimaryAssetId NiagaraAssetId(NiagaraAssetType, HitNiagaraId.PrimaryAssetName);

	EffectSubsystem->UnloadEffectAssets(SoundAssetId);
	EffectSubsystem->UnloadEffectAssets(NiagaraAssetId);

	Super::EndPlay(EndPlayReason);
}

void ABaseProjectile::ActivateActor_Implementation()
{
	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	bProjectileActive = true;
	bImpactHandled = true;
	GetWorldTimerManager().ClearTimer(LifeSpanTimerHandle);
	ResetProjectileContext();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(false);
	SphereComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovementComp->StopMovementImmediately();
	ProjectileMovementComp->Deactivate();
	UE_LOG(LogBaseProjectile, Verbose, TEXT("[ABaseProjectile] [P03][ActivateActor] 발사 준비 대기 탄=%s 세대=%u"), *GetName(), ActivationGeneration);
}

void ABaseProjectile::DeactivateActor_Implementation()
{
	bProjectileActive = false;
	bImpactHandled = true;
	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	GetWorldTimerManager().ClearTimer(LifeSpanTimerHandle);
	TimerDelegate.Unbind();
	SetActorEnableCollision(false);
	SphereComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMovementComp->StopMovementImmediately();
	ProjectileMovementComp->Deactivate();
	NiagaraComp->Deactivate();
	AudioComp->Stop();
	ResetProjectileContext();
	SetActorHiddenInGame(true);
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogBaseProjectile, Verbose, TEXT("[ABaseProjectile] [P03][DeactivateActor] 반환 완료 탄=%s 세대=%u"), *GetName(), ActivationGeneration);
}

void ABaseProjectile::ResetProjectileContext()
{
	CurrentAttackInfo = FPetAttackInfo();
	ProjectileDamage = 0.f;
	TargetActor = nullptr;
	SetOwner(nullptr);
	SetInstigator(nullptr);
	SphereComp->ClearMoveIgnoreActors();
	ProjectileMovementComp->HomingTargetComponent.Reset();
	ProjectileMovementComp->bIsHomingProjectile = false;
}

void ABaseProjectile::ReturnToPool(uint32 ExpectedGeneration)
{
	if (!bProjectileActive || ActivationGeneration != ExpectedGeneration || IsActorBeingDestroyed())
	{
		return;
	}
	bImpactHandled = true;
	GetWorldTimerManager().ClearTimer(LifeSpanTimerHandle);
	if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		Pool->ReturnPoolActor(this);
	}
}

void ABaseProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

void ABaseProjectile::OnProjectileHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!bProjectileActive || bImpactHandled || !IsValid(OtherActor) || OtherActor == this || !OtherComp
		|| OtherActor->IsA<APetCompanionCharacter>() || OtherActor->IsA<APlayerCharacter>()) { return; }
	bImpactHandled = true;
	const uint32 ImpactGeneration = ActivationGeneration;
	FPetAttackInfo Snapshot = CurrentAttackInfo;
	const FVector ImpactLocation = GetActorLocation();
	float Applied = 0.f;
	if (ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(OtherActor))
	{
		if (Snapshot.DamageContext.Target.Actor.Get() != Enemy)
		{
			Snapshot.DamageContext.Target = FCombatTargetRef::Capture(Enemy);
		}
		if (Snapshot.DamageContext.Target.IsCurrent())
		{
			FCombatDamageEvent Event(Snapshot.DamageContext);
			Event.DamageTypeClass = DamageType.Get() ? DamageType.Get() : UDamageType::StaticClass();
			Applied = Enemy->TakeDamage(Snapshot.FinalDamage, Event, Snapshot.DamageContext.SourceController.Get(), this);
		}
	}
	UE_LOG(LogBaseProjectile, Display, TEXT("[ABaseProjectile] [P03][OnProjectileHit] 명중 처리 탄=%s 세대=%u 공격=%s 대상=%s 적용=%.2f"),
		*GetName(), ImpactGeneration, *Snapshot.DamageContext.AttackId.ToString(), *GetNameSafe(OtherActor), Applied);
	if (!Snapshot.DamageContext.StatusEffects.IsEmpty())
	{
		UE_LOG(LogBaseProjectile, Display, TEXT("[ABaseProjectile] [P05][OnProjectileHit] 효과가 설정된 탄 명중 탄=%s 공격=%s 대상=%s 효과수=%d 적용=%.2f"),
			*GetName(), *Snapshot.DamageContext.AttackId.ToString(), *GetNameSafe(OtherActor), Snapshot.DamageContext.StatusEffects.Num(), Applied);
	}
	if (IsActorBeingDestroyed() || !bProjectileActive || ActivationGeneration != ImpactGeneration)
	{
		return;
	}
	if (HitSoundId.IsValid())
	{
		OnProjectileHitSound.ExecuteIfBound(HitSoundId.PrimaryAssetName, ImpactLocation);
	}
	if (!IsActorBeingDestroyed() && bProjectileActive && ActivationGeneration == ImpactGeneration && HitNiagaraId.IsValid())
	{
		OnProjectileHitNiagara.ExecuteIfBound(HitNiagaraId.PrimaryAssetName, ImpactLocation);
	}
	ReturnToPool(ImpactGeneration);
}

void ABaseProjectile::SetHomingTarget(AActor* NewTarget)
{
	if (ProjectileMovementComp)
	{
		ProjectileMovementComp->bIsHomingProjectile = true;
		ProjectileMovementComp->HomingAccelerationMagnitude = 50000.f;
		ProjectileMovementComp->HomingTargetComponent = NewTarget ? NewTarget->GetRootComponent() : nullptr;
	}
}

void ABaseProjectile::FireProjectile(const FProjectileData& ProjectileData, const FPetAttackInfo& AtkInfo, const FVector& Direction)
{
	TryFireProjectile(ProjectileData, AtkInfo, Direction);
}

bool ABaseProjectile::TryFireProjectile(const FProjectileData& ProjectileData, const FPetAttackInfo& AttackInfo, const FVector& Direction)
{
	if (!bProjectileActive || !bImpactHandled || IsActorBeingDestroyed() || CurrentAttackInfo.DamageContext.AttackId.IsValid() || !AttackInfo.DamageContext.AttackId.IsValid()
		|| !AttackInfo.DamageContext.Target.IsCurrent() || !FMath::IsFinite(AttackInfo.FinalDamage) || AttackInfo.FinalDamage <= 0.f
		|| Direction.ContainsNaN() || Direction.IsNearlyZero() || !FMath::IsFinite(ProjectileData.ProjectileSpeed) || ProjectileData.ProjectileSpeed <= 0.f
		|| !FMath::IsFinite(ProjectileData.ProjectileSize) || ProjectileData.ProjectileSize <= 0.f
		|| !FMath::IsFinite(ProjectileLifespan) || ProjectileLifespan <= 0.f)
	{
		UE_LOG(LogBaseProjectile, Warning, TEXT("[ABaseProjectile] [P03][TryFireProjectile] 발사 입력 거부 탄=%s"), *GetName());
		return false;
	}
	CurrentAttackInfo = AttackInfo;
	ProjectileDamage = AttackInfo.FinalDamage;
	bImpactHandled = false;
	const uint32 FireGeneration = ActivationGeneration;
	ProjectileMovementComp->SetUpdatedComponent(SphereComp);
	ProjectileMovementComp->Velocity = Direction.GetSafeNormal() * ProjectileData.ProjectileSpeed;
	if (AActor* Source = AttackInfo.DamageContext.SourceActor.Get())
	{
		SphereComp->IgnoreActorWhenMoving(Source, true);
		if (Source->GetOwner())
		{
			SphereComp->IgnoreActorWhenMoving(Source->GetOwner(), true);
		}
	}
	TimerDelegate.BindUObject(this, &ABaseProjectile::ReturnToPool, FireGeneration);
	GetWorldTimerManager().SetTimer(LifeSpanTimerHandle, TimerDelegate, ProjectileLifespan, false);
	SetActorEnableCollision(true);
	SphereComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (!bProjectileActive || ActivationGeneration != FireGeneration || bImpactHandled)
	{
		return true;
	}
	ProjectileMovementComp->Activate(true);
	NiagaraComp->ResetSystem();
	NiagaraComp->Activate();
	AudioComp->Play();
	UE_LOG(LogBaseProjectile, Display, TEXT("[ABaseProjectile] [P03][TryFireProjectile] 발사 완료 탄=%s 세대=%u 공격=%s 속성=%s 피해=%.2f"),
		*GetName(), FireGeneration, *AttackInfo.DamageContext.AttackId.ToString(), *AttackInfo.ElementTag.ToString(), AttackInfo.FinalDamage);
	return true;
}
