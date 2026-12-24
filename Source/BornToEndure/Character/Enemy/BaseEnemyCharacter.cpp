/**
 * @file BaseEnemyCharacter.cpp
 * @brief 적의 활성화별 준비와 공통 피해 및 사망 보상 처리를 관리합니다.
 */
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Combat/CombatDamageMath.h"
#include "Combat/CombatHitResolver.h"
#include "Component/CombatStatusEffectComponent.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Subsystem/EffectSubsystem.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/PrimaryAssetId.h"
#include "AI/Enemy/BaseEnemyAIController.h"
#include "Data/GameTypes.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PlayerExperienceComponent.h"
#include "GameFramework/PlayerState.h"
#include "Components/CapsuleComponent.h"
#include "TimerManager.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/EnemyDataAsset.h"
#include "Data/EnemyPreparedValues.h"
#include "Animation/AnimSequence.h"
#include "Component/ElementCombatComponent.h"
#include "Data/CombatDamageEvent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Core/BornToEndureGameModeBase.h"
#if WITH_EDITOR
#include "Engine/World.h"
#endif

DEFINE_LOG_CATEGORY(LogBaseEnemyCharacter);

ABaseEnemyCharacter::ABaseEnemyCharacter()
{
	StatusEffectComp = CreateDefaultSubobject<UCombatStatusEffectComponent>(TEXT("StatusEffectComponent"));
	StatusEffectComp->OnStatusChanged.AddUObject(this, &ABaseEnemyCharacter::HandleStatusChanged);

    PrimaryActorTick.bCanEverTick = false;

    // AI Controller 자동 소유 설정
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

    // 이동 속도 초기화
    GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;

	SetRootComponent(GetCapsuleComponent());

	ElementCombatComp = CreateDefaultSubobject<UElementCombatComponent>(TEXT("ElementCombatComp"));

	AttackRangeCollision = CreateDefaultSubobject<UBoxComponent>(TEXT("AttackRangeCollision"));
	AttackRangeCollision->SetupAttachment(RootComponent);
	AttackRangeCollision->SetGenerateOverlapEvents(true);

	StaticPresentationMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StaticPresentationMesh"));
	StaticPresentationMesh->SetupAttachment(RootComponent);
	StaticPresentationMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StaticPresentationMesh->SetGenerateOverlapEvents(false);
	StaticPresentationMesh->SetHiddenInGame(true);
	StaticPresentationMesh->SetVisibility(false);
	StaticPresentationMesh->PrimaryComponentTick.bCanEverTick = false;
}

#if WITH_EDITOR
ABaseEnemyCharacter* ABaseEnemyCharacter::SpawnManualDebugTarget(UWorld& World, const FVector& GroundLocation)
{
	if (World.bIsTearingDown || !World.HasBegunPlay() || GroundLocation.ContainsNaN())
	{
		return nullptr;
	}

	// 기존 표시용 Enemy Blueprint와 몸체 충돌 사용
	UClass* TargetClass = LoadClass<ABaseEnemyCharacter>(nullptr,
		TEXT("/Game/Bluepinrts/BP_TestBaseEnemyCharacter.BP_TestBaseEnemyCharacter_C"));
	const ABaseEnemyCharacter* Defaults = TargetClass ? TargetClass->GetDefaultObject<ABaseEnemyCharacter>() : nullptr;
	const UCapsuleComponent* DefaultCapsule = Defaults ? Defaults->GetCapsuleComponent() : nullptr;
	if (!DefaultCapsule)
	{
		return nullptr;
	}
	const FVector Location = GroundLocation + FVector(0., 0., DefaultCapsule->GetScaledCapsuleHalfHeight() + 2.);
	const FTransform Transform(FRotator::ZeroRotator, Location);
	ABaseEnemyCharacter* Target = World.SpawnActorDeferred<ABaseEnemyCharacter>(
		TargetClass, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
	if (!IsValid(Target))
	{
		return nullptr;
	}

	// BeginPlay 전에 자동 소유와 공격 Overlap 차단 및 피격 FX 준비
	Target->SetFlags(RF_Transient);
	Target->AutoPossessAI = EAutoPossessAI::Disabled;
	Target->AttackRangeCollision->SetGenerateOverlapEvents(false);
	Target->HitEnemySoundId = FPrimaryAssetId(FPrimaryAssetType(TEXT("SoundDataAsset")), TEXT("DA_TestEnemyHitSound"));
	Target->HitEnemyNiagaraId = FPrimaryAssetId(FPrimaryAssetType(TEXT("NiagaraDataAsset")), TEXT("DA_TestEnemyHitNiagara"));
	Target->bManualDebugTarget = true;
	Target->FinishSpawning(Transform);
	if (!IsValid(Target) || Target->IsActorBeingDestroyed())
	{
		return nullptr;
	}
	if (Target->GetController())
	{
		Target->Destroy();
		return nullptr;
	}

	// 일반 적 탐지 채널과 조준·발사체 피격 응답 유지
	Target->AttackRangeCollision->SetGenerateOverlapEvents(false);
	UCapsuleComponent* Capsule = Target->GetCapsuleComponent();
	Capsule->SetCollisionObjectType(ECC_GameTraceChannel3);
	Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block);
	Target->SetCanBeDamaged(true);

	FEnemyDataRow Row{};
	Row.Health = 99999.f;
	Row.MovementSpeed = 0.f;
	Row.RewardExp = 0.f;
	Row.RewardGold = 0;
	if (!Target->TryInitializeEnemy(Row, FWaveDifficultyValues()) || !Target->MarkEnemyCombatReady())
	{
		Target->Destroy();
		return nullptr;
	}

	// 전투 준비가 켜는 액터 충돌과 별도로 공격 컴포넌트만 차단
	Target->AttackRangeCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UCharacterMovementComponent* Movement = Target->GetCharacterMovement();
	Movement->GravityScale = 0.f;
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	Target->SetActorLabel(TEXT("BTE_ManualEnemyTarget"), false);
	return Target;
}
#endif

void ABaseEnemyCharacter::InitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues)
{
	TryInitializeEnemy(EnemyData, DifficultyValues);
}

