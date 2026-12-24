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
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Delegates/Delegate.h"
#include "UObject/PrimaryAssetId.h"
#include "Component/PetCombatComponent.h"
#include "Data/CombatTypes.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/CombatReceiver.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/Pawn.h"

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

	// 선택적 기본 통합 피격 큐 비차단 프리로드
	TArray<FSoftObjectPath> DefaultCuePaths;
	DefaultHitCue.AppendAssetPaths(DefaultCuePaths);
	if (!DefaultCuePaths.IsEmpty() && UAssetManager::IsInitialized())
	{
		DefaultHitCueLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(DefaultCuePaths));
	}

	// 선택적 레거시 피격 FX 에셋이 지정된 경우에만 사전 로드
	if (HitSoundId.IsValid() && !UAssetManager::Get().GetPrimaryAssetPath(HitSoundId).IsNull())
	{
		const FPrimaryAssetType SoundAssetType(FName(TEXT("SoundDataAsset")));
		EffectSubsystem->PreloadEffectAssets(FPrimaryAssetId(SoundAssetType, HitSoundId.PrimaryAssetName));
	}
	if (HitNiagaraId.IsValid() && !UAssetManager::Get().GetPrimaryAssetPath(HitNiagaraId).IsNull())
	{
		const FPrimaryAssetType NiagaraAssetType(FName(TEXT("NiagaraDataAsset")));
		EffectSubsystem->PreloadEffectAssets(FPrimaryAssetId(NiagaraAssetType, HitNiagaraId.PrimaryAssetName));
	}

	OnProjectileHitSound.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnSoundAtLocation);
	OnProjectileHitNiagara.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnNiagaraAtLocation);
	CaptureDefaultPresentation();
}

void ABaseProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bProjectileActive = false;
	bImpactHandled = true;
	++ActivationGeneration;
	TimerDelegate.Unbind();
	if (DefaultHitCueLoadHandle.IsValid())
	{
		if (DefaultHitCueLoadHandle->IsLoadingInProgress())
		{
			DefaultHitCueLoadHandle->CancelHandle();
		}
		DefaultHitCueLoadHandle.Reset();
	}
	ResetProjectileContext();
	// 타이머 초기화
	GetWorld()->GetTimerManager().ClearTimer(LifeSpanTimerHandle);

	UWorld* world = GetWorld();
	check(world);
	UEffectSubsystem* EffectSubsystem = world->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

	// 사전 로드한 선택적 피격 FX 에셋만 해제
	if (HitSoundId.IsValid())
	{
		const FPrimaryAssetType SoundAssetType(FName(TEXT("SoundDataAsset")));
		EffectSubsystem->UnloadEffectAssets(FPrimaryAssetId(SoundAssetType, HitSoundId.PrimaryAssetName));
	}
	if (HitNiagaraId.IsValid())
	{
		const FPrimaryAssetType NiagaraAssetType(FName(TEXT("NiagaraDataAsset")));
		EffectSubsystem->UnloadEffectAssets(FPrimaryAssetId(NiagaraAssetType, HitNiagaraId.PrimaryAssetName));
	}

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
	ImpactLifetime.Reset();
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
	RestoreDefaultPresentation();
	ResetProjectileContext();
	SetActorHiddenInGame(true);
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	UE_LOG(LogBaseProjectile, Verbose, TEXT("[ABaseProjectile] [P03][DeactivateActor] 반환 완료 탄=%s 세대=%u"), *GetName(), ActivationGeneration);
}

void ABaseProjectile::AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	DefaultHitCue.AppendAssetPaths(OutPaths);
}

void ABaseProjectile::AppendImpactEffectAssetIds(TArray<FPrimaryAssetId>& OutIds) const
{
	if (HitSoundId.IsValid())
	{
		OutIds.Emplace(FPrimaryAssetType(TEXT("SoundDataAsset")), HitSoundId.PrimaryAssetName);
	}
	if (HitNiagaraId.IsValid())
	{
		OutIds.Emplace(FPrimaryAssetType(TEXT("NiagaraDataAsset")), HitNiagaraId.PrimaryAssetName);
	}
}

