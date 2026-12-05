/**
 * @file PetCombatComponent.cpp
 * @brief 펫의 무기 공격과 액티브 스킬의 시전 및 효과 수명을 관리합니다.
 */
#include "Component/PetCombatComponent.h"
#include "Combat/CombatHitResolver.h"
#include "Combat/PetActiveSkillAssetPreloader.h"
#include "Combat/PetSkillHealingAreaActor.h"
#include "Combat/PetSkillProjectile.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Components/CapsuleComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetStatComponent.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Character/Player/PlayerCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Combat/RootAttackRuntimeState.h"
#include "Combat/WeaponEffectAssetPreloader.h"

#include "Subsystem/EffectSubsystem.h"
#include "Subsystem/ObjectPoolSubsystem.h"

#include "Interface/PetStatProviderInterface.h"
#include "Interface/PetItemProviderInterface.h"

#include "Data/CombatTypes.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"

#include "Item/Weapon/BaseWeapon.h"
#include "Item/Projectile/BaseProjectile.h"
#include "UObject/PrimaryAssetId.h"

#include "TimerManager.h"
#include "AIController.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "VisualLogger/VisualLogger.h"

UPetCombatComponent::UPetCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}


void UPetCombatComponent::BeginPlay()
{
	Super::BeginPlay();

	UWorld* World = GetWorld();
	check(World);
	UEffectSubsystem* EffectSubsystem = GetWorld()->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

	// 사용하는 Asset Preload
	FPrimaryAssetType SoundIdType(FName(TEXT("SoundDataAsset")));
	FPrimaryAssetType NiagaraType(FName(TEXT("NiagaraDataAsset")));

	FPrimaryAssetId AttackSoundPrimaryId(SoundIdType, AttackSoundId.PrimaryAssetName);
	FPrimaryAssetId AttackNiagaraPrimaryId(NiagaraType, AttackNiagaraId.PrimaryAssetName);

	EffectSubsystem->PreloadEffectAssets(AttackSoundPrimaryId);
	EffectSubsystem->PreloadEffectAssets(AttackNiagaraPrimaryId);

	SoundDelegate.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnSoundAtLocation);
	NiagaraDelegate.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnNiagaraAtLocation);

	//InitializeWeaponPool();
}

void UPetCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownCombat();
    if (UWorld* World = GetWorld())
    {
        if (UEffectSubsystem* EffectSubsystem = GetWorld()->GetSubsystem<UEffectSubsystem>())
        {
            // 사용하는 Asset Unload
            FPrimaryAssetType SoundIdType(FName(TEXT("SoundDataAsset")));
            FPrimaryAssetType NiagaraType(FName(TEXT("NiagaraDataAsset")));

            FPrimaryAssetId AttackSoundPrimaryId(SoundIdType, AttackSoundId.PrimaryAssetName);
            FPrimaryAssetId AttackNiagaraPrimaryId(NiagaraType, AttackNiagaraId.PrimaryAssetName);

            EffectSubsystem->UnloadEffectAssets(AttackSoundPrimaryId);
            EffectSubsystem->UnloadEffectAssets(AttackNiagaraPrimaryId);
        }

        // 타이머 반드시 정리 — 누락 시 컴포넌트 파괴 후 콜백이 실행되어 크래시 발생
        World->GetTimerManager().ClearTimer(AttackTimerHandle);
    }


	Super::EndPlay(EndPlayReason);
}


void UPetCombatComponent::InitializeDefaultWeapon(const FWeaponItemDataRow& WeaponItemDataRow)
{
	TryInitializeDefaultWeapon(WeaponItemDataRow);
}

bool UPetCombatComponent::TryInitializeDefaultWeapon(const FWeaponItemDataRow& WeaponItemDataRow)
{
	ABaseWeapon* Candidate = PrepareWeapon(WeaponItemDataRow);
	if (!IsValid(Candidate))
	{
		return false;
	}
	CommitPreparedWeapon(Candidate);
	return DefaultWeaponClassTest == Candidate;
}

ABaseWeapon* UPetCombatComponent::PrepareWeapon(const FWeaponItemDataRow& Row,
	TSharedPtr<const FWeaponEffectAssetLease> Lease)
{
	if (bShuttingDown || IsValid(PreparedWeapon) || !GetWorld() || !IsValid(GetOwner()) || GetOwner()->IsActorBeingDestroyed())
	{
		return nullptr;
	}
	const UPetWeaponItemDataAsset* Data = Lease
		? Lease->GetWeapon()
		: Row.WeaponItemDataAsset.LoadSynchronous();
	if (Lease && Lease->GetWeaponPath() != Row.WeaponItemDataAsset.ToSoftObjectPath())
	{
		return nullptr;
	}
	if (!IsValid(Data) || !Data->WeaponClass || Data->WeaponClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogTemp, Warning, TEXT("[UPetCombatComponent] [P02][PrepareWeapon] 데이터 거부 Pet=%s 행=%s 기존무기=%s"),
			*GetNameSafe(GetOwner()), *Row.ItemID.ToString(), *GetNameSafe(DefaultWeaponClassTest.Get()));
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.Owner = GetOwner();
	Params.Instigator = Cast<APawn>(GetOwner());
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ABaseWeapon* Candidate = GetWorld()->SpawnActor<ABaseWeapon>(Data->WeaponClass, FTransform::Identity, Params);
	PreparedWeapon = Candidate;
	if (!IsValid(Candidate) || !(Lease ? Candidate->TryInitializePreparedWeapon(Lease) : Candidate->TryInitializeWeapon(*Data)) || !IsValid(Candidate)
		|| Candidate->IsActorBeingDestroyed() || !IsValid(GetOwner()) || GetOwner()->IsActorBeingDestroyed()
		|| !Candidate->AttachToActor(GetOwner(), FAttachmentTransformRules::KeepRelativeTransform))
	{
		if (IsValid(Candidate))
		{
			Candidate->Destroy();
		}
		PreparedWeapon = nullptr;
		UE_LOG(LogTemp, Warning, TEXT("[UPetCombatComponent] [P02][PrepareWeapon] 후보 회수 Pet=%s 행=%s 기존무기=%s"),
			*GetNameSafe(GetOwner()), *Row.ItemID.ToString(), *GetNameSafe(DefaultWeaponClassTest.Get()));
		return nullptr;
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P02][PrepareWeapon] 준비 완료 Pet=%s 후보=%s 기존무기=%s"),
		*GetNameSafe(GetOwner()), *Candidate->GetName(), *GetNameSafe(DefaultWeaponClassTest.Get()));
	return Candidate;
}