bool ABaseEnemyCharacter::TryInitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues)
{
	if (IsPoolTransitionBlocked())
	{
		return false;
	}
	bCombatDataReady = false;
	bEnemyDataInitialized = false;
	SetActorEnableCollision(false);
	const double Health = static_cast<double>(EnemyData.Health) * DifficultyValues.HealthMultiplier;
	const double Exp = static_cast<double>(EnemyData.RewardExp) * DifficultyValues.ExpMultiplier;
	const double Gold = static_cast<double>(EnemyData.RewardGold) * DifficultyValues.GoldMultiplier;
	if (!bEnemyActive || bDeathHandled || !FMath::IsFinite(Health) || Health <= 0.0 || Health > MAX_flt
		|| !FMath::IsFinite(EnemyData.MovementSpeed) || EnemyData.MovementSpeed < 0.f
		|| !FMath::IsFinite(Exp) || Exp < 0.0 || Exp > MAX_flt
		|| !FMath::IsFinite(Gold) || Gold < 0.0 || Gold > MAX_int32)
	{
		UE_LOG(LogBaseEnemyCharacter, Warning, TEXT("[ABaseEnemyCharacter] [P03][TryInitializeEnemy] 데이터 거부 적=%s 세대=%u"), *GetName(), ActivationGeneration);
		return false;
	}

	MaxHealth = EnemyData.Health * DifficultyValues.HealthMultiplier;
	CurrentHealth = MaxHealth;

	BaseDefense = FMath::IsFinite(EnemyData.DefensePower) ? FMath::Max(0.f, EnemyData.DefensePower) : 0.f;
	MoveSpeed = EnemyData.MovementSpeed;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;

	EnemyRewardPayload.ExpReward = EnemyData.RewardExp * DifficultyValues.ExpMultiplier;
	EnemyRewardPayload.GoldReward = EnemyData.RewardGold * DifficultyValues.GoldMultiplier;

	ElementCombatComp->InitializeElementResistance(EnemyData.ElementResistances);

	UAssetManager& AssetManager = UAssetManager::Get();
	UEnemyDataAsset* EnemyDataAsset = Cast<UEnemyDataAsset>(AssetManager.GetPrimaryAssetObject(EnemyData.EnemyPrimaryDataAsset));

	if (EnemyData.EnemyPrimaryDataAsset.IsValid() && !EnemyDataAsset)
	{
		bEnemyDataInitialized = false;
		UE_LOG(LogBaseEnemyCharacter, Warning, TEXT("[ABaseEnemyCharacter] [P03][TryInitializeEnemy] 적 데이터 로드되지 않음 적=%s"), *GetName());
		return false;
	}
	if (CurrentEnemyDataAsset == EnemyDataAsset)
	{
		UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][TryInitializeEnemy] 동일 외형 재사용 적=%s"), *GetName());
		UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][TryInitializeEnemy] 데이터 준비 적=%s 경험치=%.1f 골드=%d"),
			*GetName(), EnemyRewardPayload.ExpReward, EnemyRewardPayload.GoldReward);
		bEnemyDataInitialized = true;
		return true; // 이번 활성화의 스탯·보상은 위에서 갱신했습니다.
	}
	CurrentEnemyDataAsset = EnemyDataAsset;


	// EnemySpawnDirector에서 미리 로드된 EnemyDataAsset을 가져와서 Mesh와 Material 설정
	if (CurrentEnemyDataAsset)
	{
		ApplyPresentationFromDataAsset(*CurrentEnemyDataAsset, false, false);

		HitEnemySoundId = CurrentEnemyDataAsset->HitEnemySoundId;
		HitEnemyNiagaraId = CurrentEnemyDataAsset->HitEnemyNiagaraId;

		UWorld* World = GetWorld();
		if (!World) return false;
		UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>();
		if (!EffectSubsystem) return false;
		EffectSubsystem->PreloadEffectAssets(HitEnemySoundId);
		EffectSubsystem->PreloadEffectAssets(HitEnemyNiagaraId);
	}

    UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][TryInitializeEnemy] 데이터 준비 적=%s 경험치=%.1f 골드=%d"),
        *GetName(), EnemyRewardPayload.ExpReward, EnemyRewardPayload.GoldReward);

	bEnemyDataInitialized = true;
	return true;
}

bool ABaseEnemyCharacter::TryInitializePreparedEnemy(const FPrimaryAssetId& DefinitionId,
	const FEnemyPreparedValues& Values, const TSharedPtr<FStreamableHandle>& AssetLease, int32 BonusSeed)
{
	const uint32 Life = ActivationGeneration;
	UEnemyDataAsset* Definition = Cast<UEnemyDataAsset>(UAssetManager::Get().GetPrimaryAssetPath(DefinitionId).ResolveObject());
	if (!AssetLease || !Definition || !IsActiveEnemyGeneration(Life) || IsPoolTransitionBlocked()
		|| bDeathHandled || bCombatDataReady || bEnemyDataInitialized)
	{
		return false;
	}

	// 외형 의존성을 활성 수명과 묶고 매번 새 스탯과 외형을 적용
	PreparedAssetLease = AssetLease;
	CurrentEnemyDataAsset = Definition;
	MaxHealth = Values.Health;
	CurrentHealth = MaxHealth;
	BaseDefense = Values.Defense;
	MoveSpeed = Values.Speed;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	AttackCooldown = Values.ContactInterval;
	PreparedContactDamage = Values.Attack;
	PreparedContactReach = Values.ContactReach;
	EffectiveContactInterval = AttackCooldown;
	ContactDeadline = 0.0;
	SuspendedContactFraction = 0.0;
	const UCapsuleComponent* Body = GetCapsuleComponent();
	const float Reach = PreparedContactReach;
	AttackRangeCollision->SetBoxExtent(FVector(Body->GetUnscaledCapsuleRadius() + Reach,
		Body->GetUnscaledCapsuleRadius() + Reach, Body->GetUnscaledCapsuleHalfHeight() + Reach), false);
	PreparedContactElement = Values.ContactElement;
	EnemyRewardPayload.ExpReward = Values.RewardExp;
	EnemyRewardPayload.GoldReward = Values.RewardGold;
	PreparedBonusGoldChance = Values.BonusGoldChance;
	PreparedBonusGoldAmount = Values.BonusGoldAmount;
	PreparedBonusSeed = BonusSeed;
	bPreparedSwift = Values.bSwift;
	ElementCombatComp->InitializeElementResistance(Values.Resistances);

	ApplyPresentationFromDataAsset(*Definition, true, Values.bSwift);

	bEnemyDataInitialized = IsActiveEnemyGeneration(Life) && !IsActorBeingDestroyed();
	return bEnemyDataInitialized;
}