void ABaseProjectile::ResetProjectileContext()
{
	ImpactLifetime.Reset();
	if (CurrentAttackInfo.AssetLease)
	{
		UE_LOG(LogBaseProjectile, Verbose, TEXT("[ABaseProjectile] [P07][M01][C3] 탄 리소스 참조 정리 탄=%s 참조=%p"),
			*GetName(), CurrentAttackInfo.AssetLease.Get());
	}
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
	if (!bProjectileActive || bImpactHandled || !IsValid(OtherActor) || OtherActor == this || !OtherComp)
	{
		return;
	}
	const ECombatSide TargetSide = ICombatReceiver::GetSide(OtherActor);
	const ECombatSide SourceSide = CurrentAttackInfo.AttackSpec.DamageContext.GetSourceSide();
	if (TargetSide != ECombatSide::Unspecified
		&& (TargetSide == SourceSide || (SourceSide == ECombatSide::Unspecified && TargetSide == ECombatSide::PlayerSide)))
	{
		return;
	}
	bImpactHandled = true;
	const uint32 ImpactGeneration = ActivationGeneration;
	const FVector ImpactLocation = GetActorLocation();
	// 콜백 중 풀 반환에 대비한 스펙과 실행 상태 확보
	const FCombatAttackSpec AttackSpec = MoveTemp(CurrentAttackInfo.AttackSpec);
	const TSharedPtr<FRootAttackRuntimeState> RuntimeState = MoveTemp(CurrentAttackInfo.RuntimeState);
	const TSharedPtr<const FWeaponEffectAssetLease> AssetLease = MoveTemp(CurrentAttackInfo.AssetLease);
	if (AssetLease)
	{
		UE_LOG(LogBaseProjectile, Verbose, TEXT("[ABaseProjectile] [P07][M01][C3] 명중 처리 리소스 보유 루트=%s 탄=%s 참조=%p"),
			*AttackSpec.RootAttackId.ToString(), *GetName(), AssetLease.Get());
	}
	CurrentAttackInfo.AttackSpec.AttackInstanceId = AttackSpec.AttackInstanceId;
	FCombatHitResult Result;

	// 충돌 대상의 활성화 세대와 발사 시점 문맥 전달
	if (Cast<ICombatReceiver>(OtherActor))
	{
		const FCombatTargetRef& AimedTarget = AttackSpec.DamageContext.Target;
		const FCombatTargetRef Target = AimedTarget.Actor.Get() == OtherActor ? AimedTarget : FCombatTargetRef::Capture(OtherActor);
		FCombatHitRequest Request = FCombatHitRequest::Issue(Target, AttackSpec.AttackInstanceId);
		Request.AssetLease = AssetLease;
		Request.DamageTypeClass = DamageType.Get();
		Request.DamageCauser = this;
		ImpactLifetime = MakeShared<FCombatDeliveryLifetime>();
		Request.DeliveryLifetime.Emplace(ImpactLifetime);

		// 범위 효과는 물리 충돌점을 우선 사용
		const FVector EffectImpactPoint = Hit.bBlockingHit && !Hit.ImpactPoint.ContainsNaN()
			? FVector(Hit.ImpactPoint) : ImpactLocation;
		if (!EffectImpactPoint.ContainsNaN())
		{
			Request.ImpactPoint = EffectImpactPoint;
		}

		Result = FCombatHitResolver::ResolveHit(Request, AttackSpec, RuntimeState.Get());
	}

	UE_LOG(LogBaseProjectile, Display, TEXT("[ABaseProjectile] [P07][M01] 탄 명중 결과 탄=%s 탄세대=%u 루트=%s 공격인스턴스=%s 타격=%s 대상=%s 대상세대=%u 유효명중=%d 적용=%.2f 처치=%d"),
		*GetName(), ImpactGeneration, *AttackSpec.RootAttackId.ToString(), *AttackSpec.AttackInstanceId.ToString(),
		*Result.AttackId.ToString(), *GetNameSafe(OtherActor), Result.Target.ActivationGeneration, Result.bAcceptedHit, Result.AppliedDamage, Result.bKilled);
	if (IsActorBeingDestroyed() || !bProjectileActive || ActivationGeneration != ImpactGeneration)
	{
		return;
	}
	const UEffectSubsystem* Effects = GetWorld()->GetSubsystem<UEffectSubsystem>();
	if (UEffectSubsystem::AreCombatCuesEnabled(GetWorld()))
	{
		// 3단계 우선순위(1: DA/스킬 오버라이드 → 2: 발사체 기본 통합 큐 → 3: 레거시 PrimaryAssetId)로 채널별 재생
		const bool bUseOverrideSound = bHasActiveHitCueOverride && ActiveHitCueOverride.HasSoundAsset();
		const bool bUseDefaultSound = !bUseOverrideSound && DefaultHitCue.HasSoundAsset();
		const bool bUseOverrideNiagara = bHasActiveHitCueOverride && ActiveHitCueOverride.HasNiagaraAsset();
		const bool bUseDefaultNiagara = !bUseOverrideNiagara && DefaultHitCue.HasNiagaraAsset();

		if (bUseOverrideSound)
		{
			FPresentationCue SoundOnly = ActiveHitCueOverride;
			SoundOnly.Niagara.Reset();
			UEffectSubsystem::PlayCueAtLocation(GetWorld(), SoundOnly, ImpactLocation);
		}
		else if (bUseDefaultSound)
		{
			FPresentationCue SoundOnly = DefaultHitCue;
			SoundOnly.Niagara.Reset();
			UEffectSubsystem::PlayCueAtLocation(GetWorld(), SoundOnly, ImpactLocation);
		}
		else if (Effects && Effects->IsCueLoaded(HitSoundId))
		{
			OnProjectileHitSound.ExecuteIfBound(HitSoundId.PrimaryAssetName, ImpactLocation);
		}

		if (!IsActorBeingDestroyed() && bProjectileActive && ActivationGeneration == ImpactGeneration)
		{
			if (bUseOverrideNiagara)
			{
				FPresentationCue NiagaraOnly = ActiveHitCueOverride;
				NiagaraOnly.Sound.Reset();
				UEffectSubsystem::PlayCueAtLocation(GetWorld(), NiagaraOnly, ImpactLocation);
			}
			else if (bUseDefaultNiagara)
			{
				FPresentationCue NiagaraOnly = DefaultHitCue;
				NiagaraOnly.Sound.Reset();
				UEffectSubsystem::PlayCueAtLocation(GetWorld(), NiagaraOnly, ImpactLocation);
			}
			else if (Effects && Effects->IsCueLoaded(HitNiagaraId))
			{
				OnProjectileHitNiagara.ExecuteIfBound(HitNiagaraId.PrimaryAssetName, ImpactLocation);
			}
		}
	}
	ReturnToPool(ImpactGeneration);
}

