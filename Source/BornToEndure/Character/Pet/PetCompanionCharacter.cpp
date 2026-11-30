/**
 * @file PetCompanionCharacter.cpp
 * @brief Pet 캐릭터에 데이터 에셋을 적용하고 추적과 전투 컴포넌트를 연결합니다.
 */
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/CombatStatusEffectComponent.h"

#include "Character/Pet/PetCompanionAIController.h"
#include "Character/Player/PlayerCharacter.h"
#include "Data/CombatDamageEvent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SphereComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h" 
#include "Component/PetCombatComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PetItemComponent.h"
#include "Data/PetBaseDataAsset.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Data/PetItemDataAsset.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Stat/PetStatTypes.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"

APetCompanionCharacter::APetCompanionCharacter()
{
	StatusEffectComp = CreateDefaultSubobject<UCombatStatusEffectComponent>(TEXT("StatusEffectComponent"));
	StatusEffectComp->OnStatusChanged.AddUObject(this, &APetCompanionCharacter::HandleStatusChanged);

	PrimaryActorTick.bCanEverTick = false;

	// AI Controller 설정
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	AIControllerClass = APetCompanionAIController::StaticClass();

	// Movement 설정
	bUseControllerRotationYaw = false;
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->bOrientRotationToMovement = true;
		GetCharacterMovement()->RotationRate = FRotator(0.f, 500.f, 0.f);
		GetCharacterMovement()->MaxWalkSpeed = 400.f;
	}

	// 각종 컴포넌트 생성
	PetStatComp = CreateDefaultSubobject<UPetStatComponent>(TEXT("PetStatComponent"));
	PetItemComp = CreateDefaultSubobject<UPetItemComponent>(TEXT("PetItemComponent"));
	PetCombatComp = CreateDefaultSubobject<UPetCombatComponent>(TEXT("PetCombatComponent"));

	// 콜리전 설정 (탐지용으로만 설정)
	DetectionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("DetectionSphere"));
	DetectionSphere->SetupAttachment(RootComponent);
	DetectionSphere->SetSphereRadius(800.f);
	DetectionSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

}

void APetCompanionCharacter::BeginPlay()
{
	Super::BeginPlay();

	// 컴포넌트 간 델리게이트 연결
	BindComponentDelegates();
}


void APetCompanionCharacter::InitializeFromDataAsset(FName RowName, UPetBaseDataAsset* NewPetBaseData)
{
	const FGuid InstanceId = PetInstanceId.IsValid() ? PetInstanceId : FGuid::NewGuid();
	APawn* PlayerPawn = FollowPawn.IsValid() ? FollowPawn.Get() : Cast<APawn>(GetOwner());
	if (TryInitializePet(RowName, NewPetBaseData, PlayerPawn, InstanceId))
	{
		SetFollowOwner(PlayerPawn);
	}
}