bool ABaseEnemyCharacter::RegisterPreparedReward(UPlayerExperienceComponent& Experience, const FGuid& RunId)
{
	if (!PreparedAssetLease || !bEnemyDataInitialized || bCombatDataReady || EnemyRewardPayload.SpawnSequence != 0)
	{
		return false;
	}
	const uint64 Sequence = Experience.OpenEnemyReward(RunId);
	if (Sequence == 0)
	{
		return false;
	}
	PreparedRewardRecipient = &Experience;
	EnemyRewardPayload.RunId = RunId;
	EnemyRewardPayload.SpawnSequence = Sequence;
	Experience.RegisterEnemyPayload(this);
	return true;
}

void ABaseEnemyCharacter::DiscardPreparedReward()
{
	if (UPlayerExperienceComponent* Experience = PreparedRewardRecipient.Get())
	{
		Experience->DiscardEnemyReward(EnemyRewardPayload.RunId, EnemyRewardPayload.SpawnSequence);
		OnEnemyKilled.RemoveDynamic(Experience, &UPlayerExperienceComponent::OnEnemyKilledHandler);
	}
	PreparedRewardRecipient.Reset();
}

USceneComponent* ABaseEnemyCharacter::GetActivePresentationComponent() const
{
	if (CurrentEnemyDataAsset && CurrentEnemyDataAsset->UsesStaticMeshPresentation() && StaticPresentationMesh)
	{
		return StaticPresentationMesh.Get();
	}
	return GetMesh();
}

void ABaseEnemyCharacter::ResetStaticPresentationMesh()
{
	if (!StaticPresentationMesh)
	{
		return;
	}

	StaticPresentationMesh->EmptyOverrideMaterials();
	StaticPresentationMesh->SetStaticMesh(nullptr);
	StaticPresentationMesh->SetRelativeTransform(FTransform::Identity);
	StaticPresentationMesh->SetHiddenInGame(true);
	StaticPresentationMesh->SetVisibility(false);
}

void ABaseEnemyCharacter::ApplyPresentationFromDataAsset(const UEnemyDataAsset& Definition, bool bApplyPreparedAnimation, bool bIsSwift)
{
	USkeletalMeshComponent* SkeletalPresentation = GetMesh();
	FTransform Offset = Definition.MeshOffset;
	if (bIsSwift && FMath::IsFinite(Definition.SwiftMeshScale) && Definition.SwiftMeshScale > 0.f)
	{
		Offset.SetScale3D(Offset.GetScale3D() * Definition.SwiftMeshScale);
	}

	const auto ApplyMaterialAndTint = [&Definition](UMeshComponent* TargetMesh)
	{
		if (!TargetMesh)
		{
			return;
		}
		TargetMesh->EmptyOverrideMaterials();
		if (UMaterialInterface* OverrideMat = Definition.EnemyMaterial.Get())
		{
			TargetMesh->SetMaterial(0, OverrideMat);
		}
		if (Definition.bApplyTintColor)
		{
			UMaterialInterface* BaseMat = TargetMesh->GetMaterial(0);
			if (BaseMat)
			{
				UMaterialInstanceDynamic* MID = TargetMesh->CreateAndSetMaterialInstanceDynamicFromMaterial(0, BaseMat);
				if (MID)
				{
					const FName ParamName = Definition.TintColorParameterName.IsNone()
						? FName(TEXT("Color"))
						: Definition.TintColorParameterName;
					MID->SetVectorParameterValue(ParamName, Definition.TintColor);
				}
			}
		}
	};

	if (Definition.UsesStaticMeshPresentation())
	{
		// 스켈레탈 메시는 숨기고 정적/도형 메시 컴포넌트를 활성화 (자식 상태이상 FX는 유지)
		if (SkeletalPresentation)
		{
			SkeletalPresentation->Stop();
			SkeletalPresentation->SetAnimation(nullptr);
			SkeletalPresentation->EmptyOverrideMaterials();
			SkeletalPresentation->SetSkeletalMesh(nullptr);
			SkeletalPresentation->SetHiddenInGame(true, false);
			SkeletalPresentation->SetVisibility(false, false);
			SkeletalPresentation->SetComponentTickEnabled(false);
		}
		PreparedWalkReferenceSpeed = 0.f;

		if (StaticPresentationMesh)
		{
			StaticPresentationMesh->SetStaticMesh(Definition.StaticEnemyMesh.Get());
			ApplyMaterialAndTint(StaticPresentationMesh.Get());
			StaticPresentationMesh->SetRelativeTransform(Offset);
			StaticPresentationMesh->SetHiddenInGame(false);
			StaticPresentationMesh->SetVisibility(true);
		}
		return;
	}

	// 스켈레탈 메시 외형 적용 및 정적 메시 컴포넌트 정리
	ResetStaticPresentationMesh();
	if (SkeletalPresentation)
	{
		SkeletalPresentation->SetHiddenInGame(false, false);
		SkeletalPresentation->SetVisibility(true, false);
		SkeletalPresentation->SetComponentTickEnabled(true);
		SkeletalPresentation->SetSkeletalMesh(Definition.EnemyMesh.Get(), bApplyPreparedAnimation);
		ApplyMaterialAndTint(SkeletalPresentation);
		if (bApplyPreparedAnimation)
		{
			SkeletalPresentation->SetRelativeTransform(Offset);
			if (UAnimSequence* Walk = Definition.WalkAnimation.Get())
			{
				SkeletalPresentation->PlayAnimation(Walk, true);
				PreparedWalkReferenceSpeed = Definition.WalkReferenceSpeed;
				SkeletalPresentation->SetPlayRate(0.f);
				SkeletalPresentation->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
			}
			else
			{
				PreparedWalkReferenceSpeed = 0.f;
			}
		}
	}
}

