/**
 * @file PetCompanionCharacter.cpp
 * @brief Pet의 초기화와 생존 상태를 처리하고 명령 수신 및 종료를 정책에 반영합니다.
 */
#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/CombatDamageMath.h"
#include "Combat/CombatHitResolver.h"
#include "Component/CombatStatusEffectComponent.h"

#include "Character/Pet/PetCompanionAIController.h"
#include "Engine/World.h"
#include "Character/Player/PlayerCharacter.h"
#include "Data/CombatDamageEvent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SphereComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Subsystem/EffectSubsystem.h"
#include "TimerManager.h" 
#include "Component/PetCombatComponent.h"
#include "Component/PetStatComponent.h"
#include "Component/PetItemComponent.h"
#include "Component/PetManagerComponent.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/PetBaseDataAsset.h"
#include "Item/Weapon/BaseWeapon.h"
#include "Data/PetItemDataAsset.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Stat/PetStatTypes.h"
#include "BehaviorTree/BlackboardData.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Interface/PetInteractable.h"
#include "StateTree.h"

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

	// 선택된 AI 실행기 자산 1종과 메시·시작 무기 검증
	USkeletalMesh* LoadedPetMesh = Lease ? Data->PetMesh.Get() : Data->PetMesh.LoadSynchronous();
	const bool bUseStateTree = Data->UsesStateTreeExecutor();
	UBehaviorTree* LoadedBehaviorTree = nullptr;
	UStateTree* LoadedStateTree = nullptr;
	if (bUseStateTree)
	{
		LoadedStateTree = Lease ? Data->StateTree.Get() : Data->StateTree.LoadSynchronous();
	}
	else
	{
		LoadedBehaviorTree = Lease ? Data->BehaviorTree.Get() : Data->BehaviorTree.LoadSynchronous();
	}

	const bool bAIAssetValid = bUseStateTree
		? (IsValid(LoadedStateTree) && LoadedStateTree->IsReadyToRun())
		: (IsValid(LoadedBehaviorTree) && IsValid(LoadedBehaviorTree->BlackboardAsset));
	if (!LoadedPetMesh || !bAIAssetValid || !Items->GetWeaponItemDataRowByID(Data->StartWeaponID))
	{
		UE_LOG(LogTemp, Warning, TEXT("[APetCompanionCharacter] [P03][TryInitializePet] 준비 실패 Pet=%s Mesh=%s ST사용=%d BT=%s ST=%s 시작무기=%s"),
			*GetName(), *GetNameSafe(LoadedPetMesh), bUseStateTree, *GetNameSafe(LoadedBehaviorTree),
			*GetNameSafe(LoadedStateTree), *Data->StartWeaponID.ToString());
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
	CommandState.PetId = InstanceId;
	++CommandState.LifeGeneration;
	FollowPawn = InFollowPawn;
	bPetReady = true;
	PetStatComp->InitializeHealthFromBase();
	PetCombatComp->InitializeActiveSkill(Data->DefaultActiveSkill);
	PreloadOptionalPresentationAssets();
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

FPetCommandEligibility APetCompanionCharacter::BuildCommandEligibility(const FPetCommand& Command) const
{
	FPetCommandEligibility Eligibility;
	const UWorld* World = GetWorld();
	const AActor* Target = Command.Enemy.Actor.Get();
	const bool bEnemySkill = Command.Kind == EPetCommandKind::EnemySkill;
	const bool bSupportSkill = Command.Kind == EPetCommandKind::SupportSkill;

	if (Command.Kind == EPetCommandKind::Attack || bEnemySkill)
	{
		const bool bUnsetTarget = !Command.Enemy.Actor.IsValid()
			&& !Command.Enemy.Actor.IsStale()
			&& Command.Enemy.ActivationGeneration == 0;
		Eligibility.bTargetSpecified = !bUnsetTarget;
		Eligibility.bSupportedTarget = !Target || ICombatReceiver::GetSide(Target) == ECombatSide::Enemy;
		Eligibility.bTargetCurrent = Target && World
			&& UPetCombatComponent::EvaluateCombatTargetEligibility(Command.Enemy, World) == EPetTargetEligibility::Eligible;
	}

	if (bEnemySkill || bSupportSkill)
	{
		const UPetActiveSkillDataAsset* EffectiveSkill = PetCombatComp ? PetCombatComp->GetEffectiveActiveSkill() : nullptr;
		const bool bSkillMatches = EffectiveSkill
			&& !PetCombatComp->IsActiveSkillLoading()
			&& !PetCombatComp->IsActiveSkillLoadFailed()
			&& EffectiveSkill->SkillId == Command.SkillId
			&& PetCombatComp->GetActiveSkillCooldownRemaining() <= 0.f
			&& !PetCombatComp->HasActiveTimedEffectForSkill(Command.SkillId)
			&& EffectiveSkill->Target != EPetActiveSkillTarget::OwnerPlayer;

		if (bSupportSkill)
		{
			FCombatTargetRef TargetRef = Command.Enemy;
			if (!TargetRef.Actor.IsValid() && PetCombatComp)
			{
				if (const APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
				{
					TargetRef = AI->GetRetainedCombatTarget();
				}
				if (!TargetRef.Actor.IsValid())
				{
					TargetRef = FCombatTargetRef::Capture(PetCombatComp->GetCurrentTarget());
				}
			}
			Eligibility.bSkillAvailable = bSkillMatches
				&& EffectiveSkill->Target == EPetActiveSkillTarget::Self
				&& PetCombatComp->IsActiveSkillTargetEligibleIgnoringRange(*EffectiveSkill, TargetRef);
			Eligibility.bNeedsMovement = false;
		}
		else
		{
			Eligibility.bSkillAvailable = bSkillMatches;
			Eligibility.bNeedsMovement = EffectiveSkill && EffectiveSkill->Target == EPetActiveSkillTarget::Enemy
				&& Target
				&& FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) > FMath::Square(EffectiveSkill->CastRangeCm);
		}
	}
	else if (Command.Kind == EPetCommandKind::Attack && Target)
	{
		// 직접 공격의 실제 사격 지점·경계 판정은 실행 단계(Guard 1-batch / Follow 경계 예외)에서 수행
		Eligibility.bNeedsMovement = FVector::DistSquaredXY(GetActorLocation(), Target->GetActorLocation())
			> FMath::Square(GetAttackRange());
	}
	else if (Command.Kind == EPetCommandKind::Interact)
	{
		// Pet 직접 상호작용 대상의 계약 구현, 수명 토큰, 자격 및 접근 필요 여부 검증
		const bool bUnsetTarget = !Command.InteractionTarget.IsValid()
			&& !Command.InteractionTarget.IsStale()
			&& Command.InteractionLifetime == 0;
		if (bUnsetTarget)
		{
			Eligibility.bSupportedTarget = true;
			Eligibility.bTargetSpecified = false;
			Eligibility.bTargetCurrent = false;
		}
		else
		{
			Eligibility.bTargetSpecified = true;
			AActor* InteractActor = Command.InteractionTarget.Get();
			if (!IsValid(InteractActor) || InteractActor->IsActorBeingDestroyed())
			{
				Eligibility.bSupportedTarget = true;
				Eligibility.bTargetCurrent = false;
			}
			else if (const IPetInteractable* Interactable = Cast<IPetInteractable>(InteractActor))
			{
				Eligibility.bSupportedTarget = true;
				FPetInteractionQuery Query;
				const bool bSameWorld = World && !World->bIsTearingDown && InteractActor->GetWorld() == World;
				const bool bQueried = bSameWorld && Interactable->QueryPetInteraction(this, Query);
				const bool bTokenMatched = Query.LifetimeToken != 0 && Command.InteractionLifetime == Query.LifetimeToken;
				Eligibility.bTargetCurrent = bQueried && Query.bEligible && bTokenMatched;
				if (Eligibility.bTargetCurrent)
				{
					const float RangeCm = FMath::Max(0.f, Query.InteractionRangeCm);
					Eligibility.bNeedsMovement = FVector::DistSquared(GetActorLocation(), Query.ApproachLocation)
						> FMath::Square(RangeCm);
				}
			}
			else
			{
				Eligibility.bSupportedTarget = false;
				Eligibility.bTargetCurrent = false;
			}
		}
	}

	return Eligibility;
}

void APetCompanionCharacter::FinishRecall(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration, bool bArrived)
{
	if (!IsPetAlive() || !CommandState.Active.IsSet()
		|| CommandState.Active->Command.Kind != EPetCommandKind::Recall)
	{
		return;
	}

	// 현재 주문의 종결 및 결과 통지
	FPetCommandEvent Event;
	Event.Signal = bArrived ? EPetCommandSignal::Success : EPetCommandSignal::Failure;
	Event.Command = CommandState.Active->Command;
	Event.Command.OrderSequence = OrderSequence;
	Event.LifeGeneration = LifeGeneration;
	Event.ActionGeneration = ActionGeneration;
	Event.Reason = bArrived ? EPetCommandReason::None : EPetCommandReason::PathFailed;
	FPetCommandContext Context;
	Context.NowSeconds = GetWorld()->GetTimeSeconds();
	Context.bReady = IsPetReady();
	Context.bAlive = IsPetAlive();
	Context.bOwnedInWorld = IsValid(GetFollowPawn()) && GetFollowPawn()->GetWorld() == GetWorld();
	if (CommandState.Pending.IsSet())
	{
		Context.Pending = BuildCommandEligibility(CommandState.Pending.GetValue());
	}
	if (CommandState.Resume.IsSet())
	{
		Context.Resume = BuildCommandEligibility(CommandState.Resume.GetValue());
	}
	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);
	if (!Decision.Results.IsEmpty())
	{
		CommandState = MoveTemp(Decision.NextState);
		OnPetCommandResults.Broadcast(Decision.Results);
	}
}