bool APetCompanionCharacter::TryInitializePet(FName RowName, UPetBaseDataAsset* Data, APawn* InFollowPawn, const FGuid& InstanceId,
	TSharedPtr<const FWeaponEffectAssetLease> Lease)
{
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 요청 Pet=%s GUID=%s 행=%s DA=%s Owner=%s World=%s"),
		*GetName(), *InstanceId.ToString(), *RowName.ToString(), *GetPathNameSafe(Data), *GetNameSafe(InFollowPawn), *GetNameSafe(GetWorld()));

	if (bEndingPlay || bInitializing || IsActorBeingDestroyed())
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 거부 Pet=%s 사유=종료 또는 재진입"), *GetName());
		return false;
	}
	if (bPetReady)
	{
		const bool bSameRequest = PetRowName == RowName && PetBaseData == Data && PetInstanceId == InstanceId;
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 재호출 Pet=%s 동일입력=%d 무기재지급=0"),
			*GetName(), bSameRequest);
		return bSameRequest;
	}

	TGuardValue<bool> InitializingGuard(bInitializing, true);
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UItemPoolSubsystem* Items = GameInstance ? GameInstance->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!World || !Items || !IsValid(Data) || RowName.IsNone() || !InstanceId.IsValid()
		|| !PetStatComp || !PetItemComp || !PetCombatComp || !GetMesh() || !GetCharacterMovement()
		|| (InFollowPawn && (!IsValid(InFollowPawn) || InFollowPawn->GetWorld() != World || InFollowPawn->IsActorBeingDestroyed())))
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 실패 Pet=%s 사유=필수 입력 또는 컴포넌트"), *GetName());
		return false;
	}

	USkeletalMesh* LoadedPetMesh = Lease ? Data->PetMesh.Get() : Data->PetMesh.LoadSynchronous();
	UBehaviorTree* Tree = Lease ? Data->BehaviorTree.Get() : Data->BehaviorTree.LoadSynchronous();
	if (!LoadedPetMesh || !Tree || !Tree->BlackboardAsset || !Items->GetWeaponItemDataRowByID(Data->StartWeaponID))
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 실패 Pet=%s Mesh=%s BT=%s 시작무기=%s"),
			*GetName(), *GetNameSafe(LoadedPetMesh), *GetNameSafe(Tree), *Data->StartWeaponID.ToString());
		return false;
	}

	BindComponentDelegates();
	PetStatComp->InitializeBaseStats(Data->BaseStats);
	GetMesh()->SetSkeletalMesh(LoadedPetMesh);
	GetCharacterMovement()->MaxWalkSpeed = PetStatComp->GetFinalStat(EPetStatType::MoveSpeed);
	const bool bStarterEquipped = Lease
		? PetItemComp->TryAddPreparedStarterWeapon(Data->StartWeaponID, MoveTemp(Lease))
		: PetItemComp->TryAddStarterWeapon(FItemDataHandle(EItemType::Weapon, Data->StartWeaponID));
	if (!bStarterEquipped)
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 준비 실패 Pet=%s 사유=시작 무기"), *GetName());
		return false;
	}

	PetRowName = RowName;
	PetBaseData = Data;
	PetInstanceId = InstanceId;
	FollowPawn = InFollowPawn;
	bPetReady = true;
	PetStatComp->InitializeHealthFromBase();
	if (PetStatComp->GetCurrentHealth() <= 0.f)
	{
		EnterDowned();
	}
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][TryInitializePet] 데이터 준비 완료 Pet=%s GUID=%s 행=%s Mesh=%s Owner준비=%d 무기=%s"),
		*GetName(), *PetInstanceId.ToString(), *PetRowName.ToString(), *GetPathNameSafe(LoadedPetMesh), FollowPawn.IsValid(),
		*GetNameSafe(PetCombatComp->DefaultWeaponClassTest.Get()));
	return true;
}

bool APetCompanionCharacter::IsPetReady() const
{
	return bPetReady && !bInitializing && !bEndingPlay && !IsActorBeingDestroyed()
		&& FollowPawn.IsValid() && !FollowPawn->IsActorBeingDestroyed();
}


bool APetCompanionCharacter::IsPetAlive() const
{
	return LifeState == EPetLifeState::Alive && (!bPetReady || PetStatComp->GetCurrentHealth() > 0.f);
}

float APetCompanionCharacter::Heal(float Amount)
{
	if (!HasAuthority() || !IsPetReady() || !IsPetAlive() || bDamageInProgress)
	{
		return 0.f;
	}

	// 회복 적용 및 HP 변경 알림
	const float Applied = PetStatComp->ApplyHealthHealing(Amount);
	if (Applied > 0.f)
	{
		TGuardValue<bool> HealthGuard(bDamageInProgress, true);
		OnPetHealthChanged.Broadcast(this, PetStatComp->GetCurrentHealth(),
			PetStatComp->GetFinalStat(EPetStatType::MaxHealth));
	}
	return Applied;
}

void APetCompanionCharacter::BindComponentDelegates()
{
	if (!PetStatComp || !PetCombatComp || bEndingPlay)
	{
		return;
	}

	if (!CombatStatChangedHandle.IsValid())
	{
		CombatStatChangedHandle = PetStatComp->OnStatChanged.AddUObject(PetCombatComp, &UPetCombatComponent::OnStatChanged);
	}
	if (!MovementStatChangedHandle.IsValid())
	{
		MovementStatChangedHandle = PetStatComp->OnStatChanged.AddUObject(this, &APetCompanionCharacter::HandlePetStatChanged);
	}
	PetCombatComp->SetProviders(
		TScriptInterface<IPetStatProviderInterface>(PetStatComp),
		TScriptInterface<IPetItemProviderInterface>(PetItemComp));
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][BindComponentDelegates] 연결 확인 Pet=%s Combat구독=%d 이동구독=%d"),
		*GetName(), CombatStatChangedHandle.IsValid(), MovementStatChangedHandle.IsValid());
}