void ABaseEnemyCharacter::ReleasePreparedPresentation()
{
	if (!PreparedAssetLease)
	{
		return;
	}
	ResetStaticPresentationMesh();
	USkeletalMeshComponent* Presentation = GetMesh();
	Presentation->Stop();
	Presentation->SetAnimation(nullptr);
	Presentation->EmptyOverrideMaterials();
	USkeletalMeshComponent* Defaults = GetClass()->GetDefaultObject<ABaseEnemyCharacter>()->GetMesh();
	Presentation->SetSkeletalMesh(Defaults->GetSkeletalMeshAsset());
	Presentation->SetRelativeTransform(Defaults->GetRelativeTransform());
	Presentation->SetAnimationMode(Defaults->GetAnimationMode());
	Presentation->SetAnimInstanceClass(Defaults->GetAnimClass());
	Presentation->VisibilityBasedAnimTickOption = Defaults->VisibilityBasedAnimTickOption;
	Presentation->SetHiddenInGame(false, false);
	Presentation->SetVisibility(true, false);
	AttackRangeCollision->SetBoxExtent(GetClass()->GetDefaultObject<ABaseEnemyCharacter>()->AttackRangeCollision->GetUnscaledBoxExtent(), false);
	PreparedWalkReferenceSpeed = 0.f;
	if (UNiagaraComponent* Aura = PreparedSwiftAura.Get())
	{
		Aura->DestroyComponent();
	}
	PreparedSwiftAura.Reset();
	bPreparedSwift = false;
	CurrentEnemyDataAsset = nullptr;
	PreparedContactDamage = 10.f;
	PreparedContactElement = FGameplayTag();
	AttackCooldown = 3.f;
	PreparedAssetLease.Reset();
}

void ABaseEnemyCharacter::BeginPlay()
{
    Super::BeginPlay();

    UWorld* World = GetWorld();
    check(World);
    UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>();
	check(EffectSubsystem);

    // Niagara, Sound Asset Preload 및 Delegate 바인딩
    FPrimaryAssetType SoundType(TEXT("SoundDataAsset"));
    FPrimaryAssetType NiagaraType(TEXT("NiagaraDataAsset"));

    EffectSubsystem->PreloadEffectAssets(FPrimaryAssetId(SoundType, HitEnemySoundId.PrimaryAssetName));
    EffectSubsystem->PreloadEffectAssets(FPrimaryAssetId(NiagaraType, HitEnemyNiagaraId.PrimaryAssetName));

    OnEnemyHitSound.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnSoundAtLocation);
    OnEnemyHitNiagara.BindUObject(EffectSubsystem, &UEffectSubsystem::SpawnNiagaraAtLocation);;

	Execute_ActivateActor(this);
	if (IsNetStartupActor() && FMath::IsFinite(MaxHealth) && MaxHealth > 0.f)
	{
		bEnemyDataInitialized = true;
		MarkEnemyCombatReady();
	}
}

void ABaseEnemyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bCombatDataReady = false;
	StopPreparedPursuit();
	DiscardPreparedReward();
	ReleasePreparedPresentation();
	bEnemyActive = false;
	bStunned = false;
	bCombatDataReady = false;
	++ActivationGeneration;
    if (UWorld* World = GetWorld())
    {
        if (UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>())
        {
            FPrimaryAssetType SoundType(TEXT("SoundDataAsset"));
            FPrimaryAssetType NiagaraType(TEXT("NiagaraDataAsset"));
            EffectSubsystem->UnloadEffectAssets(FPrimaryAssetId(SoundType, HitEnemySoundId.PrimaryAssetName));
            EffectSubsystem->UnloadEffectAssets(FPrimaryAssetId(NiagaraType, HitEnemyNiagaraId.PrimaryAssetName));
        }
    }
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	DelegateUnbinding();

	UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P05][EndPlay] 종료 상태 정리 대상=%s"), *GetName());
	StatusEffectComp->ClearAllEffects();
	StatusEffectComp->OnStatusChanged.RemoveAll(this);
	OnEnemyDeathConfirmed.Clear();
    Super::EndPlay(EndPlayReason);
}

// 스폰(활성화)될 때 ObjectPoolSubsystem에서 호출되는 함수로, 초기화 및 활성화 로직 구현
void ABaseEnemyCharacter::ActivateActor_Implementation()
{
	if (IsPoolTransitionBlocked() || IsActorBeingDestroyed())
	{
		return;
	}
	TGuardValue<bool> PoolGuard(bPoolTransitionInProgress, true);

	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	if (LastKilledGeneration == ActivationGeneration)
	{
		LastKilledGeneration = 0;
	}
	bEnemyActive = true;
	bStunned = false;
	bCombatDataReady = false;
	bEnemyDataInitialized = false;
	bDeathHandled = false;
	ResetLegacyCombatHits();
	if (IsValid(StatusEffectComp))
	{
		StatusEffectComp->ClearAllEffects();
	}
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	SetActorEnableCollision(false);
	SetActorHiddenInGame(false);
	ResetStaticPresentationMesh();
	GetMesh()->SetHiddenInGame(false, false);
	GetMesh()->SetVisibility(true, false);
	GetMesh()->SetComponentTickEnabled(true);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->SetComponentTickEnabled(true);
		MoveComp->StopMovementImmediately();
		MoveComp->SetMovementMode(MOVE_Walking);
		MoveComp->MaxWalkSpeed = MoveSpeed;
	}
	if (AAIController* AI = Cast<AAIController>(GetController()))
	{
		if (AI->GetBrainComponent())
		{
			AI->GetBrainComponent()->StopLogic(TEXT("P03 데이터 준비 대기"));
		}
		AI->ClearFocus(EAIFocusPriority::Gameplay);
	}
	ResetRewardPayload();
	CurrentHealth = MaxHealth;
	bCanAttack = false;
	DelegateBindng();
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][ActivateActor] 준비 대기 적=%s 세대=%u"), *GetName(), ActivationGeneration);
}