bool APetCompanionCharacter::EnterActiveSkillCasting(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration)
{
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !IsPetAlive() || !IsPetReady() || !CommandState.Active.IsSet())
	{
		return false;
	}

	const EPetCommandKind Kind = CommandState.Active->Command.Kind;
	if ((Kind != EPetCommandKind::EnemySkill && Kind != EPetCommandKind::SupportSkill)
		|| CommandState.Active->Command.OrderSequence != OrderSequence
		|| CommandState.Active->ActionGeneration != ActionGeneration
		|| CommandState.LifeGeneration != LifeGeneration)
	{
		return false;
	}

	FPetCommandEvent Event;
	Event.Signal = EPetCommandSignal::EnterStage;
	Event.Stage = EPetCommandStage::Casting;
	Event.Command = CommandState.Active->Command;
	Event.LifeGeneration = LifeGeneration;
	Event.ActionGeneration = ActionGeneration;

	FPetCommandContext Context;
	Context.NowSeconds = World->GetTimeSeconds();
	Context.bReady = true;
	Context.bAlive = true;
	Context.bOwnedInWorld = IsValid(GetFollowPawn()) && GetFollowPawn()->GetWorld() == World;

	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);
	CommandState = MoveTemp(Decision.NextState);
	return CommandState.Active.IsSet()
		&& CommandState.Active->Stage == EPetCommandStage::Casting
		&& CommandState.Active->Command.OrderSequence == OrderSequence
		&& CommandState.Active->ActionGeneration == ActionGeneration;
}