void APetCompanionCharacter::HandlePetStatChanged(EPetStatType StatType, float NewValue)
{
	if (bEndingPlay)
	{
		return;
	}
	if (StatType == EPetStatType::MoveSpeed && IsPetAlive())
	{
		GetCharacterMovement()->MaxWalkSpeed = NewValue;
	}
	if (StatType == EPetStatType::MaxHealth && bPetReady)
	{
		const float Health = PetStatComp->GetCurrentHealth();
		if (Health <= 0.f)
		{
			EnterDowned();
		}
		OnPetHealthChanged.Broadcast(this, Health, NewValue);
	}
}

bool APetCompanionCharacter::IsFriendlyDamage(const FCombatDamageContext* Context,
	AController* EventInstigator, AActor* DamageCauser) const
{
	const auto IsFriendly = [](const AActor* Actor)
	{
		return IsValid(Actor) && (Actor->IsA<APlayerCharacter>() || Actor->IsA<APetCompanionCharacter>());
	};
	if (Context && (Context->SourcePetInstanceId.IsValid() || IsFriendly(Context->SourceActor.Get())
		|| (Context->SourceController.IsValid() && IsFriendly(Context->SourceController->GetPawn()))))
	{
		return true;
	}
	return (EventInstigator && IsFriendly(EventInstigator->GetPawn()))
		|| IsFriendly(DamageCauser) || (DamageCauser && IsFriendly(DamageCauser->GetOwner()));
}

float APetCompanionCharacter::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	// 피해 수신 상태와 공격 출처 검증
	if (!HasAuthority() || !IsPetReady() || !IsPetAlive() || !CanBeDamaged() || bDamageInProgress
		|| !FMath::IsFinite(DamageAmount) || DamageAmount <= 0.f)
	{
		return 0.f;
	}
	const FCombatDamageContext* Context = DamageEvent.IsOfType(FCombatDamageEvent::ClassID)
		? &static_cast<const FCombatDamageEvent&>(DamageEvent).Context : nullptr;
	if ((Context && (Context->Target.Actor.Get() != this || !Context->Target.IsCurrent()))
		|| IsFriendlyDamage(Context, EventInstigator, DamageCauser))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[APetCompanionCharacter] [P04][TakeDamage] 피해 거부 Pet=%s"), *GetName());
		if (Context && (!Context->StatusEffects.IsEmpty() || Context->Origin == ECombatAttackOrigin::DamageOverTime))
		{
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][TakeDamage] 피해 거부 Pet=%s 공격=%s 사유=%s"),
				*GetName(), *Context->AttackId.ToString(),
				Context->Target.Actor.Get() != this || !Context->Target.IsCurrent() ? TEXT("대상 무효") : TEXT("아군 피해"));
		}
		return 0.f;
	}

	// 속성 저항과 비선형 방어 반영
	TGuardValue<bool> DamageGuard(bDamageInProgress, true);
	const FGameplayTag Element = Context && Context->Element.IsValid()
		? Context->Element : FGameplayTag::RequestGameplayTag(TEXT("Combat.Element.Normal"));
	const float RawResistance = PetBaseData->ElementResistances.FindRef(Element);
	const float Resistance = FMath::IsFinite(RawResistance) ? FMath::Clamp(RawResistance, 0.f, 1.f) : 0.f;
	const double Defense = PetStatComp->GetFinalStat(EPetStatType::Defense);
	const float ResolvedDamage = static_cast<float>(DamageAmount * (1.0 - Resistance) * (100.0 / (100.0 + Defense)));
	const float Applied = PetStatComp->ApplyHealthDamage(ResolvedDamage);
	if (Applied <= 0.f)
	{
		if (Context && (!Context->StatusEffects.IsEmpty() || Context->Origin == ECombatAttackOrigin::DamageOverTime))
		{
			UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][TakeDamage] 적용 피해 없음 대상=%s GUID=%s 공격=%s 요청=%.2f 적용=0 HP=%.2f"),
				*GetName(), *PetInstanceId.ToString(), *Context->AttackId.ToString(), DamageAmount, PetStatComp->GetCurrentHealth());
		}
		return 0.f;
	}

	// 행동 상태 확정 후 외부 통지
	const float Health = PetStatComp->GetCurrentHealth();
	if (Health <= 0.f)
	{
		EnterDowned();
	}
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P04][TakeDamage] 피해 반영 Pet=%s GUID=%s 원본=%.2f 적용=%.2f HP=%.2f"),
		*GetName(), *PetInstanceId.ToString(), DamageAmount, Applied, Health);
	if (Context && (!Context->StatusEffects.IsEmpty() || Context->Origin == ECombatAttackOrigin::DamageOverTime))
	{
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][TakeDamage] 피해 반영 대상=%s GUID=%s 공격=%s 주기피해=%d 효과수=%d 요청=%.2f 적용=%.2f HP=%.2f"),
			*GetName(), *PetInstanceId.ToString(), *Context->AttackId.ToString(), Context->Origin == ECombatAttackOrigin::DamageOverTime,
			Context->StatusEffects.Num(), DamageAmount, Applied, Health);
	}
	if (!IsActorBeingDestroyed())
	{
		OnPetHealthChanged.Broadcast(this, Health, PetStatComp->GetFinalStat(EPetStatType::MaxHealth));
	}
	if (!IsActorBeingDestroyed())
	{
		Super::TakeDamage(Applied, DamageEvent, EventInstigator, DamageCauser);
	}
	// 피해 통지 이후 살아 있는 Pet에만 부착
	if (Context && IsPetReady() && IsPetAlive())
	{
		for (const FCombatStatusApplication& Application : Context->StatusEffects)
		{
			StatusEffectComp->TryApplyStatus(Application, *Context, PetStatComp->GetFinalStat(EPetStatType::MaxHealth));
		}
	}
	return Applied;
}