void UPetCombatComponent::CommitPreparedWeapon(ABaseWeapon* PreparedWeaponActor)
{
	if (bShuttingDown || !IsValid(PreparedWeaponActor) || PreparedWeaponActor->IsActorBeingDestroyed()
		|| PreparedWeapon != PreparedWeaponActor || !IsValid(GetOwner()) || GetOwner()->IsActorBeingDestroyed()
		|| PreparedWeaponActor->GetOwner() != GetOwner())
	{
		return;
	}

	ABaseWeapon* Previous = DefaultWeaponClassTest.Get();
	const FString PreviousName = GetNameSafe(Previous);
	StopAttack();
	DefaultWeaponClassTest = PreparedWeaponActor;
	PreparedWeapon = nullptr;
	if (IsValid(Previous))
	{
		Previous->Destroy();
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P02][CommitPreparedWeapon] 장착 확정 Pet=%s 이전=%s 현재=%s"),
		*GetNameSafe(GetOwner()), *PreviousName, *GetNameSafe(DefaultWeaponClassTest.Get()));
	if (CurrentTarget.IsValid())
	{
		StartAttack();
	}
}

void UPetCombatComponent::DiscardPreparedWeapon(ABaseWeapon* PreparedWeaponActor)
{
	if (!PreparedWeaponActor || PreparedWeapon.Get() != PreparedWeaponActor)
	{
		return;
	}

	// 장착 무기와 분리된 후보만 회수
	const FString CandidateName = GetNameSafe(PreparedWeaponActor);
	PreparedWeapon = nullptr;
	if (IsValid(PreparedWeaponActor) && !PreparedWeaponActor->IsActorBeingDestroyed())
	{
		PreparedWeaponActor->Destroy();
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P06][DiscardPreparedWeapon] 배치 실패 후보 회수 Pet=%s 후보=%s 장착=%s"),
		*GetNameSafe(GetOwner()), *CandidateName, *GetNameSafe(DefaultWeaponClassTest.Get()));
}

void UPetCombatComponent::UnequipWeapon()
{
	ClearAttackTarget();
	ABaseWeapon* Previous = DefaultWeaponClassTest.Get();
	DefaultWeaponClassTest = nullptr;
	if (IsValid(Previous))
	{
		Previous->Destroy();
	}
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P02][UnequipWeapon] 무기 해제 Pet=%s"), *GetNameSafe(GetOwner()));
}


void UPetCombatComponent::ShutdownCombat()
{
	if (bShuttingDown)
	{
		return;
	}
	bShuttingDown = true;
	CancelActiveSkill();
	ClearActiveSkillEffects();
	RefreshActiveSkillLoad();
	ClearAttackTarget();
	const FString WeaponName = GetNameSafe(DefaultWeaponClassTest.Get());
	if (IsValid(DefaultWeaponClassTest))
	{
		DefaultWeaponClassTest->Destroy();
	}
	DefaultWeaponClassTest = nullptr;
	if (IsValid(PreparedWeapon))
	{
		PreparedWeapon->Destroy();
	}
	PreparedWeapon = nullptr;
	StatProvider = nullptr;
	ItemProvider = nullptr;
	SoundDelegate.Unbind();
	NiagaraDelegate.Unbind();
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P01][ShutdownCombat] 종료 정리 Pet=%s 이전무기=%s 무기잔류=%d 타이머잔류=%d 대상잔류=%d"),
		*GetNameSafe(GetOwner()), *WeaponName, IsValid(DefaultWeaponClassTest),
		GetWorld() && GetWorld()->GetTimerManager().TimerExists(AttackTimerHandle), CurrentTarget.IsValid());
}



void UPetCombatComponent::InitializeActiveSkill(TSoftObjectPtr<UPetActiveSkillDataAsset> Skill)
{
	DefaultActiveSkill = MoveTemp(Skill);
	DefaultActiveSkillId = NAME_None;
	RefreshActiveSkillLoad();
}

void UPetCombatComponent::SetActiveSkillOverride(TSoftObjectPtr<UPetActiveSkillDataAsset> Skill, FName SourceId)
{
	if (ActiveSkillOverride == Skill && ActiveSkillOverrideSource == SourceId)
	{
		return;
	}
	ActiveSkillOverride = MoveTemp(Skill);
	ActiveSkillOverrideSource = SourceId;
	RefreshActiveSkillLoad();
}