bool ABaseEnemyCharacter::MarkEnemyCombatReady()
{
	if (IsCombatReady())
	{
		return true;
	}
	if (!bEnemyActive || !bEnemyDataInitialized || bDeathHandled || IsActorBeingDestroyed() || !FMath::IsFinite(CurrentHealth) || CurrentHealth <= 0.f)
	{
		return false;
	}
	bCombatDataReady = true;
	bCanAttack = true;
	const uint32 ReadyGeneration = ActivationGeneration;
	SetActorEnableCollision(true);
	if (!IsCombatReady() || ReadyGeneration != ActivationGeneration)
	{
		return false;
	}
	if (PreparedAssetLease)
	{
		SchedulePreparedPursuit();
		SchedulePreparedContact(0.f);
		if (bPreparedSwift && CurrentEnemyDataAsset && CurrentEnemyDataAsset->SwiftAura.IsValid())
		{
			PreparedSwiftAura = UEffectSubsystem::SpawnAttachedNiagara(
				GetActivePresentationComponent(), CurrentEnemyDataAsset->SwiftAura.Get());
		}
	}
	else if (ABaseEnemyAIController* AI = Cast<ABaseEnemyAIController>(GetController()))
	{
		if (BehaviorTreeAsset)
		{
			AI->RunBehaviorTree(BehaviorTreeAsset);
			AI->SetTargetPlayer(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		}
	}
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][MarkEnemyCombatReady] 전투 준비 적=%s 세대=%u HP=%.2f"), *GetName(), ActivationGeneration, CurrentHealth);
	return true;
}

void ABaseEnemyCharacter::DeactivateActor_Implementation()
{
	if (DeferPoolReturn() || bPoolTransitionInProgress || IsActorBeingDestroyed())
	{
		return;
	}
	TGuardValue<bool> PoolGuard(bPoolTransitionInProgress, true);
	DeferredPoolReturnGeneration = 0;

	bEnemyActive = false;
	bStunned = false;
	bCombatDataReady = false;
	bEnemyDataInitialized = false;
	bCanAttack = false;
	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	ResetLegacyCombatHits();
	UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P05][DeactivateActor] 풀 반환 상태 정리 대상=%s 현재세대=%u"), *GetName(), ActivationGeneration);
	StopPreparedPursuit();
	DiscardPreparedReward();
	ReleasePreparedPresentation();
	StatusEffectComp->ClearAllEffects();
	if (IsActorBeingDestroyed())
	{
		return;
	}
	// 제거(비활성화)될 때 ObjectPoolSubsystem에서 호출되는 함수

	GetWorldTimerManager().ClearTimer(AttackTimerHandle);

    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
	if (IsActorBeingDestroyed())
	{
		return;
	}

    // BT 중지
    if (AAIController* AICon = Cast<AAIController>(GetController()))
    {
        if (AICon->GetBrainComponent())
        {
			AICon->GetBrainComponent()->StopLogic(TEXT("PoolDeactivated"));
        }
        AICon->ClearFocus(EAIFocusPriority::Gameplay);
    }

    // 위치 초기화
    SetActorLocationAndRotation(
        FVector(0.f, 0.f, -10000.f),
        FRotator::ZeroRotator,
        false, nullptr,
        ETeleportType::TeleportPhysics
    );

    // Movement 이동 중지
    if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
    {
        MoveComp->StopMovementImmediately();
		MoveComp->SetComponentTickEnabled(false);
    }
	GetMesh()->SetComponentTickEnabled(false);

	DelegateUnbinding();

    UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][DeactivateActor] 비활성화 적=%s"), *GetName());
}

bool ABaseEnemyCharacter::CanAcceptCombatHit(const FCombatTargetRef& Target, const FGuid& AttackId) const
{
	return !IsCombatHitInProgress() && Target.Actor.Get() == this && Target.IsCurrent()
		&& CanAcceptLegacyCombatId(AttackId);
}

bool ABaseEnemyCharacter::TryApplyWeaponStatus(const FCombatStatusEffectSpec& EffectSpec, const FCombatDamageContext& Context)
{
	return TryApplyStatusEffects(EffectSpec, Context);
}

bool ABaseEnemyCharacter::TryApplyStatusEffects(
	const FCombatStatusEffectSpec& EffectSpec,
	const FCombatDamageContext& Context,
	const FPresentationCue* LoopCue,
	const FPresentationCue* TickCue)
{
	if (Context.Target.Actor.Get() != this || !Context.Target.IsCurrent() || !IsValid(StatusEffectComp))
	{
		return false;
	}

	// 발동이 확정된 상태 정의와 선택적 지속·틱 연출 큐 전달
	return StatusEffectComp->TryApplyStatus(EffectSpec, Context, MaxHealth, LoopCue, TickCue);
}

bool ABaseEnemyCharacter::TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context)
{
	return TryApplyStatusEffects(Spec, Context);
}

bool ABaseEnemyCharacter::TryApplyCombatStatusWithCues(
	const FCombatStatusEffectSpec& Spec,
	const FCombatDamageContext& Context,
	const FPresentationCue* LoopCue,
	const FPresentationCue* TickCue)
{
	return TryApplyStatusEffects(Spec, Context, LoopCue, TickCue);
}

float ABaseEnemyCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	return FCombatHitResolver::ReceiveDamage(*this, *this, DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool ABaseEnemyCharacter::CanWriteCombatHealth(const FCombatDamageContext&, AController*, AActor*) const
{
	return IsCombatReady() && !bPoolTransitionInProgress && IsValid(ElementCombatComp);
}

FCombatHitResult ABaseEnemyCharacter::CommitCombatHit(float Amount, const FCombatDamageContext& Context,
	const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser)
{
	// HP, 보상 자격과 활성 세대의 치명 상태를 모든 외부 콜백 전에 확정
	FCombatHitResult Result;
	Result.Target = Context.Target;
	Result.AttackId = Context.AttackId;
	Result.bAcceptedHit = true;
	const float Previous = CurrentHealth;
	const float Resistance = ElementCombatComp->GetElementResistance(Context.Element);
	CurrentHealth = Previous - BTECombatDamage::Calculate(Amount, Resistance, GetCombatDefense(), Previous);
	Result.AppliedDamage = Previous - CurrentHealth;
	if (Result.AppliedDamage <= 0.f)
	{
		return Result;
	}
#if WITH_EDITOR
	if (bManualDebugTarget)
	{
		++ManualDebugTargetHitCount;
	}
#endif
	const uint32 Generation = ActivationGeneration;
	const bool bPetSource = Context.SourcePetInstanceId.IsValid() && !Context.SourcePetRowName.IsNone();
	UPlayerExperienceComponent* Progress = PreparedRewardRecipient.Get();
	const bool bPrepared = PreparedAssetLease.IsValid();
	const bool bOwned = Progress && Context.CreditPlayerState.IsValid() && Context.CreditPlayerState.Get() == Progress->GetOwner()
		&& Context.CreditRunId == EnemyRewardPayload.RunId;
	if (bPetSource && (!bPrepared || bOwned))
	{
		EnemyRewardPayload.RegisterDamage(Context.SourcePetRowName, Result.AppliedDamage);
		EnemyRewardPayload.RegisterInstanceDamage(Context, Result.AppliedDamage);
	}

	const bool bLethal = CurrentHealth <= 0.f;
	Result.bKilled = bLethal;
	FEnemyRewardPayload RewardSnapshot;
	FOnEnemyDeathConfirmed DeathListeners;
	FOnEnemyKilled RewardListeners;
	TWeakObjectPtr<UPlayerExperienceComponent> RewardFallback;
	bool bNotifyReward = false;
	const FVector LethalLocation = GetActorLocation();
	const FPresentationCue ActiveCue = CurrentEnemyDataAsset
		? (bLethal ? CurrentEnemyDataAsset->DeathCue : CurrentEnemyDataAsset->HitCue) : FPresentationCue{};
	const FPrimaryAssetId HitSound = bPrepared && CurrentEnemyDataAsset
		? (bLethal ? CurrentEnemyDataAsset->DeathEnemySoundId : CurrentEnemyDataAsset->HitEnemySoundId) : HitEnemySoundId;
	const FPrimaryAssetId HitNiagara = bPrepared && CurrentEnemyDataAsset
		? (bLethal ? CurrentEnemyDataAsset->DeathEnemyNiagaraId : CurrentEnemyDataAsset->HitEnemyNiagaraId) : HitEnemyNiagaraId;
	TWeakObjectPtr<UWorld> DetachedWorld = bLethal && bPrepared ? GetWorld() : nullptr;
	if (bLethal)
	{
		bDeathHandled = true;
		bCombatDataReady = false;
		bCanAttack = false;
		LastKilledGeneration = Generation;
		EnemyRewardPayload.KillerPetId = bPetSource ? Context.SourcePetRowName : NAME_None;
		EnemyRewardPayload.KillerPetInstanceId = (bPetSource && (!bPrepared || bOwned)) ? Context.SourcePetInstanceId : FGuid();
		EnemyRewardPayload.KillerPetDisplayName = (bPetSource && (!bPrepared || bOwned))
			? (!Context.SourcePetDisplayName.IsEmpty() ? Context.SourcePetDisplayName : FText::FromName(Context.SourcePetRowName))
			: FText::GetEmpty();
		GetWorldTimerManager().ClearTimer(AttackTimerHandle);
		DeathListeners = OnEnemyDeathConfirmed;
		if (bPrepared && bOwned)
		{
			EnemyRewardPayload.DeathLocation = GetActorLocation();
			const FRandomStream BonusRandom(PreparedBonusSeed);
			if (BonusRandom.GetFraction() < PreparedBonusGoldChance)
			{
				EnemyRewardPayload.BonusGold = PreparedBonusGoldAmount;
				if (CurrentEnemyDataAsset)
				{
					EnemyRewardPayload.BonusGoldMesh = CurrentEnemyDataAsset->BonusGoldMesh.Get();
				}
			}
			bNotifyReward = Progress->StageEnemyReward(EnemyRewardPayload);
			if (bNotifyReward)
			{
				RewardFallback = Progress;
			}
		}
		else if (!bPrepared && bPetSource)
		{
#if WITH_EDITOR
			bNotifyReward = !bManualDebugTarget;
#else
			bNotifyReward = true;
#endif
		}
		if (bNotifyReward)
		{
			RewardSnapshot = EnemyRewardPayload;
			RewardListeners = OnEnemyKilled;
		}
	}

	if (bLethal && PreparedAssetLease)
	{
		StopPreparedPursuit();
		if (!IsActorBeingDestroyed() && ActivationGeneration == Generation)
		{
			SetActorEnableCollision(false);
		}
	}

	// UE 알림은 이미 확정한 피해를 사용하고, Actor 부작용은 같은 세대에만 실행
	const auto IsSameLife = [this, Generation]()
	{
		return !IsActorBeingDestroyed() && Generation == ActivationGeneration;
	};
	if (IsSameLife())
	{
		TGuardValue<const FDamageEvent*> NotificationGuard(NotifyingDamageEvent, &Event);
		Super::TakeDamage(Result.AppliedDamage, Event, EventInstigator, DamageCauser);
	}
	if (!(bPrepared && bLethal) && IsSameLife())
	{
		if (bPrepared)
		{
			// 준비된 적은 통합 큐 우선, 빈 채널만 레거시 PrimaryAssetId 폴백
			UEffectSubsystem::PlayCueWithLegacyFallback(GetWorld(), ActiveCue, HitSound, HitNiagara, GetActorLocation(), false);
		}
		else
		{
			// 비준비/테스트 경로는 기존 델리게이트 계약 유지
			if (ActiveCue.HasAnyAsset())
			{
				UEffectSubsystem::PlayCueAtLocation(GetWorld(), ActiveCue, GetActorLocation());
			}
			if (!ActiveCue.HasSoundAsset() && HitSound.IsValid())
			{
				OnEnemyHitSound.ExecuteIfBound(HitSound.PrimaryAssetName, GetActorLocation());
			}
			if (!ActiveCue.HasNiagaraAsset() && HitNiagara.IsValid())
			{
				OnEnemyHitNiagara.ExecuteIfBound(HitNiagara.PrimaryAssetName, GetActorLocation());
			}
		}
	}
	if (bLethal)
	{
		if (IsSameLife())
		{
			SetActorEnableCollision(false);
		}
		// EndPlay가 원래 바인딩을 지워도 이미 확정한 두 통지는 현재 커밋이 책임집니다.
		DeathListeners.Broadcast(this, Generation);
		if (bNotifyReward)
		{
			RewardListeners.Broadcast(RewardSnapshot);
			if (UPlayerExperienceComponent* Experience = RewardFallback.Get())
			{
				Experience->TrySettleEnemyReward(RewardSnapshot);
			}
		}
		if (UWorld* WorldForDetachedCue = DetachedWorld.Get(); WorldForDetachedCue && !WorldForDetachedCue->bIsTearingDown)
		{
			UEffectSubsystem::PlayCueWithLegacyFallback(
				WorldForDetachedCue, ActiveCue, HitSound, HitNiagara, LethalLocation, false);
		}
	}
	return Result;
}

float ABaseEnemyCharacter::InternalTakeRadialDamage(float Damage, const FRadialDamageEvent& Event,
	AController* EventInstigator, AActor* DamageCauser)
{
	return NotifyingDamageEvent == &Event ? Damage : Super::InternalTakeRadialDamage(Damage, Event, EventInstigator, DamageCauser);
}

bool ABaseEnemyCharacter::DeferPoolReturn()
{
	if (!IsCombatHitInProgress())
	{
		return false;
	}
	DeferredPoolReturnGeneration = ActivationGeneration;
	return true;
}

void ABaseEnemyCharacter::FinishCombatHit(const FCombatHitResult& Hit)
{
	const uint32 DeferredGeneration = DeferredPoolReturnGeneration;
	DeferredPoolReturnGeneration = 0;
	if (Hit.Target.ActivationGeneration != ActivationGeneration || (!Hit.bKilled && DeferredGeneration != ActivationGeneration))
	{
		return;
	}
	if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		Pool->ReturnPoolActor(this);
	}
	// 풀 미소속(레벨 배치·테스트 스폰) 적도 사망 시 부착된 상태이상과 지속 연출을 즉시 정리
	if (Hit.bKilled && !IsActorBeingDestroyed() && IsValid(StatusEffectComp))
	{
		StatusEffectComp->ClearAllEffects();
	}
}