void APetCompanionCharacter::FinishActiveSkillCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
	EPetCommandSignal Signal, EPetCommandReason Reason)
{
	const UWorld* World = GetWorld();
	if (!World || !CommandState.Active.IsSet())
	{
		return;
	}

	const EPetCommandKind Kind = CommandState.Active->Command.Kind;
	if ((Kind != EPetCommandKind::EnemySkill && Kind != EPetCommandKind::SupportSkill)
		|| CommandState.Active->Command.OrderSequence != OrderSequence
		|| CommandState.Active->ActionGeneration != ActionGeneration
		|| CommandState.LifeGeneration != LifeGeneration)
	{
		return;
	}

	// 현재 스킬 주문 종결 및 대기·재개 주문 재검증
	FPetCommandEvent Event;
	Event.Signal = Signal;
	Event.Command = CommandState.Active->Command;
	Event.LifeGeneration = LifeGeneration;
	Event.ActionGeneration = ActionGeneration;
	Event.Reason = Reason;

	FPetCommandContext Context;
	Context.NowSeconds = World->GetTimeSeconds();
	Context.bReady = IsPetReady();
	Context.bAlive = IsPetAlive();
	Context.bOwnedInWorld = IsValid(GetFollowPawn()) && GetFollowPawn()->GetWorld() == World;
	if (CommandState.Pending.IsSet())
	{
		Context.Pending = BuildCommandEligibility(CommandState.Pending.GetValue());
	}
	if (CommandState.Resume.IsSet())
	{
		Context.Resume = BuildCommandEligibility(CommandState.Resume.GetValue());
	}

	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);
	if (Decision.Results.IsEmpty())
	{
		return;
	}

	// 동기 결과 통지 전에 상태 확정 및 AI 실행기 갱신
	CommandState = MoveTemp(Decision.NextState);
	if (UsesStateTreeExecutor())
	{
		if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
		{
			AI->NotifyCommandStateChanged();
		}
	}
	OnPetCommandResults.Broadcast(Decision.Results);
}