void UPetCombatComponent::RefreshActiveSkillLoad()
{
	// 이전 후보의 로드 결과 무효화
	const uint32 Generation = ++ActiveSkillLoadGeneration;
	if (ActiveSkillLoadRequest)
	{
		ActiveSkillLoadRequest->Cancel();
		ActiveSkillLoadRequest.Reset();
	}
	const bool bUseOverride = !ActiveSkillOverride.IsNull() && (DefaultActiveSkill.IsNull() || !DefaultActiveSkillId.IsNone());
	const auto Candidate = bUseOverride ? ActiveSkillOverride : DefaultActiveSkill;
	const FName Source = bUseOverride ? ActiveSkillOverrideSource : NAME_None;
	if (bShuttingDown || Candidate.IsNull())
	{
		EffectiveActiveSkill = nullptr;
		EffectiveActiveSkillLease.Reset();
		EffectiveActiveSkillSource = NAME_None;
		bActiveSkillLoadFailed = false;
		return;
	}
	if (Candidate.Get() && Candidate.Get() == EffectiveActiveSkill && EffectiveActiveSkillLease)
	{
		EffectiveActiveSkillSource = Source;
		bActiveSkillLoadFailed = false;
		return;
	}

	// 로딩 중에는 직전 시전을 보존하고 신규 시전은 후보 준비 후 허용
	const TWeakObjectPtr<UPetCombatComponent> WeakThis(this);
	bActiveSkillLoadFailed = false;
	ActiveSkillLoadRequest = FPetActiveSkillAssetPreloader::Request(Candidate.ToSoftObjectPath(),
		[WeakThis, Generation, Candidate, Source, bUseOverride](
			TSharedPtr<const FPetActiveSkillAssetLease> Lease, FString Error)
		{
			UPetCombatComponent* Combat = WeakThis.Get();
			if (!Combat || Combat->bShuttingDown || Generation != Combat->ActiveSkillLoadGeneration)
			{
				return;
			}
			Combat->ActiveSkillLoadRequest.Reset();
			if (Lease && Candidate.Get())
			{
				Combat->EffectiveActiveSkill = Candidate.Get();
				Combat->EffectiveActiveSkillLease = MoveTemp(Lease);
				Combat->EffectiveActiveSkillSource = Source;
				if (!bUseOverride)
				{
					const bool bFirstDefault = Combat->DefaultActiveSkillId.IsNone();
					Combat->DefaultActiveSkillId = Candidate->SkillId;
					const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(Combat->GetOwner());
					if (UPetItemComponent* Items = Pet ? Pet->GetItemComponent() : nullptr)
					{
						Items->RefreshActiveSkillOverride();
					}
					if (bFirstDefault && !Combat->ActiveSkillLoadRequest && !Combat->ActiveSkillOverride.IsNull())
					{
						Combat->RefreshActiveSkillLoad();
					}
				}
				return;
			}
			Combat->EffectiveActiveSkill = nullptr;
			Combat->EffectiveActiveSkillLease.Reset();
			Combat->EffectiveActiveSkillSource = NAME_None;
			Combat->bActiveSkillLoadFailed = true;
			UE_LOG(LogTemp, Warning, TEXT("[UPetCombatComponent] 액티브 스킬 준비 실패 경로=%s 이유=%s"),
				*Candidate.ToString(), *Error);
			if (bUseOverride && !Combat->DefaultActiveSkill.IsNull())
			{
				// 같은 실패 후보를 재요청하지 않고 기본 스킬만 준비
				const auto Rejected = Combat->ActiveSkillOverride;
				const FName RejectedSource = Combat->ActiveSkillOverrideSource;
				Combat->ActiveSkillOverride.Reset();
				Combat->RefreshActiveSkillLoad();
				Combat->ActiveSkillOverride = Rejected;
				Combat->ActiveSkillOverrideSource = RejectedSource;
			}
		});
}

bool UPetCombatComponent::IsActiveSkillTargetEligible(
	const UPetActiveSkillDataAsset& Skill, const FCombatTargetRef& Target, bool bLogChecks) const
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	const ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Target.Actor.Get());
	const bool bValidEnemy = Target.IsCurrent() && IsValid(Enemy) && !Enemy->IsActorBeingDestroyed()
		&& Enemy->IsCombatReady() && Enemy->CanBeDamaged() && Enemy->GetWorld() == GetWorld();
	const FInstancedStruct& Effect = Skill.Effects[0];
	if (Skill.Target == EPetActiveSkillTarget::Enemy)
	{
		return bValidEnemy
			&& FVector::DistSquared(Pet->GetActorLocation(), Enemy->GetActorLocation()) <= FMath::Square(Skill.CastRangeCm);
	}
	if (Skill.Target != EPetActiveSkillTarget::Self)
	{
		return false;
	}
	if (const auto* Healing = Effect.GetPtr<FPetSkillHealingAreaEffect>())
	{
		// AI Controller의 Actor Owner와 별개인 추적 플레이어 조회
		const APawn* FollowTarget = Pet->GetFollowPawn();
		const APlayerCharacter* Player = Cast<APlayerCharacter>(FollowTarget);
		const UPetManagerComponent* Manager = IsValid(Player) ? Player->GetPetManagerComp() : nullptr;
		if (!IsValid(Manager) || !Manager->GetPetList().Contains(Pet))
		{
			if (bLogChecks)
			{
				UE_VLOG(Pet, LogTemp, Log, TEXT("[UPetCombatComponent] 회복 대상 평가 생략 추적대상=%s 펫 매니저=%d"),
					*GetNameSafe(FollowTarget), IsValid(Manager));
			}
			return false;
		}

		// 소유 펫의 부상 여부와 사거리 평가
		if (bLogChecks)
		{
			UE_VLOG(Pet, LogTemp, Log, TEXT("[UPetCombatComponent] 회복 대상 평가 추적대상=%s 소유펫=%d 반경=%.1f cm"),
				*GetNameSafe(FollowTarget), Manager->GetPetList().Num(), Healing->RadiusCm);
		}
		return Manager->GetPetList().ContainsByPredicate([Pet, Player, Healing, bLogChecks](const APetCompanionCharacter* Ally)
		{
			const UPetStatComponent* Stats = IsValid(Ally) ? Ally->GetStatComponent() : nullptr;
			const bool bCanCheckHealth = Stats && Ally->IsPetAlive() && Ally->GetFollowPawn() == Player;
			const float CurrentHealth = bCanCheckHealth ? Stats->GetCurrentHealth() : 0.f;
			const float MaxHealth = bCanCheckHealth ? Stats->GetFinalStat(EPetStatType::MaxHealth) : 0.f;
			const bool bEligible = bCanCheckHealth && CurrentHealth < MaxHealth
				&& FVector::DistSquared(Pet->GetActorLocation(), Ally->GetActorLocation()) <= FMath::Square(Healing->RadiusCm);

			if (bLogChecks)
			{
				UE_VLOG(Pet, LogTemp, Log, TEXT("[UPetCombatComponent] 회복 대상 판정 아군=%s 체력조회=%d HP=%.2f/%.2f 거리=%.1f cm 적합=%d"),
					*GetNameSafe(Ally), bCanCheckHealth, CurrentHealth, MaxHealth,
					IsValid(Ally) ? FVector::Dist(Pet->GetActorLocation(), Ally->GetActorLocation()) : -1.0, bEligible);
			}
			return bEligible;
		});
	}
	if (!bValidEnemy)
	{
		return false;
	}
	if (const auto* Area = Effect.GetPtr<FPetSkillAreaDamageEffect>())
	{
		return FVector::DistSquared(Pet->GetActorLocation(), Enemy->GetActorLocation()) <= FMath::Square(Area->RadiusCm);
	}
	return true;
}

bool UPetCombatComponent::CanUseActiveSkill(const FCombatTargetRef& Target) const
{
	return EvaluateActiveSkillUse(Target, true);
}