void ABaseProjectile::CaptureDefaultPresentation()
{
	if (bDefaultPresentationCaptured)
	{
		return;
	}
	bDefaultPresentationCaptured = true;
	DefaultStaticMesh = ProjectileMesh ? ProjectileMesh->GetStaticMesh() : nullptr;
	DefaultTravelNiagara = NiagaraComp ? NiagaraComp->GetAsset() : nullptr;
	DefaultTravelSound = AudioComp ? AudioComp->Sound : nullptr;
	DefaultNiagaraRelativeLocation = NiagaraComp ? NiagaraComp->GetRelativeLocation() : FVector::ZeroVector;
	DefaultNiagaraRelativeScale = NiagaraComp ? NiagaraComp->GetRelativeScale3D() : FVector::OneVector;
	DefaultAudioVolumeMultiplier = AudioComp ? AudioComp->VolumeMultiplier : 1.0f;
	DefaultAudioPitchMultiplier = AudioComp ? AudioComp->PitchMultiplier : 1.0f;
}

void ABaseProjectile::RestoreDefaultPresentation()
{
	ActiveHitCueOverride.Reset();
	bHasActiveHitCueOverride = false;
	if (!bDefaultPresentationCaptured)
	{
		return;
	}
	if (ProjectileMesh && ProjectileMesh->GetStaticMesh() != DefaultStaticMesh)
	{
		ProjectileMesh->SetStaticMesh(DefaultStaticMesh);
	}
	if (NiagaraComp)
	{
		if (NiagaraComp->GetAsset() != DefaultTravelNiagara)
		{
			NiagaraComp->SetAsset(DefaultTravelNiagara);
		}
		NiagaraComp->SetRelativeLocation(DefaultNiagaraRelativeLocation);
		NiagaraComp->SetRelativeScale3D(DefaultNiagaraRelativeScale);
	}
	if (AudioComp)
	{
		if (AudioComp->Sound != DefaultTravelSound)
		{
			AudioComp->SetSound(DefaultTravelSound);
		}
		AudioComp->SetVolumeMultiplier(DefaultAudioVolumeMultiplier);
		AudioComp->SetPitchMultiplier(DefaultAudioPitchMultiplier);
	}
}

