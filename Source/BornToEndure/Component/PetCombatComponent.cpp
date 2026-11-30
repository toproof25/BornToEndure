/**
 * @file PetCombatComponent.cpp
 * @brief Pet의 무기를 장착하고 공격 대상과 발사 주기를 관리합니다.
 */
#include "Component/PetCombatComponent.h"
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
	if (bShuttingDown || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest)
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
	if (bShuttingDown || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest) || !IsValidAttackTarget(CurrentTarget.Get()) || !StatProvider.GetObject() || StatProvider->GetFinalStat(EPetStatType::AttackSpeed) <= 0.f)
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
	if (!Pet || !Pet->IsPetAlive())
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
	if (bShuttingDown || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest)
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
	if (bShuttingDown || !Pet || !Pet->IsPetReady() || !Pet->IsPetAlive() || !IsValid(DefaultWeaponClassTest) || !IsValidAttackTarget(CurrentTarget.Get())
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
	AttackSpec.RootAttackId = FGuid::NewGuid();
	AttackSpec.ProcAttackScopeId = AttackSpec.RootAttackId;
	AttackSpec.CascadeId = FGuid::NewGuid();

	FCombatDamageContext& DamageContext = AttackSpec.DamageContext;
	DamageContext.SourceActor = GetOwner();
	DamageContext.SourceController = Pet->GetController();
	DamageContext.SourcePetRowName = Pet->GetPetRowName();
	DamageContext.SourcePetInstanceId = Pet->GetPetInstanceId();
	DamageContext.Element = DefaultWeaponClassTest->GetAttackElement();
	DamageContext.StatusEffects = DefaultWeaponClassTest->GetOnDamageStatusEffects();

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
	if (!DamageContext.StatusEffects.IsEmpty())
	{
		UE_LOG(LogTemp, Display, TEXT("[UPetCombatComponent] [P07][M01] 기존 명중 효과 전달 Pet=%s 루트=%s 무기=%s 효과수=%d"),
			*Pet->GetName(), *AttackSpec.RootAttackId.ToString(), *GetNameSafe(DefaultWeaponClassTest.Get()), DamageContext.StatusEffects.Num());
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