bool UPetCombatComponent::EvaluateActiveSkillUse(const FCombatTargetRef& Target, bool bLogChecks) const
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	const UWorld* World = GetWorld();
	const bool bCanUse = World && !World->bIsTearingDown && !bShuttingDown && Pet && Pet->HasAuthority() && Pet->IsPetReady()
		&& Pet->IsPetAlive() && EffectiveActiveSkill && EffectiveActiveSkillLease && !ActiveSkillLoadRequest
		&& !ActiveSkillCast.IsSet() && World->GetTimeSeconds() >= ActiveSkillReadyAt
		&& !ActiveTimedSkillEffects.ContainsByPredicate([this, World](const FTimedSkillEffect& Entry)
		{
			return Entry.SkillId == EffectiveActiveSkill->SkillId && Entry.ExpiresAt > World->GetTimeSeconds();
		})
		&& IsActiveSkillTargetEligible(*EffectiveActiveSkill, Target, bLogChecks);

	// 스킬 준비와 시전 가능 상태 기록
	if (bLogChecks)
	{
		UE_VLOG(GetOwner(), LogTemp, Log,
			TEXT("[UPetCombatComponent] 시전 가능 판정 유효스킬=%s 기본경로=%s 로딩=%d 로드실패=%d 리소스준비=%d 시전중=%d 남은쿨다운=%.2f초 권한=%d 펫준비=%d 생존=%d 종료중=%d 승인=%d"),
			*GetNameSafe(EffectiveActiveSkill.Get()), *DefaultActiveSkill.ToString(), ActiveSkillLoadRequest.IsValid(), bActiveSkillLoadFailed,
			EffectiveActiveSkillLease.IsValid(), ActiveSkillCast.IsSet(), GetActiveSkillCooldownRemaining(),
			Pet && Pet->HasAuthority(), Pet && Pet->IsPetReady(), Pet && Pet->IsPetAlive(), bShuttingDown || !World || World->bIsTearingDown, bCanUse);
	}
	return bCanUse;
}

bool UPetCombatComponent::TryUseActiveSkill(const FCombatTargetRef& Target)
{
	if (!CanUseActiveSkill(Target))
	{
		return false;
	}

	// 승인 시점의 스킬과 적중 보정 정책을 고정
	const APetCompanionCharacter* Pet = CastChecked<APetCompanionCharacter>(GetOwner());
	const UPetActiveSkillDataAsset* Skill = EffectiveActiveSkill;
	FActiveSkillCast& CastState = ActiveSkillCast.Emplace();
	CastState.Skill = EffectiveActiveSkill;
	CastState.AssetLease = EffectiveActiveSkillLease;
	CastState.Target = Target;
	FCombatAttackSpec& Attack = CastState.AttackSpec;
	Attack.RootAttackId = FGuid::NewGuid();
	Attack.ProcAttackScopeId = Attack.RootAttackId;
	Attack.CascadeId = FGuid::NewGuid();
	Attack.EffectOwnerId = FSoftObjectPath(Skill);
	Attack.ActiveSkillAssetLease = CastState.AssetLease;
	Attack.bGuaranteeEligibleHitEffects = HasGuaranteedHitEffects();
	Attack.DamageContext.SourceActor = GetOwner();
	Attack.DamageContext.SourceController = Pet->GetController();
	Attack.DamageContext.SourcePetInstanceId = Pet->GetPetInstanceId();
	Attack.DamageContext.SourcePetRowName = Pet->GetPetRowName();
	Attack.DamageContext.Target = Target;
	Attack.DamageContext.Origin = ECombatAttackOrigin::Direct;

	const FInstancedStruct& Effect = Skill->Effects[0];
	const auto* Projectile = Effect.GetPtr<FPetSkillProjectileEffect>();
	const auto* Area = Effect.GetPtr<FPetSkillAreaDamageEffect>();
	if (Projectile || Area)
	{
		Attack.DamageBeforeTargetModifiers = Projectile ? Projectile->Damage : Area->Damage;
		Attack.DamageContext.Element = Projectile ? Projectile->ElementTag : Area->ElementTag;
		Attack.OnHitEffects = Projectile ? Projectile->OnHitEffects : Area->OnHitEffects;
	}
	ActiveSkillReadyAt = GetWorld()->GetTimeSeconds() + Skill->CooldownSeconds;
	const uint32 Generation = ++ActiveSkillCastGeneration;
	StopAttack();
	if (Skill->CastSeconds > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(ActiveSkillCastTimer,
			FTimerDelegate::CreateUObject(this, &UPetCombatComponent::CompleteActiveSkillCast, Generation),
			Skill->CastSeconds, false);
	}
	else
	{
		CompleteActiveSkillCast(Generation);
	}
	return true;
}

