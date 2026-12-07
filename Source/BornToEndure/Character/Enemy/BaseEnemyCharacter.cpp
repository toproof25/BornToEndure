/**
 * @file BaseEnemyCharacter.cpp
 * @brief 적의 활성화별 준비와 공통 피해 및 사망 보상 처리를 관리합니다.
 */
#include "Character/Enemy/BaseEnemyCharacter.h"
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
#include "Components/CapsuleComponent.h"
#include "TimerManager.h"
#include "Components/BoxComponent.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/EnemyDataAsset.h"
#include "Component/ElementCombatComponent.h"
#include "Data/CombatDamageEvent.h"
#include "Engine/AssetManager.h"
#include "Data/EnemyDataAsset.h"
#include "Core/BornToEndureGameModeBase.h"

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
}

void ABaseEnemyCharacter::InitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues)
{
	TryInitializeEnemy(EnemyData, DifficultyValues);
}

bool ABaseEnemyCharacter::TryInitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues)
{
	if (bDamageInProgress)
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

	BaseDefenseForStatusLog = FMath::IsFinite(EnemyData.DefensePower) ? FMath::Max(0.f, EnemyData.DefensePower) : 0.f;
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


	// EnemySpawnDiretor에서 미리 로드된 EnemyDataAsset을 가져와서 Mesh와 Material 설정
	if (CurrentEnemyDataAsset)
	{
		//UEnemyDataAsset* EnemyDataAsset = Cast<UEnemyDataAsset>(EnemyData.EnemyPrimaryDataAsset.Get());
		USkeletalMesh* DA_Mesh = CurrentEnemyDataAsset->EnemyMesh.Get();
		UMaterialInterface* DA_Material = CurrentEnemyDataAsset->EnemyMaterial.Get();

		GetMesh()->EmptyOverrideMaterials(); /// 기존에 사용하던 Material 제거
		GetMesh()->SetSkeletalMesh(DA_Mesh);
		GetMesh()->SetMaterial(0, DA_Material);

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

	UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P05][EndPlay] 종료 상태 정리 대상=%s"), *GetName());
	StatusEffectComp->ClearAllEffects();
	StatusEffectComp->OnStatusChanged.RemoveAll(this);
	OnEnemyDeathConfirmed.Clear();
    Super::EndPlay(EndPlayReason);
}

// 스폰(활성화)될 때 ObjectPoolSubsystem에서 호출되는 함수로, 초기화 및 활성화 로직 구현
void ABaseEnemyCharacter::ActivateActor_Implementation()
{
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
	AppliedAttackIds.Reset();
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	SetActorEnableCollision(false);
	SetActorHiddenInGame(false);
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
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
	if (ABaseEnemyAIController* AI = Cast<ABaseEnemyAIController>(GetController()))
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
	bEnemyActive = false;
	bStunned = false;
	bCombatDataReady = false;
	bEnemyDataInitialized = false;
	bCanAttack = false;
	if (++ActivationGeneration == 0)
	{
		++ActivationGeneration;
	}
	AppliedAttackIds.Reset();
	UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P05][DeactivateActor] 풀 반환 상태 정리 대상=%s 현재세대=%u"), *GetName(), ActivationGeneration);
	StatusEffectComp->ClearAllEffects();
	// 제거(비활성화)될 때 ObjectPoolSubsystem에서 호출되는 함수

	GetWorldTimerManager().ClearTimer(AttackTimerHandle);

    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);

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
    }

	DelegateUnbinding();

    UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][DeactivateActor] 비활성화 적=%s"), *GetName());
}

bool ABaseEnemyCharacter::CanAcceptCombatHit(const FCombatTargetRef& Target, const FGuid& AttackId) const
{
	return !bDamageInProgress && AttackId.IsValid() && Target.Actor.Get() == this && Target.IsCurrent()
		&& !AppliedAttackIds.Contains(AttackId);
}

bool ABaseEnemyCharacter::TryApplyWeaponStatus(const FCombatStatusEffectSpec& EffectSpec, const FCombatDamageContext& Context)
{
	return TryApplyStatusEffects(EffectSpec, Context);
}

bool ABaseEnemyCharacter::TryApplyStatusEffects(const FCombatStatusEffectSpec& EffectSpec, const FCombatDamageContext& Context)
{
	if (Context.Target.Actor.Get() != this || !Context.Target.IsCurrent() || !IsValid(StatusEffectComp))
	{
		return false;
	}

	// 발동이 확정된 상태 정의 전달
	return StatusEffectComp->TryApplyStatus(EffectSpec, Context, MaxHealth);
}

float ABaseEnemyCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!IsCombatReady() || !CanBeDamaged() || bDamageInProgress || !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const FCombatDamageEvent* CombatEvent = DamageEvent.IsOfType(FCombatDamageEvent::ClassID)
		? &static_cast<const FCombatDamageEvent&>(DamageEvent) : nullptr;
	const FCombatDamageContext* Context = CombatEvent ? &CombatEvent->Context : nullptr;
	if (Context)
	{
		if (!CanAcceptCombatHit(Context->Target, Context->AttackId))
		{
			UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][TakeDamage] 문맥 거부 적=%s 세대=%u 공격=%s"), *GetName(), ActivationGeneration, *Context->AttackId.ToString());
			return 0.f;
		}
	}
	TGuardValue<bool> DamageGuard(bDamageInProgress, true);
	if (Context)
	{
		AppliedAttackIds.Add(Context->AttackId);
	}

	// 유효 명중 기록 및 수신자 저항 반영
	FCombatHitResult* const CapturedResult = CombatEvent ? CombatEvent->CapturedResult : nullptr;
	if (CapturedResult)
	{
		CapturedResult->bAcceptedHit = true;
	}
	const FGameplayTag Element = Context ? Context->Element : FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	const float Resolved = ResolveDamage(DamageAmount, Element);
	const float Applied = FMath::Min(CurrentHealth, Resolved);
	if (Applied <= 0.f)
	{
		if (Context && Context->Origin == ECombatAttackOrigin::DamageOverTime)
		{
			UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P05][TakeDamage] 적용 피해 없음 대상=%s 세대=%u 공격=%s 요청=%.2f 적용=0 HP=%.2f"),
				*GetName(), ActivationGeneration, *Context->AttackId.ToString(), DamageAmount, CurrentHealth);
		}
		return 0.f;
	}
	const uint32 DamageGeneration = ActivationGeneration;
	CurrentHealth = FMath::Max(0.f, CurrentHealth - Applied);

	// 외부 피해 콜백 전에 해당 세대의 실제 피해 보존
	if (CapturedResult)
	{
		CapturedResult->AppliedDamage = Applied;
		UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P07][M01] HP 감소 기록 공격=%s 적=%s 세대=%u 적용=%.2f"),
			*CapturedResult->AttackId.ToString(), *GetName(), DamageGeneration, Applied);
	}

	const bool bPetSource = Context && Context->SourcePetInstanceId.IsValid() && !Context->SourcePetRowName.IsNone();
	if (bPetSource)
	{
		EnemyRewardPayload.RegisterDamage(Context->SourcePetRowName, Applied);
	}
	const bool bLethal = CurrentHealth <= 0.f;
	if (bLethal)
	{
		bCombatDataReady = false;
		EnemyRewardPayload.KillerPetId = bPetSource ? Context->SourcePetRowName : NAME_None;
	}
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][TakeDamage] 피해 반영 적=%s 세대=%u 공격=%s 속성=%s 원본=%.2f 저항후=%.2f 적용=%.2f HP=%.2f Pet=%s"),
		*GetName(), DamageGeneration, Context ? *Context->AttackId.ToString() : TEXT("일반"), *Element.ToString(), DamageAmount, Resolved, Applied, CurrentHealth,
		Context ? *Context->SourcePetInstanceId.ToString() : TEXT("없음"));
	if (Context && Context->Origin == ECombatAttackOrigin::DamageOverTime)
	{
		UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P05][TakeDamage] 주기 피해 반영 대상=%s 세대=%u 공격=%s 요청=%.2f 적용=%.2f HP=%.2f"),
			*GetName(), ActivationGeneration, *Context->AttackId.ToString(), DamageAmount, Applied, CurrentHealth);
	}
	Super::TakeDamage(Applied, DamageEvent, EventInstigator, DamageCauser);
	if (ActivationGeneration != DamageGeneration || IsActorBeingDestroyed())
	{
		if (CapturedResult)
		{
			UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P07][M01] 피해 콜백 후 대상 무효 공격=%s 이전세대=%u 현재세대=%u 파괴중=%d"),
				*CapturedResult->AttackId.ToString(), DamageGeneration, ActivationGeneration, IsActorBeingDestroyed());
		}
		return Applied;
	}
	if (HitEnemySoundId.IsValid())
	{
		OnEnemyHitSound.ExecuteIfBound(HitEnemySoundId.PrimaryAssetName, GetActorLocation());
	}
	if (HitEnemyNiagaraId.IsValid())
	{
		OnEnemyHitNiagara.ExecuteIfBound(HitEnemyNiagaraId.PrimaryAssetName, GetActorLocation());
	}
	if (ActivationGeneration == DamageGeneration && bLethal)
	{
		HandleDeath(bPetSource, CapturedResult);
	}
	return Applied;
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
	LogAdjustedStat(ECombatStatusStat::AttackPower, TEXT("공격력"), 10.f);
	LogAdjustedStat(ECombatStatusStat::Defense, TEXT("방어력"), BaseDefenseForStatusLog);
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
	if (HasAuthority() && IsCombatReady() && !bStunned && bCanAttack && !GetWorldTimerManager().TimerExists(AttackTimerHandle))
	{
		// 같은 틱의 겹침 목록 갱신 후 첫 대상 선택
		AttackTimerHandle = GetWorldTimerManager().SetTimerForNextTick(this, &ABaseEnemyCharacter::ResetAttack);
	}
}