void ABaseEnemyCharacter::UpdateStunState()
{
	static const FGameplayTag StunTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Combat.Status.Stunned")), false);
	const bool bShouldStun = IsCombatReady() && StunTag.IsValid() && StatusEffectComp->HasStatus(StunTag);
	if (bStunned == bShouldStun)
	{
		return;
	}
	bStunned = bShouldStun;
	if (!IsCombatReady())
	{
		return;
	}

	if (PreparedAssetLease)
	{
		if (bStunned)
		{
			StopPreparedPursuit();
		}
		else
		{
			SchedulePreparedPursuit();
		}
		return;
	}

	// 행동 정지와 기존 공격 쿨다운 일시 정지
	AAIController* AI = Cast<AAIController>(GetController());
	UBrainComponent* Brain = AI ? AI->GetBrainComponent() : nullptr;
	if (bStunned)
	{
		if (Brain)
		{
			Brain->PauseLogic(TEXT("스턴"));
		}
		if (AI)
		{
			AI->StopMovement();
		}
		GetCharacterMovement()->StopMovementImmediately();
		GetWorldTimerManager().PauseTimer(AttackTimerHandle);
		return;
	}

	// 같은 활성 상태에서 행동과 공격 쿨다운 복원
	const uint32 Generation = ActivationGeneration;
	if (Brain)
	{
		Brain->ResumeLogic(TEXT("스턴 해제"));
	}
	if (!IsCombatReady() || ActivationGeneration != Generation || bStunned)
	{
		return;
	}
	if (GetWorldTimerManager().IsTimerPaused(AttackTimerHandle))
	{
		GetWorldTimerManager().UnPauseTimer(AttackTimerHandle);
	}
	else if (bCanAttack)
	{
		AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::ResetAttack);
	}
}

void ABaseEnemyCharacter::HandleStatusChanged(FGameplayTag StatusTag, int32 StackCount)
{
	UpdateStunState();
	if (PreparedAssetLease && IsCombatReady())
	{
		RefreshPreparedContactRate();
	}
	const auto CalculateStat = [](float BaseValue, float FlatDelta, float Multiplier)
	{
		const double Adjusted = FMath::Max(0.0, static_cast<double>(BaseValue) + FlatDelta) * Multiplier;
		return static_cast<float>(FMath::Min(Adjusted, static_cast<double>(MAX_flt)));
	};

	// 실제 이동속도 반영
	float FlatDelta = 0.f;
	float Multiplier = 1.f;
	StatusEffectComp->GetStatAdjustment(ECombatStatusStat::MoveSpeed, FlatDelta, Multiplier);
	GetCharacterMovement()->MaxWalkSpeed = bStunned ? 0.f : CalculateStat(MoveSpeed, FlatDelta, Multiplier);
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] 상태 반영 대상=%s 상태=%s 스택=%d 이동속도=%.2f"),
		*GetName(), *StatusTag.ToString(), StackCount, GetCharacterMovement()->MaxWalkSpeed);

	// 공격·방어 스탯의 보정 계산 기록
	const auto LogAdjustedStat = [this, &StatusTag, &CalculateStat, StackCount](
		ECombatStatusStat Stat, const TCHAR* StatName, float BaseValue)
	{
		float StatFlatDelta = 0.f;
		float StatMultiplier = 1.f;
		if (StatusEffectComp->GetStatAdjustment(Stat, StatFlatDelta, StatMultiplier))
		{
			const float Adjusted = CalculateStat(BaseValue, StatFlatDelta, StatMultiplier);
			UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] 상태이상 %s 대상=%s 상태=%s 스택=%d 기준=%.2f 증감=%+.2f 계산값=%.2f"),
				StatName, *GetName(), *StatusTag.ToString(), StackCount, BaseValue, Adjusted - BaseValue, Adjusted);
		}
	};
	const float AttackSpeed = FMath::IsFinite(AttackCooldown) && AttackCooldown > 0.f
		? static_cast<float>(FMath::Min(1.0 / AttackCooldown, static_cast<double>(MAX_flt))) : 0.f;
	LogAdjustedStat(ECombatStatusStat::AttackPower, TEXT("공격력"), PreparedContactDamage);
	LogAdjustedStat(ECombatStatusStat::Defense, TEXT("방어력"), BaseDefense);
	LogAdjustedStat(ECombatStatusStat::AttackSpeed, TEXT("공격속도(회/초)"), AttackSpeed);
}