void UPetCombatComponent::CompleteActiveSkillCast(uint32 ExpectedGeneration)
{
	if (!ActiveSkillCast.IsSet() || ExpectedGeneration != ActiveSkillCastGeneration)
	{
		UE_VLOG(GetOwner(), LogTemp, Log, TEXT("[UPetCombatComponent] 시전 완료 생략 시전중=%d 예상세대=%u 현재세대=%u"),
			ActiveSkillCast.IsSet(), ExpectedGeneration, ActiveSkillCastGeneration);
		return;
	}

	FActiveSkillCast CastState = MoveTemp(ActiveSkillCast.GetValue());
	ActiveSkillCast.Reset();
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	UWorld* World = GetWorld();
	const UPetActiveSkillDataAsset* Skill = CastState.Skill.Get();
	if (!World || World->bIsTearingDown || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !Skill
		|| bShuttingDown || !IsActiveSkillTargetEligible(*Skill, CastState.Target))
	{
		UE_VLOG(GetOwner(), LogTemp, Log, TEXT("[UPetCombatComponent] 시전 완료 재검사 실패 스킬=%s 월드유효=%d 펫준비=%d 생존=%d 종료중=%d"),
			*GetNameSafe(Skill), World && !World->bIsTearingDown, Pet && Pet->IsPetReady(), Pet && Pet->IsPetAlive(), bShuttingDown);
		StartAttack();
		return;
	}

	// 준비된 효과별 실행과 실패 회수
	const FInstancedStruct& Entry = Skill->Effects[0];
	const FPetActiveSkillEffect* Effect = Entry.GetPtr<FPetActiveSkillEffect>();
	const FVector Origin = Pet->GetActorLocation();
	bool bSucceeded = true;
	if (const auto* Projectile = Entry.GetPtr<FPetSkillProjectileEffect>())
	{
		bool bProjectileFired = false;
		UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
		UClass* ProjectileClass = Projectile->ProjectileClass.Get();
		if (Pool && ProjectileClass)
		{
			Pool->InitializePoolForClass(ProjectileClass, 1);
			AActor* Pooled = Pool->RequestPoolActor(ProjectileClass);
			if (auto* Actor = Cast<APetSkillProjectile>(Pooled))
			{
				const FVector Direction = (CastState.Target.Actor->GetActorLocation() - Origin).GetSafeNormal();
				Actor->SetOwner(Pet);
				Actor->SetInstigator(Pet);
				Actor->SetActorLocationAndRotation(Origin, Direction.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
				Actor->SetActorScale3D(FVector(Projectile->ProjectileData.ProjectileSize));
				FPetAttackInfo Info;
				Info.AttackSpec = CastState.AttackSpec;
				Info.ElementTag = Info.AttackSpec.DamageContext.Element;
				Info.RuntimeState = MakeShared<FRootAttackRuntimeState>(
					Info.AttackSpec.CascadeId, FMath::Rand(), FCombatCascadeLimits{});
				bProjectileFired = Actor->TryFireSkillProjectile(*Projectile, Info, Direction);
			}
			if (!bProjectileFired)
			{
				Pool->ReturnPoolActor(Pooled);
			}
			Pool->RemovePoolActor(ProjectileClass);
		}
		StartAttack();
		return;
	}
	if (const auto* AreaDamage = Entry.GetPtr<FPetSkillAreaDamageEffect>())
	{
		CastState.AttackSpec.DamageContext.Origin = ECombatAttackOrigin::Area;
		CastState.AttackSpec.AttackInstanceId = FGuid::NewGuid();
		FWeaponEffectExecutor::ExecuteSkillAreaHit(*World, *Pet, Origin, AreaDamage->RadiusCm, CastState.AttackSpec);
	}
	else if (const auto* Healing = Entry.GetPtr<FPetSkillHealingAreaEffect>())
	{
		const FVector Floor = Origin - FVector(0.f, 0.f, Pet->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		APetSkillHealingAreaActor* Area = World->SpawnActor<APetSkillHealingAreaActor>();
		const bool bAreaInitialized = Area && Area->InitializeArea(*Pet, Floor, *Healing, CastState.AssetLease);
		UE_VLOG(Pet, LogTemp, Log, TEXT("[UPetCombatComponent] 회복 장판 생성 결과 스킬=%s 장판=%s 리소스준비=%d 초기화=%d"),
			*Skill->SkillId.ToString(), *GetNameSafe(Area), CastState.AssetLease.IsValid(), bAreaInitialized);
		if (bAreaInitialized)
		{
			if (APetSkillHealingAreaActor* Previous = ActiveHealingArea.Get())
			{
				Previous->StopArea();
			}
			ActiveHealingArea = Area;
		}
		else if (Area)
		{
			Area->StopArea();
		}
		bSucceeded = false; // 회복 장판이 자체 월드 연출을 관리
	}
	else
	{
		const auto* Modifier = Entry.GetPtr<FPetSkillSelfStatEffect>();
		const auto* Guaranteed = Entry.GetPtr<FPetSkillGuaranteedHitEffects>();
		UPetStatComponent* Stats = Pet->GetStatComponent();
		if ((!Modifier && !Guaranteed) || (Modifier && (!Stats || Stats->IsApplyingModifiers())))
		{
			StartAttack();
			return;
		}
		FTimedSkillEffect& Timed = ActiveTimedSkillEffects.AddDefaulted_GetRef();
		Timed.SkillId = Skill->SkillId;
		Timed.SourceId = FGuid::NewGuid();
		const float Duration = Modifier ? Modifier->DurationSeconds : Guaranteed->DurationSeconds;
		Timed.ExpiresAt = World->GetTimeSeconds() + Duration;
		Timed.bGuaranteesHitEffects = Guaranteed != nullptr;
		const FGuid SourceId = Timed.SourceId;
		World->GetTimerManager().SetTimer(Timed.Timer,
			FTimerDelegate::CreateUObject(this, &UPetCombatComponent::ExpireTimedSkillEffect, Skill->SkillId, SourceId),
			Duration, false);
		if (Modifier)
		{
			Stats->ReplaceModifiersForSource(SourceId, Modifier->Modifiers);
		}
	}

	if (bSucceeded && !World->bIsTearingDown && IsValid(Pet) && !Pet->IsActorBeingDestroyed())
	{
		if (UNiagaraSystem* Niagara = Effect->Niagara.Get())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Niagara, Origin);
		}
		if (USoundBase* Sound = Effect->Sound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(Pet, Sound, Origin);
		}
	}
	StartAttack();
}

void UPetCombatComponent::CancelActiveSkill()
{
	if (!ActiveSkillCast.IsSet())
	{
		return;
	}
	++ActiveSkillCastGeneration;
	ActiveSkillCast.Reset();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ActiveSkillCastTimer);
	}
	StartAttack();
}

void UPetCombatComponent::ExpireTimedSkillEffect(FName SkillId, FGuid SourceId)
{
	const int32 Index = ActiveTimedSkillEffects.IndexOfByPredicate([SkillId, SourceId](const FTimedSkillEffect& Timed)
	{
		return Timed.SkillId == SkillId && Timed.SourceId == SourceId;
	});
	if (Index != INDEX_NONE)
	{
		const bool bStatModifier = !ActiveTimedSkillEffects[Index].bGuaranteesHitEffects;
		ActiveTimedSkillEffects.RemoveAtSwap(Index);
		APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
		if (UPetStatComponent* Stats = Pet && bStatModifier ? Pet->GetStatComponent() : nullptr)
		{
			Stats->RemoveModifiersForSource(SourceId);
		}
	}
}

void UPetCombatComponent::ClearActiveSkillEffects()
{
	if (APetSkillHealingAreaActor* Area = ActiveHealingArea.Get())
	{
		ActiveHealingArea.Reset();
		Area->StopArea();
	}
	while (!ActiveTimedSkillEffects.IsEmpty())
	{
		FTimedSkillEffect Timed = ActiveTimedSkillEffects.Last();
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(Timed.Timer);
		}
		ExpireTimedSkillEffect(Timed.SkillId, Timed.SourceId);
	}
}

bool UPetCombatComponent::HasGuaranteedHitEffects() const
{
	const UWorld* World = GetWorld();
	return World && ActiveTimedSkillEffects.ContainsByPredicate([World](const FTimedSkillEffect& Timed)
	{
		return Timed.bGuaranteesHitEffects && Timed.ExpiresAt > World->GetTimeSeconds();
	});
}