bool APetCompanionCharacter::EnterDirectCommandStage(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
	EPetCommandStage NewStage)
{
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !IsPetAlive() || !IsPetReady() || !CommandState.Active.IsSet())
	{
		return false;
	}

	if (CommandState.Active->Command.OrderSequence != OrderSequence
		|| CommandState.Active->ActionGeneration != ActionGeneration
		|| CommandState.LifeGeneration != LifeGeneration)
	{
		return false;
	}

	if (CommandState.Active->Stage == NewStage)
	{
		return true;
	}

	// 현재 직접 명령 실행의 단계 전이 반영
	FPetCommandEvent Event;
	Event.Signal = EPetCommandSignal::EnterStage;
	Event.Stage = NewStage;
	Event.Command = CommandState.Active->Command;
	Event.LifeGeneration = LifeGeneration;
	Event.ActionGeneration = ActionGeneration;

	FPetCommandContext Context;
	Context.NowSeconds = World->GetTimeSeconds();
	Context.bReady = true;
	Context.bAlive = true;
	Context.bOwnedInWorld = IsValid(GetFollowPawn()) && GetFollowPawn()->GetWorld() == World;

	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);
	CommandState = MoveTemp(Decision.NextState);
	return CommandState.Active.IsSet()
		&& CommandState.Active->Stage == NewStage
		&& CommandState.Active->Command.OrderSequence == OrderSequence
		&& CommandState.Active->ActionGeneration == ActionGeneration;
}

void APetCompanionCharacter::FinishDirectCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
	EPetCommandKind ExpectedKind, EPetCommandSignal Signal, EPetCommandReason Reason)
{
	const UWorld* World = GetWorld();
	if (!World || !CommandState.Active.IsSet())
	{
		return;
	}

	if (CommandState.Active->Command.Kind != ExpectedKind
		|| CommandState.Active->Command.OrderSequence != OrderSequence
		|| CommandState.Active->ActionGeneration != ActionGeneration
		|| CommandState.LifeGeneration != LifeGeneration)
	{
		return;
	}

	// 현재 직접 명령 종결 및 대기·재개 주문 재검증
	FPetCommandEvent Event;
	Event.Signal = Signal;
	Event.Command = CommandState.Active->Command;
	Event.LifeGeneration = LifeGeneration;
	Event.ActionGeneration = ActionGeneration;
	Event.Reason = Reason;

	FPetCommandContext Context;
	Context.NowSeconds = World->GetTimeSeconds();
	Context.bReady = IsPetReady();
	Context.bAlive = IsPetAlive();
	Context.bOwnedInWorld = IsValid(GetFollowPawn()) && GetFollowPawn()->GetWorld() == World;
	if (CommandState.Pending.IsSet())
	{
		Context.Pending = BuildCommandEligibility(CommandState.Pending.GetValue());
	}
	if (CommandState.Resume.IsSet())
	{
		Context.Resume = BuildCommandEligibility(CommandState.Resume.GetValue());
	}

	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);
	if (Decision.Results.IsEmpty())
	{
		return;
	}

	// 동기 결과 통지 전에 상태 확정 및 AI 실행기 갱신
	CommandState = MoveTemp(Decision.NextState);
	if (UsesStateTreeExecutor())
	{
		if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
		{
			AI->NotifyCommandStateChanged();
		}
	}
	OnPetCommandResults.Broadcast(Decision.Results);
}

bool APetCompanionCharacter::SupportsPetCommands() const
{
	if (UsesStateTreeExecutor())
	{
		return true;
	}
#if WITH_DEV_AUTOMATION_TESTS
	return bSupportsPetCommandsForTest;
#else
	return false;
#endif
}