void APetCompanionCharacter::HandleStatusChanged(FGameplayTag StatusTag, int32 StackCount)
{
	float FlatReduction;
	float Multiplier;
	StatusEffectComp->GetMoveSpeedAdjustment(FlatReduction, Multiplier);
	if (FlatReduction == 0.f && Multiplier == 1.f)
	{
		if (StatusMoveSpeedSourceId.IsValid())
		{
			PetStatComp->RemoveModifiersForSource(StatusMoveSpeedSourceId);
			if (!bEndingPlay && !IsPetAlive())
			{
				GetCharacterMovement()->MaxWalkSpeed = PetStatComp->GetFinalStat(EPetStatType::MoveSpeed);
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][HandleStatusChanged] 상태 반영 Pet=%s 상태=%s 스택=%d 이동속도=%.2f"),
			*GetName(), *StatusTag.ToString(), StackCount, GetCharacterMovement()->MaxWalkSpeed);
		return;
	}

	// 상태이상 전용 Source 갱신
	if (!StatusMoveSpeedSourceId.IsValid())
	{
		StatusMoveSpeedSourceId = FGuid::NewGuid();
	}
	TArray<FStatModifier, TInlineAllocator<2>> Modifiers;
	if (FlatReduction > 0.f)
	{
		FStatModifier& Modifier = Modifiers.AddDefaulted_GetRef();
		Modifier.StatType = EPetStatType::MoveSpeed;
		Modifier.ModType = EStatModifierType::Additive;
		Modifier.Value = -FlatReduction;
	}
	if (Multiplier < 1.f)
	{
		FStatModifier& Modifier = Modifiers.AddDefaulted_GetRef();
		Modifier.StatType = EPetStatType::MoveSpeed;
		Modifier.ModType = EStatModifierType::Multiplicative;
		Modifier.Value = Multiplier - 1.f;
	}
	PetStatComp->ReplaceModifiersForSource(StatusMoveSpeedSourceId, Modifiers);
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][HandleStatusChanged] 상태 반영 Pet=%s 상태=%s 스택=%d 이동속도=%.2f"),
		*GetName(), *StatusTag.ToString(), StackCount, GetCharacterMovement()->MaxWalkSpeed);
}

void APetCompanionCharacter::EnterDowned()
{
	if (LifeState == EPetLifeState::Downed)
	{
		return;
	}

	// 장착·소유를 유지한 채 행동 정지
	LifeState = EPetLifeState::Downed;
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P05][EnterDowned] 행동 불능 상태 정리 Pet=%s GUID=%s"),
		*GetName(), *PetInstanceId.ToString());
	StatusEffectComp->ClearAllEffects();
	if (PetCombatComp)
	{
		PetCombatComp->ClearAttackTarget();
	}
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
	{
		AI->StopForDowned();
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P04][EnterDowned] 행동 정지 Pet=%s GUID=%s"), *GetName(), *PetInstanceId.ToString());
	OnPetLifeStateChanged.Broadcast(this, LifeState);
}

void APetCompanionCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	bPetReady = false;
	UE_LOG(LogTemp, Verbose, TEXT("[APetCompanionCharacter] [P05][EndPlay] 종료 상태 정리 대상=%s"), *GetName());
	StatusEffectComp->ClearAllEffects();
	StatusEffectComp->OnStatusChanged.RemoveAll(this);
	FollowPawn.Reset();
	if (PetStatComp)
	{
		PetStatComp->OnStatChanged.Remove(CombatStatChangedHandle);
		PetStatComp->OnStatChanged.Remove(MovementStatChangedHandle);
	}
	CombatStatChangedHandle.Reset();
	MovementStatChangedHandle.Reset();
	if (PetCombatComp)
	{
		PetCombatComp->ShutdownCombat();
	}
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
	{
		AI->UnPossess();
		if (GetWorld() && !GetWorld()->bIsTearingDown)
		{
			AI->Destroy();
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][EndPlay] 종료 정리 Pet=%s GUID=%s 원인=%d 구독잔류=0"),
		*GetName(), *PetInstanceId.ToString(), static_cast<int32>(EndPlayReason));
	Super::EndPlay(EndPlayReason);
}



void APetCompanionCharacter::OnAttack(const FVector& TargetVector)
{
	if (PetCombatComp)
	{
		PetCombatComp->OnAttack(TargetVector);
	}
}

void APetCompanionCharacter::SetFollowOwner(APawn* PlayerPawn)
{
	if (bEndingPlay || (PlayerPawn && (!IsValid(PlayerPawn) || PlayerPawn->GetWorld() != GetWorld() || PlayerPawn->IsActorBeingDestroyed())))
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P01][SetFollowOwner] Owner 설정 거부 Pet=%s"), *GetName());
		return;
	}

	FollowPawn = PlayerPawn;
	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][SetFollowOwner] Owner 설정 Pet=%s GUID=%s Owner=%s 준비=%d"),
		*GetName(), *PetInstanceId.ToString(), *GetNameSafe(PlayerPawn), IsPetReady());
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
	{
		AI->SetPlayerTarget(PlayerPawn);
	}
}


UBehaviorTree* APetCompanionCharacter::GetBehaviorTree() const
{
	if (PetBaseData && !PetBaseData->BehaviorTree.IsNull())
	{
		return PetBaseData->BehaviorTree.LoadSynchronous();
	}
	return nullptr;
}

FName APetCompanionCharacter::GetPetRowName() const
{
	return PetRowName;
}

FText APetCompanionCharacter::GetPetName() const
{
	UWorld* World = GetWorld();
	if (!World) return FText::GetEmpty();
	UItemPoolSubsystem* ItemPoolSubsystem = World ? World->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!ItemPoolSubsystem) return FText::GetEmpty();

	const FPetDataRow* PetDataRow = ItemPoolSubsystem->GetPetDataRowByID(PetRowName);
	if (PetDataRow)
		return PetDataRow->Name;
	return FText::GetEmpty();
}

TSoftObjectPtr<UTexture2D> APetCompanionCharacter::GetIcon() const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;
	UItemPoolSubsystem* ItemPoolSubsystem = World ? World->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!ItemPoolSubsystem) return nullptr;

	const FPetDataRow* PetDataRow = ItemPoolSubsystem->GetPetDataRowByID(PetRowName);
	return PetDataRow ? PetDataRow->PetIcon : TSoftObjectPtr<UTexture2D>();
}

const TMap<EPetStatType, float>& APetCompanionCharacter::GetFinalStats() const
{ 
	return PetStatComp->GetFinalStats(); 
}


const TArray<FItemDataHandle> APetCompanionCharacter::GetOwnedItemRowHandles() const
{
	return PetItemComp->GetOwnedItemRowHandles();
}

float APetCompanionCharacter::GetAttackRange() const
{
	return PetStatComp ? PetStatComp->GetFinalStat(EPetStatType::AttackRange) : 0.f;
}