float UPetCombatComponent::GetActiveSkillCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	return World ? static_cast<float>(FMath::Max(0.0, ActiveSkillReadyAt - World->GetTimeSeconds())) : 0.f;
}

FName UPetCombatComponent::GetDefaultActiveSkillId() const
{
	return DefaultActiveSkillId;
}

FPetActiveSkillDebugInfo UPetCombatComponent::GetActiveSkillDebugInfo() const
{
	FPetActiveSkillDebugInfo Info;
	Info.DefaultSkillId = GetDefaultActiveSkillId();
	if (const UPetActiveSkillDataAsset* Skill = EffectiveActiveSkill)
	{
		Info.SkillId = Skill->SkillId;
		Info.SourceId = EffectiveActiveSkillSource;
		Info.DisplayName = Skill->DisplayName;
		Info.RangeCm = Skill->CastRangeCm;
		Info.CooldownSeconds = Skill->CooldownSeconds;
		if (const auto* Area = Skill->Effects[0].GetPtr<FPetSkillAreaDamageEffect>())
		{
			Info.RadiusCm = Area->RadiusCm;
		}
		else if (const auto* Healing = Skill->Effects[0].GetPtr<FPetSkillHealingAreaEffect>())
		{
			Info.RadiusCm = Healing->RadiusCm;
		}
	}
	if (const UWorld* World = GetWorld())
	{
		if (ActiveSkillCast.IsSet() && ActiveSkillCast->Skill.IsValid())
		{
			Info.CastingSkillId = ActiveSkillCast->Skill->SkillId;
			Info.CastRemaining = FMath::Max(0.f, World->GetTimerManager().GetTimerRemaining(ActiveSkillCastTimer));
		}
		for (const FTimedSkillEffect& Timed : ActiveTimedSkillEffects)
		{
			Info.TimedEffects.Emplace(Timed.SkillId, static_cast<float>(FMath::Max(0.0, Timed.ExpiresAt - World->GetTimeSeconds())));
		}
	}
	Info.CooldownRemaining = GetActiveSkillCooldownRemaining();
	Info.bLoading = ActiveSkillLoadRequest.IsValid();
	Info.bLoadFailed = bActiveSkillLoadFailed;
	Info.bHealingAreaActive = ActiveHealingArea.IsValid();
	Info.bGuaranteesHitEffects = HasGuaranteedHitEffects();
	// 현재 전투 대상 기준 사용 가능 여부
	Info.bCanUseAgainstCurrentTarget = EvaluateActiveSkillUse(FCombatTargetRef::Capture(GetCurrentTarget()), false);
	return Info;
}

void UPetCombatComponent::SetProviders(
    TScriptInterface<IPetStatProviderInterface> InStatProvider,
	TScriptInterface<IPetItemProviderInterface> InItemProvider
)
{
	StatProvider = InStatProvider;
	ItemProvider = InItemProvider;
}

void UPetCombatComponent::StartAttack()
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (bShuttingDown || ActiveSkillCast.IsSet() || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest)
		|| !IsValidAttackTarget(CurrentTarget.Get()) || !StatProvider.GetObject() || StatProvider->GetFinalStat(EPetStatType::AttackSpeed) <= 0.f)
	{
		UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P03][StartAttack] 공격 대기 Pet=%s 준비=%d 무기=%s 대상=%s 종료=%d"),
			*GetNameSafe(Pet), Pet && Pet->IsPetReady(), *GetNameSafe(DefaultWeaponClassTest.Get()), *GetNameSafe(CurrentTarget.Get()), bShuttingDown);
		return;
	}
	if (bIsAttacking)
	{
		return;
	}
	bIsAttacking = true;
	RefreshAttackTimer();
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P03][StartAttack] 공격 시작 Pet=%s 대상=%s"),
		*Pet->GetName(), *GetNameSafe(CurrentTarget.Get()));
}


void UPetCombatComponent::StopAttack()
{
	bIsAttacking = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AttackTimerHandle);
		UE_LOG(LogTemp, Log, TEXT("[UPetCombatComponent] [P02][StopAttack] 공격 중단"));
	}
}

void UPetCombatComponent::OnAttack(const FVector& TargetLocation)
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (bShuttingDown || ActiveSkillCast.IsSet() || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest) || !IsValidAttackTarget(CurrentTarget.Get()) || !StatProvider.GetObject() || StatProvider->GetFinalStat(EPetStatType::AttackSpeed) <= 0.f)
	{
		return;
	}

    CurrentTargetLocation = TargetLocation;

    if (!bIsAttacking)
    {
        // BTTask가 직접 호출하는 경우
        FPetAttackInfo AttackInfo = BuildAttackInfo();
        SpawnWeapons(AttackInfo, TargetLocation);
    }
    else
    {
        // 타겟만 업데이트
        CurrentTargetLocation = TargetLocation;
    }
}

void UPetCombatComponent::OnStatChanged(EPetStatType StatType, float NewValue)
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (!Pet || !Pet->IsPetAlive())
	{
		return;
	}

	if (StatType != EPetStatType::AttackSpeed)
	{
		return;
	}
	if (NewValue <= 0.f)
	{
		StopAttack();
	}
	else if (bIsAttacking)
	{
		RefreshAttackTimer();
	}
	else if (CurrentTarget.IsValid())
	{
		StartAttack();
	}
}


void UPetCombatComponent::RefreshAttackTimer()
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (ActiveSkillCast.IsSet() || !Pet || !Pet->IsPetAlive())
	{
		return;
	}

	if (!StatProvider.GetObject())
	{
		return;
	}

    UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

    const float AttackSpeed = StatProvider->GetFinalStat(EPetStatType::AttackSpeed);
    if (!FMath::IsFinite(AttackSpeed) || AttackSpeed <= 0.f)
	{
		StopAttack();
		return;
	}
	const float Interval = 1.f / AttackSpeed;

    // 기존 타이머 반복 주기를 교체
    World->GetTimerManager().SetTimer(
        AttackTimerHandle,
        this,
        &UPetCombatComponent::ExecuteAttack,
        Interval,
        true
    );
	UE_LOG(LogTemp, Log, TEXT("[UPetCombatComponent] [P02][RefreshAttackTimer] 공격 주기 갱신 간격=%f초"), Interval);
}