float ABaseEnemyCharacter::ResolveDamage(float DamageAmount, const FGameplayTag& ElementTag)
{
	return ElementCombatComp->CalculateDamageWithElementResistance(DamageAmount, ElementTag);
}

void ABaseEnemyCharacter::DelegateBindng()
{
	AttackRangeCollision->OnComponentBeginOverlap.AddUniqueDynamic(this, &ABaseEnemyCharacter::OnAttackBeginOverlap);
}

void ABaseEnemyCharacter::DelegateUnbinding()
{
	AttackRangeCollision->OnComponentBeginOverlap.RemoveDynamic(this, &ABaseEnemyCharacter::OnAttackBeginOverlap);
}

void ABaseEnemyCharacter::HandleDeath(bool bGrantPetReward, FCombatHitResult* CapturedResult)
{
	if (bDeathHandled || !bEnemyActive)
	{
		return;
	}
	const uint32 DeathGeneration = ActivationGeneration;
	const FEnemyRewardPayload RewardSnapshot = EnemyRewardPayload;
	bDeathHandled = true;
	bCombatDataReady = false;
	bCanAttack = false;
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	SetActorEnableCollision(false);
	// 충돌 해제 콜백에서도 반환·재사용될 수 있으므로 이전 사망 처리를 이어가지 않습니다.
	if (IsActorBeingDestroyed() || ActivationGeneration != DeathGeneration)
	{
		if (CapturedResult)
		{
			UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P07][M01] 사망 확정 전 대상 무효 공격=%s 이전세대=%u 현재세대=%u 파괴중=%d"),
				*CapturedResult->AttackId.ToString(), DeathGeneration, ActivationGeneration, IsActorBeingDestroyed());
		}
		return;
	}

	// 보상 방송 전에 해당 활성화 세대의 처치 확정
	LastKilledGeneration = DeathGeneration;
	if (CapturedResult)
	{
		CapturedResult->bKilled = true;
		UE_LOG(LogBaseEnemyCharacter, Verbose, TEXT("[ABaseEnemyCharacter] [P07][M01] 처치 결과 확정 공격=%s 적=%s 세대=%u"),
			*CapturedResult->AttackId.ToString(), *GetName(), DeathGeneration);
	}
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P03][HandleDeath] 사망 확정 적=%s 세대=%u Pet보상=%d"), *GetName(), DeathGeneration, bGrantPetReward);

	// 보상 조건과 무관하게 네이티브 확정 사망 알림 먼저 방송
	OnEnemyDeathConfirmed.Broadcast(this, DeathGeneration);
	if (IsActorBeingDestroyed() || ActivationGeneration != DeathGeneration)
	{
		return;
	}
	if (bGrantPetReward)
	{
		OnEnemyKilled.Broadcast(RewardSnapshot);
	}
	if (IsActorBeingDestroyed() || ActivationGeneration != DeathGeneration)
	{
		return;
	}
	if (UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		Pool->ReturnPoolActor(this);
	}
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

	// 쿨다운을 먼저 예약해 피격 콜백 재진입 차단
	bCanAttack = false;
	GetWorldTimerManager().SetTimer(AttackTimerHandle, this, &ABaseEnemyCharacter::ResetAttack, AttackCooldown, false);
	const FString TargetName = Target->GetName();
	const float Applied = UGameplayStatics::ApplyDamage(Target, 10.f, GetInstigatorController(), this, UDamageType::StaticClass());
	UE_LOG(LogBaseEnemyCharacter, Display, TEXT("[ABaseEnemyCharacter] [P04][TryAttackNearestTarget] 최근접 대상 공격 적=%s 대상=%s 적용=%.2f"),
		*GetName(), *TargetName, Applied);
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