FPetCommandResult APetCompanionCharacter::ReceivePetCommand(const FPetCommand& Command)
{
	FPetCommandResult Result{ Command.PetId, Command.OrderSequence, EPetCommandOutcome::Rejected, EPetCommandReason::Gone };
	const UWorld* World = GetWorld();
	const APawn* OwningPawn = FollowPawn.Get();
	if (bEndingPlay || IsActorBeingDestroyed() || !World || World->bIsTearingDown
		|| !IsValid(OwningPawn) || OwningPawn->IsActorBeingDestroyed() || OwningPawn->GetWorld() != World
		|| !HasAuthority())
	{
		return Result;
	}

	// 플레이어 Manager의 소유 목록을 기준으로 직접 수신도 검증
	const UPetManagerComponent* Manager = OwningPawn->FindComponentByClass<UPetManagerComponent>();
	if (!IsValid(Manager) || !Manager->GetPetList().Contains(this))
	{
		return Result;
	}
	if (Command.PetId != PetInstanceId)
	{
		Result.Reason = EPetCommandReason::WrongRecipient;
		return Result;
	}
	if (!IsPetAlive())
	{
		Result.Reason = EPetCommandReason::Downed;
		return Result;
	}
	if (!IsPetReady())
	{
		Result.Reason = EPetCommandReason::NotReady;
		return Result;
	}
	if (!SupportsPetCommands())
	{
		Result.Reason = EPetCommandReason::UnsupportedExecutor;
		return Result;
	}

	// 발령 스냅샷을 다시 확인하고 현재 Pet 수명으로 정책에 제출
	FPetCommandContext Context;
	Context.NowSeconds = World->GetTimeSeconds();
	Context.bOwnedInWorld = true;
	Context.bReady = true;
	Context.bAlive = true;
	Context.Incoming = BuildCommandEligibility(Command);

	// Guard 지점 검증 및 투영
	FPetCommand ValidatedCommand = Command;
	bool bGuardPathFailed = false;
	if (UsesStateTreeExecutor() && Command.Kind == EPetCommandKind::SetTactic
		&& Command.Tactic == EPetTactic::Guard && Command.GuardLocation.IsSet()
		&& !Command.GuardLocation->ContainsNaN() && Command.OrderSequence > CommandState.LastSeenSequence)
	{
		FVector ProjectedGuard;
		const APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController());
		bGuardPathFailed = !AI || !AI->ResolveReachablePoint(Command.GuardLocation.GetValue(), ProjectedGuard);
		if (bGuardPathFailed)
		{
			ValidatedCommand.GuardLocation.Reset();
		}
		else
		{
			ValidatedCommand.GuardLocation = ProjectedGuard;
		}
	}

	FPetCommandEvent Event;
	Event.Command = ValidatedCommand;
	Event.LifeGeneration = CommandState.LifeGeneration;
	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, Context);

	// 동기 통지로 재진입하기 전에 상태와 이번 발령의 반환값 확정
	CommandState = MoveTemp(Decision.NextState);
	if (UsesStateTreeExecutor())
	{
		if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
		{
			AI->NotifyCommandStateChanged();
		}
	}
	FPetCommandResult* Receipt = Decision.Results.FindByPredicate([&Command](const FPetCommandResult& Entry)
	{
		return Entry.OrderSequence == Command.OrderSequence;
	});
	check(Receipt);
	if (bGuardPathFailed && Receipt->Reason == EPetCommandReason::InvalidPayload)
	{
		Receipt->Reason = EPetCommandReason::PathFailed;
	}
	Result = *Receipt;
	OnPetCommandResults.Broadcast(Decision.Results);
	return Result;
}

float APetCompanionCharacter::Heal(float Amount)
{
	if (!HasAuthority() || !IsPetReady() || !IsPetAlive() || bDamageInProgress || IsCombatHitInProgress())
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
	return FCombatHitResolver::ReceiveDamage(*this, *this, DamageAmount, DamageEvent, EventInstigator, DamageCauser);
}

bool APetCompanionCharacter::CanWriteCombatHealth(const FCombatDamageContext& Context,
	AController* EventInstigator, AActor* DamageCauser) const
{
	return IsCombatLifeReady() && !bDamageInProgress && PetStatComp->CanWriteHealth()
		&& !IsFriendlyDamage(&Context, EventInstigator, DamageCauser);
}

bool APetCompanionCharacter::TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context)
{
	return IsValid(StatusEffectComp) && IsCombatLifeReady()
		&& StatusEffectComp->TryApplyStatus(Spec, Context, PetStatComp->GetFinalStat(EPetStatType::MaxHealth));
}