void UPetCombatComponent::SetAttackTarget(AActor* NewTarget)
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (bShuttingDown || ActiveSkillCast.IsSet() || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest)
		|| !IsValidAttackTarget(NewTarget))
	{
		return;
	}

    const bool bWasAttacking = bIsAttacking;
    CurrentTarget = NewTarget;

    // Target을 향해 회전하도록 Focus 설정
    if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
    {
        if (AAIController* AICon = Cast<AAIController>(OwnerPawn->GetController()))
        {
            AICon->SetFocus(NewTarget, EAIFocusPriority::Gameplay);
        }
    }

    if (!bWasAttacking)
    {
        StartAttack();
    }
}

void UPetCombatComponent::ClearAttackTarget()
{
    CurrentTarget.Reset();
    StopAttack();

    // 타겟이 사라지면 Focus 해제
    if (APawn* OwnerPawn = Cast<APawn>(GetOwner()))
    {
        if (AAIController* AICon = Cast<AAIController>(OwnerPawn->GetController()))
        {
            AICon->ClearFocus(EAIFocusPriority::Gameplay);
        }
    }
}

void UPetCombatComponent::ExecuteAttack()
{
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (bShuttingDown || ActiveSkillCast.IsSet() || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest) || !IsValidAttackTarget(CurrentTarget.Get())
		|| !StatProvider.GetObject() || StatProvider->GetFinalStat(EPetStatType::AttackSpeed) <= 0.f)
    {
        StopAttack();
		UE_LOG(LogTemp, Warning, TEXT("[UPetCombatComponent] [P03][ExecuteAttack] 공격 중단 사유=준비 또는 무기 또는 대상 무효"));
        return;
    }

    FPetAttackInfo AttackInfo = BuildAttackInfo();
    SpawnWeapons(AttackInfo, CurrentTarget->GetActorLocation());
}

FPetAttackInfo UPetCombatComponent::BuildAttackInfo() const
{
	FPetAttackInfo Info;
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(GetOwner());
	if (!Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !StatProvider.GetObject() || !IsValid(DefaultWeaponClassTest))
	{
		return Info;
	}
	// 기본 공격의 계보·발동 범위와 발사 시점 피해 문맥 고정
	FCombatAttackSpec& AttackSpec = Info.AttackSpec;
	AttackSpec.bGuaranteeEligibleHitEffects = HasGuaranteedHitEffects();
	AttackSpec.RootAttackId = FGuid::NewGuid();
	AttackSpec.ProcAttackScopeId = AttackSpec.RootAttackId;
	AttackSpec.CascadeId = FGuid::NewGuid();

	FCombatDamageContext& DamageContext = AttackSpec.DamageContext;
	DamageContext.SourceActor = GetOwner();
	DamageContext.SourceController = Pet->GetController();
	DamageContext.SourcePetRowName = Pet->GetPetRowName();
	DamageContext.SourcePetInstanceId = Pet->GetPetInstanceId();
	DamageContext.Element = DefaultWeaponClassTest->GetAttackElement();

	// 준비된 장착 효과를 이번 공격에 고정
	Info.AssetLease = DefaultWeaponClassTest->GetEffectAssetLease();
	if (const UPetWeaponItemDataAsset* Weapon = Info.AssetLease ? Info.AssetLease->GetWeapon() : nullptr)
	{
		AttackSpec.EffectOwnerId = Info.AssetLease->GetWeaponPath();
		AttackSpec.OnHitEffects = Weapon->OnHitEffects;
		for (const FWeaponEffectBinding& Binding : Weapon->EventEffects)
		{
			if (Binding.Trigger == EWeaponEffectTrigger::BeforeDamage)
			{
				AttackSpec.BeforeDamageEffects.Add(Binding);
			}
		}
		if (!AttackSpec.OnHitEffects.IsEmpty() || !AttackSpec.BeforeDamageEffects.IsEmpty())
		{
			Info.RuntimeState = MakeShared<FRootAttackRuntimeState>(AttackSpec.CascadeId, FMath::Rand(), FCombatCascadeLimits());
			Info.RuntimeState->BindWeaponCooldownState(DefaultWeaponClassTest->GetWeaponCooldownState(), GetWorld());
		}
		UE_LOG(LogTemp, Verbose, TEXT("[UPetCombatComponent] [P07][M01][C3] 효과 스냅샷 루트=%s DA=%s 사전=%d 명중=%d 참조=%p"),
			*AttackSpec.RootAttackId.ToString(), *AttackSpec.EffectOwnerId.ToString(),
			AttackSpec.BeforeDamageEffects.Num(), AttackSpec.OnHitEffects.Num(), Info.AssetLease.Get());
	}
	DamageContext.Target = FCombatTargetRef::Capture(CurrentTarget.Get());
	Info.ElementTag = DamageContext.Element;
	Info.FireDamageBonus = StatProvider->GetFinalStat(EPetStatType::FireDamageBonus);
	Info.IceDamageBonus = StatProvider->GetFinalStat(EPetStatType::IceDamageBonus);
	Info.WindDamageBonus = StatProvider->GetFinalStat(EPetStatType::WindDamageBonus);
	Info.PoisonDamageBonus = StatProvider->GetFinalStat(EPetStatType::PoisonDamageBonus);
	Info.BleedDamageBonus = StatProvider->GetFinalStat(EPetStatType::BleedDamageBonus);
	float Bonus = 0.f;
	const FName Element = Info.ElementTag.GetTagName();
	if (Element == TEXT("Combat.Element.Fire"))
	{
		Bonus = Info.FireDamageBonus;
	}
	else if (Element == TEXT("Combat.Element.Ice"))
	{
		Bonus = Info.IceDamageBonus;
	}
	else if (Element == TEXT("Combat.Element.Poison"))
	{
		Bonus = Info.PoisonDamageBonus;
	}
	else if (Element == TEXT("Combat.Element.Bleed"))
	{
		Bonus = Info.BleedDamageBonus;
	}
	else if (Element == TEXT("Combat.Element.Water"))
	{
		Bonus = StatProvider->GetFinalStat(EPetStatType::WaterDamageBonus);
	}
	Info.bIsCritical = FMath::FRand() < FMath::Clamp(StatProvider->GetFinalStat(EPetStatType::CriticalRate), 0.f, 1.f);
	Info.CriticalMultiplier = Info.bIsCritical ? StatProvider->GetFinalStat(EPetStatType::CriticalDamage) : 1.f;
	const double Damage = static_cast<double>(StatProvider->GetFinalStat(EPetStatType::AttackPower)) * Info.CriticalMultiplier * (1.0 + Bonus);
	AttackSpec.DamageBeforeTargetModifiers = FMath::IsFinite(Damage) && Damage > 0.0 && Damage <= MAX_flt ? static_cast<float>(Damage) : 0.f;
	UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P07][M01] 공격 확정 Pet=%s Pet인스턴스=%s 루트=%s 발동범위=%s 파생범위=%s 속성=%s 피해=%.2f 치명타=%d 보너스=%.2f 대상세대=%u"),
		*Pet->GetName(), *DamageContext.SourcePetInstanceId.ToString(), *AttackSpec.RootAttackId.ToString(),
		*AttackSpec.ProcAttackScopeId.ToString(), *AttackSpec.CascadeId.ToString(), *Info.ElementTag.ToString(),
		AttackSpec.DamageBeforeTargetModifiers, Info.bIsCritical, Bonus, DamageContext.Target.ActivationGeneration);
	return Info;
}