void ABaseEnemyCharacter::OnAttackBeginOverlap(
	UPrimitiveComponent* OverlappedComponent, 
	AActor* OtherActor, 
	UPrimitiveComponent* OtherComp, 
	int32 OtherBodyIndex, 
	bool bFromSweep, 
	const FHitResult& SweepResult)
{
	if (PreparedAssetLease)
	{
		SchedulePreparedContact(0.f);
		return;
	}
	if (HasAuthority() && IsCombatReady() && !bStunned && bCanAttack && !GetWorldTimerManager().TimerExists(AttackTimerHandle))
	{
		// 같은 틱의 겹침 목록 갱신 후 첫 대상 선택
		AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::ResetAttack);
	}
}

double ABaseEnemyCharacter::GetCombatDefense() const
{
	float Flat = 0.f;
	float Multiplier = 1.f;
	StatusEffectComp->GetStatAdjustment(ECombatStatusStat::Defense, Flat, Multiplier);
	return FMath::Max(0.0, static_cast<double>(BaseDefense) + Flat) * Multiplier;
}

void ABaseEnemyCharacter::DelegateBindng()
{
	AttackRangeCollision->OnComponentBeginOverlap.AddUniqueDynamic(this, &ABaseEnemyCharacter::OnAttackBeginOverlap);
	AttackRangeCollision->OnComponentEndOverlap.AddUniqueDynamic(this, &ABaseEnemyCharacter::OnAttackEndOverlap);
}

void ABaseEnemyCharacter::DelegateUnbinding()
{
	AttackRangeCollision->OnComponentBeginOverlap.RemoveDynamic(this, &ABaseEnemyCharacter::OnAttackBeginOverlap);
	AttackRangeCollision->OnComponentEndOverlap.RemoveDynamic(this, &ABaseEnemyCharacter::OnAttackEndOverlap);
}

AActor* ABaseEnemyCharacter::FindNearestAttackTarget() const
{
	// Actor 단위 겹침 후보 수집
	TArray<AActor*> Overlapping;
	AttackRangeCollision->GetOverlappingActors(Overlapping);

	AActor* Nearest = nullptr;
	double NearestDistanceSquared = TNumericLimits<double>::Max();
	for (AActor* Candidate : Overlapping)
	{
		if (!IsValid(Candidate) || Candidate->IsActorBeingDestroyed() || !Candidate->CanBeDamaged())
		{
			continue;
		}
		const APlayerCharacter* Player = Cast<APlayerCharacter>(Candidate);
		const UPlayerHealthComponent* PlayerHealth = Player ? Player->GetPlayerHealthComp() : nullptr;
		const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(Candidate);
		const bool bValidPlayer = PlayerHealth && !PlayerHealth->GetIsDead() && !PlayerHealth->GetIsInvincible();
		if (!bValidPlayer && !(Pet && Pet->IsPetReady() && Pet->IsPetAlive()))
		{
			continue;
		}

		if (PreparedAssetLease && !IsWithinPreparedContact(*CastChecked<ACharacter>(Candidate)))
		{
			continue;
		}
		const double DistanceSquared = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
		if (DistanceSquared < NearestDistanceSquared || (Nearest && DistanceSquared == NearestDistanceSquared
			&& Candidate->GetFName().LexicalLess(Nearest->GetFName())))
		{
			Nearest = Candidate;
			NearestDistanceSquared = DistanceSquared;
		}
	}
	return Nearest;
}

void ABaseEnemyCharacter::TryAttackNearestTarget()
{
	if (!HasAuthority() || !IsCombatReady() || bStunned || !bCanAttack)
	{
		return;
	}
	AActor* Target = FindNearestAttackTarget();
	if (!Target)
	{
		return;
	}

	// 쓰기 불가 상태에서는 쿨다운을 쓰지 않고 겹침을 다시 평가합니다.
	FCombatAttackSpec Spec;
	Spec.AttackInstanceId = FGuid::NewGuid();
	Spec.DamageBeforeTargetModifiers = PreparedContactDamage;
	Spec.DamageContext.Element = PreparedContactElement;
	Spec.DamageContext.Origin = ECombatAttackOrigin::Contact;
	Spec.DamageContext.SourceActor = this;
	Spec.DamageContext.SourceController = GetInstigatorController();
	FCombatHitRequest Request = FCombatHitRequest::Issue(FCombatTargetRef::Capture(Target), Spec.AttackInstanceId);
	Request.DamageCauser = this;
	if (!FCombatHitResolver::CanReceiveHit(Request, Spec))
	{
		AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::ResetAttack);
		return;
	}

	// 피해 전달 중 재진입을 막기 위해 먼저 쿨다운 예약
	const uint32 AttackGeneration = ActivationGeneration;
	bCanAttack = false;
	GetWorldTimerManager().SetTimer(AttackTimerHandle, this, &ABaseEnemyCharacter::ResetAttack, AttackCooldown, false);
	const FString TargetName = Target->GetName();
	const FString SourceName = GetName();
	const FCombatHitResult Hit = FCombatHitResolver::ResolveHit(Request, Spec);
	if (!Hit.bAcceptedHit && IsValid(this) && IsCombatReady() && ActivationGeneration == AttackGeneration)
	{
		// 수신자가 거부하면 같은 활성 세대의 예약만 취소
		GetWorldTimerManager().ClearTimer(AttackTimerHandle);
		bCanAttack = true;
		if (!bStunned)
		{
			AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::ResetAttack);
		}
	}
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] 최근접 접촉 대상=%s 적=%s 적용=%.2f"),
		*TargetName, *SourceName, Hit.AppliedDamage);
}

void ABaseEnemyCharacter::ResetAttack()
{
	if (!IsCombatReady() || bStunned)
	{
		return;
	}
	bCanAttack = true;
	TryAttackNearestTarget();
}