FCombatHitResult APetCompanionCharacter::CommitCombatHit(float Amount, const FCombatDamageContext& Context,
	const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser)
{
	// 기존 스탯 컴포넌트에 저장된 HP 차이와 Downed 상태를 확정
	const FGameplayTag Element = BTECombatDamage::NormalizeElement(Context.Element);
	const float Damage = BTECombatDamage::Calculate(Amount, PetBaseData->ElementResistances.FindRef(Element),
		PetStatComp->GetFinalStat(EPetStatType::Defense), PetStatComp->GetCurrentHealth());
	FCombatHitResult Result;
	Result.Target = Context.Target;
	Result.AttackId = Context.AttackId;
	Result.bAcceptedHit = true;
	Result.AppliedDamage = PetStatComp->ApplyHealthDamage(Damage);
	if (Result.AppliedDamage <= 0.f)
	{
		return Result;
	}

	const float Health = PetStatComp->GetCurrentHealth();
	const float MaxHealth = PetStatComp->GetFinalStat(EPetStatType::MaxHealth);
	TArray<FPetCommandResult> DownedResults;
	Result.bDowned = Health <= 0.f;
	if (Result.bDowned)
	{
		DownedResults = CommitDownedState();
	}

	// 확정된 값으로 기존 정리, 체력과 UE 알림 실행
	const uint32 NotificationGeneration = CombatGeneration;
	if (!Result.bDowned && PetBaseData && UEffectSubsystem::AreCombatCuesEnabled(GetWorld()))
	{
		const FVector PetLocation = GetActorLocation();
		if (UNiagaraSystem* HitNiagara = PetBaseData->HitNiagara.Get())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), HitNiagara, PetLocation);
		}
		if (USoundBase* HitSound = PetBaseData->HitSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, HitSound, PetLocation);
		}
	}
	if (Result.bDowned)
	{
		NotifyDowned(DownedResults);
	}
	if (!bEndingPlay && !IsActorBeingDestroyed() && CombatGeneration == NotificationGeneration)
	{
		OnPetHealthChanged.Broadcast(this, Health, MaxHealth);
	}
	if (!bEndingPlay && !IsActorBeingDestroyed() && CombatGeneration == NotificationGeneration)
	{
		TGuardValue<const FDamageEvent*> NotificationGuard(NotifyingDamageEvent, &Event);
		Super::TakeDamage(Result.AppliedDamage, Event, EventInstigator, DamageCauser);
	}
	return Result;
}

float APetCompanionCharacter::InternalTakeRadialDamage(float Damage, const FRadialDamageEvent& Event,
	AController* EventInstigator, AActor* DamageCauser)
{
	return NotifyingDamageEvent == &Event ? Damage : Super::InternalTakeRadialDamage(Damage, Event, EventInstigator, DamageCauser);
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
	if (LifeState != EPetLifeState::Downed)
	{
		NotifyDowned(CommitDownedState());
	}
}

TArray<FPetCommandResult> APetCompanionCharacter::CommitDownedState()
{
	// 보유 상태는 보존하고 기존 생명과 명령 권한을 종료
	LifeState = EPetLifeState::Downed;
	++CombatGeneration;
	ResetLegacyCombatHits();
	FPetCommandEvent Event;
	Event.Command.PetId = CommandState.PetId;
	Event.LifeGeneration = CommandState.LifeGeneration;
	Event.Signal = EPetCommandSignal::Downed;
	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, {});
	CommandState = MoveTemp(Decision.NextState);
	return MoveTemp(Decision.Results);
}