bool UPetCombatComponent::IsValidAttackTarget(AActor* Target) const
{
	const ABaseEnemyCharacter* Enemy = Cast<ABaseEnemyCharacter>(Target);
	if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed() || !Enemy->IsCombatReady()
		|| !Enemy->CanBeDamaged() || Enemy->GetWorld() != GetWorld() || !GetOwner() || !StatProvider.GetObject()) { return false; }
	const float Range = StatProvider->GetFinalStat(EPetStatType::AttackRange);
	return FMath::IsFinite(Range) && Range > 0.f && FVector::DistSquaredXY(GetOwner()->GetActorLocation(), Enemy->GetActorLocation()) <= FMath::Square(static_cast<double>(Range));
}

void UPetCombatComponent::SpawnWeapons(
	const FPetAttackInfo& AttackInfo,
	const FVector& TargetLocation)
{
	//if (!AttackInfo.WeaponClass) return;

	if (!IsValid(DefaultWeaponClassTest))
	{
		return;
	}

	UE_LOG(LogTemp, Verbose, TEXT("[UPetCombatComponent] [P03][SpawnWeapons] 무기에 공격 전달"));
	DefaultWeaponClassTest->OnAttack(AttackInfo, TargetLocation);


	/*
    // 오브젝트 풀 시스템 가져오기
    UWorld* World = GetWorld();
    if (World == nullptr) return;
    UObjectPoolSubsystem* ObjectPoolSubsystem = World->GetSubsystem<UObjectPoolSubsystem>();
	if (ObjectPoolSubsystem == nullptr) return;

    // 사용할 발사체 오브젝트 풀에서 가져오기
    UClass* WeaponClassKey = DefaultWeaponClass.Get();

    const FVector Origin = GetOwner()->GetActorLocation();
    const TArray<FVector> Directions = CalculateWeaponDirections(
		AttackInfo.Pattern, AttackInfo.WeaponCount, Origin, TargetLocation);

	for (const FVector& Dir : Directions)
	{
		AActor* GetPoolActor = ObjectPoolSubsystem->RequestPoolActor(AttackInfo.WeaponClass);
        if (GetPoolActor == nullptr) return;
        ABaseProjectile* Projectile = Cast<ABaseProjectile>(GetPoolActor);
        if (Projectile == nullptr) return;

        // 발사체에 대한 소유자와 주체자 초기화
        Projectile->Owner = GetOwner();
        Projectile->SetInstigator(Cast<APawn>(GetOwner()));
        Projectile->SetActorLocationAndRotation(Origin, Dir.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		Projectile->SetActorScale3D(FVector(AttackInfo.WeaponSize));

        // 사운드 및 Niagara 재생
        OnAttackSound(Origin);
        OnAttackNiagara(Origin);

        // 발사체 발사
		Projectile->SetHomingTarget(CurrentTarget.Get());
        Projectile->FireProjectile(AttackInfo, Dir);
    }
	*/
}

/*
TArray<FVector> UPetCombatComponent::CalculateWeaponDirections(
	EWeaponPattern Pattern,
	int32 Count,
	const FVector& Origin,
	const FVector& TargetLocation) const
{
	TArray<FVector> Directions;
	const FVector BaseDir = (TargetLocation - Origin).GetSafeNormal();

	switch (Pattern)
	{
	case EWeaponPattern::Single:
		Directions.Add(BaseDir);
		break;

	case EWeaponPattern::Spread:
	{
		// Count발을 일정 각도로 펼친다
		const float SpreadAngle = 15.f;
		const float AngleStep = (Count > 1) ? (SpreadAngle * 2.f / (Count - 1)) : 0.f;
		for (int32 i = 0; i < Count; ++i)
		{
			const float Angle = -SpreadAngle + AngleStep * i;
			const FVector Dir = BaseDir.RotateAngleAxis(Angle, FVector::UpVector);
			Directions.Add(Dir);
		}
		break;
	}

	case EWeaponPattern::Spiral:
        {
            const float AngleStep = 360.f / Count;
            for (int32 i = 0; i < Count; ++i)
            {
                const FVector Dir = BaseDir.RotateAngleAxis(AngleStep * i, FVector::UpVector);
                Directions.Add(Dir);
            }
            break;
        }

        default:
            Directions.Add(BaseDir);
            break;
    }

    return Directions;
}


void UPetCombatComponent::OnAttackSound(const FVector& SpawnLocation) const
{
	if (AttackSoundId.IsValid())
	{
		SoundDelegate.ExecuteIfBound(AttackSoundId.PrimaryAssetName, SpawnLocation);
	}
}

void UPetCombatComponent::OnAttackNiagara(const FVector& SpawnLocation) const
{
	if (AttackNiagaraId.IsValid())
	{
		NiagaraDelegate.ExecuteIfBound(AttackNiagaraId.PrimaryAssetName, SpawnLocation);
	}
}

void UPetCombatComponent::InitializeWeaponPool()
{
	if (WeaponPoolSize <= 0) return;

	UWorld* World = GetWorld();
	if (!World) return;

	UObjectPoolSubsystem* ObjectPoolSubsystem = World->GetSubsystem<UObjectPoolSubsystem>();
	if (ObjectPoolSubsystem)
	{
		UClass* Weapon = DefaultWeaponClass.Get();
		ObjectPoolSubsystem->InitializePoolForClass(DefaultWeaponClass, WeaponPoolSize);
	}
}
*/