void ABaseProjectile::ApplyTravelCue(const FPresentationCue& TravelCue, bool bApplyEmptyAssets)
{
	CaptureDefaultPresentation();
	UEffectSubsystem::ApplyCueToComponents(TravelCue, NiagaraComp, AudioComp, bApplyEmptyAssets);
}

void ABaseProjectile::ApplyPresentationOverrides(const FProjectilePresentationOverrides& Overrides)
{
	CaptureDefaultPresentation();
	if (UStaticMesh* Mesh = Overrides.MeshOverride.Get(); IsValid(Mesh) && ProjectileMesh)
	{
		ProjectileMesh->SetStaticMesh(Mesh);
	}
	ApplyTravelCue(Overrides.TravelCueOverride, false);
	ApplyHitCueOverride(Overrides.HitCueOverride);
}

void ABaseProjectile::ApplyHitCueOverride(const FPresentationCue& HitCue)
{
	ActiveHitCueOverride = HitCue;
	bHasActiveHitCueOverride = HitCue.HasAnyAsset();
}

void ABaseProjectile::ApplyHitPresentationOverrides(UNiagaraSystem* HitNiagara, USoundBase* HitSound)
{
	FPresentationCue Cue;
	Cue.Niagara = IsValid(HitNiagara) ? HitNiagara : nullptr;
	Cue.Sound = IsValid(HitSound) ? HitSound : nullptr;
	ApplyHitCueOverride(Cue);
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
	const FCombatAttackSpec& AttackSpec = AttackInfo.AttackSpec;
	const ECombatSide TargetSide = ICombatReceiver::GetSide(AttackSpec.DamageContext.Target.Actor.Get());
	const ECombatSide SourceSide = AttackSpec.DamageContext.GetSourceSide();
	const float Damage = AttackSpec.DamageBeforeTargetModifiers;
	if (!bProjectileActive || !bImpactHandled || IsActorBeingDestroyed() || CurrentAttackInfo.AttackSpec.AttackInstanceId.IsValid()
		|| TargetSide == ECombatSide::Unspecified || TargetSide == SourceSide
		|| !AttackSpec.RootAttackId.IsValid() || !AttackSpec.DamageContext.Target.IsCurrent() || !FMath::IsFinite(Damage) || Damage <= 0.f
		|| Direction.ContainsNaN() || Direction.IsNearlyZero() || !FMath::IsFinite(ProjectileData.ProjectileSpeed) || ProjectileData.ProjectileSpeed <= 0.f
		|| !FMath::IsFinite(ProjectileData.ProjectileSize) || ProjectileData.ProjectileSize <= 0.f
		|| !FMath::IsFinite(ProjectileLifespan) || ProjectileLifespan <= 0.f)
	{
		UE_LOG(LogBaseProjectile, Warning, TEXT("[ABaseProjectile] [P07][M01] 발사 입력 거부 탄=%s 루트=%s"),
			*GetName(), *AttackSpec.RootAttackId.ToString());
		return false;
	}
	// 발사체별 공격 인스턴스 확정 및 콜백 전 로그 입력 보존
	const FGuid RootAttackId = AttackSpec.RootAttackId;
	const FGuid AttackInstanceId = FGuid::NewGuid();
	const FGameplayTag Element = AttackInfo.ElementTag;
	CurrentAttackInfo = AttackInfo;
	CurrentAttackInfo.AttackSpec.DamageContext.SourceSide = SourceSide;
	CurrentAttackInfo.AttackSpec.AttackInstanceId = AttackInstanceId;
	ProjectileDamage = Damage;
	bImpactHandled = false;
	const uint32 FireGeneration = ActivationGeneration;
	ProjectileMovementComp->SetUpdatedComponent(SphereComp);
	ProjectileMovementComp->Velocity = Direction.GetSafeNormal() * ProjectileData.ProjectileSpeed;
	if (AActor* Source = AttackSpec.DamageContext.SourceActor.Get())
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
	if (UEffectSubsystem::AreCombatCuesEnabled(GetWorld()))
	{
		NiagaraComp->ResetSystem();
		NiagaraComp->Activate();
		AudioComp->Play();
	}
	UE_LOG(LogBaseProjectile, Display, TEXT("[ABaseProjectile] [P07][M01] 발사 완료 탄=%s 탄세대=%u 루트=%s 공격인스턴스=%s 속성=%s 피해=%.2f"),
		*GetName(), FireGeneration, *RootAttackId.ToString(), *AttackInstanceId.ToString(), *Element.ToString(), Damage);
	return true;
}