void APetCompanionCharacter::NotifyDowned(const TArray<FPetCommandResult>& Results)
{
	// 상태 정리에서 Pet 제거가 재진입하면 EndPlay의 정리에 맡깁니다.
	StatusEffectComp->ClearAllEffects();
	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	if (PetCombatComp)
	{
		PetCombatComp->CancelActiveSkill();
		if (bEndingPlay || IsActorBeingDestroyed())
		{
			return;
		}
		PetCombatComp->ClearActiveSkillEffects();
		if (bEndingPlay || IsActorBeingDestroyed())
		{
			return;
		}
		PetCombatComp->ClearAttackTarget();
	}
	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	if (APetCompanionAIController* AI = Cast<APetCompanionAIController>(GetController()))
	{
		AI->RevokePetInteractionAuthority();
		if (bEndingPlay || IsActorBeingDestroyed())
		{
			return;
		}
		AI->StopForDowned();
	}
	if (bEndingPlay || IsActorBeingDestroyed())
	{
		return;
	}
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();

	if (PetBaseData && UEffectSubsystem::AreCombatCuesEnabled(GetWorld()))
	{
		const FVector PetLocation = GetActorLocation();
		if (UNiagaraSystem* DownedNiagara = PetBaseData->DownedNiagara.Get())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), DownedNiagara, PetLocation);
		}
		if (USoundBase* DownedSound = PetBaseData->DownedSound.Get())
		{
			UGameplayStatics::PlaySoundAtLocation(this, DownedSound, PetLocation);
		}
	}

	if (!bEndingPlay && !IsActorBeingDestroyed() && !Results.IsEmpty())
	{
		OnPetCommandResults.Broadcast(Results);
	}
	if (!bEndingPlay && !IsActorBeingDestroyed())
	{
		OnPetLifeStateChanged.Broadcast(this, EPetLifeState::Downed);
	}
}

void APetCompanionCharacter::PreloadOptionalPresentationAssets()
{
	if (PetPresentationLoadHandle.IsValid())
	{
		if (PetPresentationLoadHandle->IsLoadingInProgress())
		{
			PetPresentationLoadHandle->CancelHandle();
		}
		PetPresentationLoadHandle.Reset();
	}
	if (!PetBaseData)
	{
		return;
	}

	// 선택적 피격·다운 연출 경로만 비차단 로드
	TArray<FSoftObjectPath> OptionalPaths;
	for (const FSoftObjectPath& Path : {
		PetBaseData->HitNiagara.ToSoftObjectPath(),
		PetBaseData->HitSound.ToSoftObjectPath(),
		PetBaseData->DownedNiagara.ToSoftObjectPath(),
		PetBaseData->DownedSound.ToSoftObjectPath()})
	{
		if (!Path.IsNull())
		{
			OptionalPaths.AddUnique(Path);
		}
	}
	if (!OptionalPaths.IsEmpty())
	{
		PetPresentationLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(OptionalPaths));
	}
}

void APetCompanionCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	bPetReady = false;
	if (PetPresentationLoadHandle.IsValid())
	{
		if (PetPresentationLoadHandle->IsLoadingInProgress())
		{
			PetPresentationLoadHandle->CancelHandle();
		}
		PetPresentationLoadHandle.Reset();
	}
	++CombatGeneration;
	ResetLegacyCombatHits();

	// 종료된 수신자의 미종결 주문을 확정한 뒤 전투와 AI 정리
	FPetCommandEvent Event;
	Event.Command.PetId = CommandState.PetId;
	Event.LifeGeneration = CommandState.LifeGeneration;
	Event.Signal = EPetCommandSignal::Removed;
	FPetCommandDecision Decision = ReducePetCommand(CommandState, Event, {});
	CommandState = MoveTemp(Decision.NextState);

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
		AI->RevokePetInteractionAuthority();
		AI->UnPossess();
		if (GetWorld() && !GetWorld()->bIsTearingDown)
		{
			AI->Destroy();
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[APetCompanionCharacter] [P01][EndPlay] 종료 정리 Pet=%s GUID=%s 원인=%d 구독잔류=0"),
		*GetName(), *PetInstanceId.ToString(), static_cast<int32>(EndPlayReason));
	if (!Decision.Results.IsEmpty())
	{
		OnPetCommandResults.Broadcast(Decision.Results);
	}
	OnPetCommandResults.Clear();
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
	if (PetBaseData && !PetBaseData->UsesStateTreeExecutor() && !PetBaseData->BehaviorTree.IsNull())
	{
		return PetBaseData->BehaviorTree.LoadSynchronous();
	}
	return nullptr;
}

UStateTree* APetCompanionCharacter::GetStateTree() const
{
	if (PetBaseData && PetBaseData->UsesStateTreeExecutor() && !PetBaseData->StateTree.IsNull())
	{
		return PetBaseData->StateTree.LoadSynchronous();
	}
	return nullptr;
}

bool APetCompanionCharacter::UsesStateTreeExecutor() const
{
	return PetBaseData != nullptr && PetBaseData->UsesStateTreeExecutor();
}

FGameplayTag APetCompanionCharacter::GetSpecialtyElementTag() const
{
	return PetBaseData ? PetBaseData->SpecialtyElementTag : FGameplayTag();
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
