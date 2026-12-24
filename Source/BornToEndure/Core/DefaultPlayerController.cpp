/**
 * @file DefaultPlayerController.cpp
 * @brief 플레이어 입력, Pet 명령 대상의 Focus 스냅샷과 상점 및 UI를 처리합니다.
 */

#include "Core/DefaultPlayerController.h"
#include "UI/ItemStoreWidget.h"

#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"

#include "UI/LevelUpRewardWidget.h"
#include "UI/PlayerHUDWidget.h"
#include "UI/PlayerHealthBarWidget.h"

#include "Data/GameTypes.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "PlayerState/CombatPlayerState.h"

#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PetCombatComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetItemComponent.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Combat/CombatReceiver.h"
#include "Character/Player/PlayerCharacter.h"
#include "Actors/Merchant.h"
#include "Component/InteractionComponent.h"

#if !UE_BUILD_SHIPPING
#include "imgui.h"
#endif


TOptional<FPetCommandFocus> ADefaultPlayerController::SetFocusTarget(AActor* Target)
{
	if (!GetWorld() || !IsValid(Target) || Target->IsActorBeingDestroyed() || Target->GetWorld() != GetWorld())
	{
		return {};
	}

	// Enemy는 선택 시점의 전투 세대까지 고정
	FPetCommandFocus Focus;
	Focus.Actor = Target;
	if (ICombatReceiver::GetSide(Target) == ECombatSide::Enemy)
	{
		Focus.Enemy = FCombatTargetRef::Capture(Target);
		if (!Focus.Enemy.IsCurrent())
		{
			return {};
		}
	}

	PetCommandFocus = Focus;
	if (!IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandFocusChanged.Broadcast(PetCommandFocus);
	}
	return Focus;
}

void ADefaultPlayerController::ClearFocusTarget()
{
	const bool bWasSet = PetCommandFocus.IsSet();
	PetCommandFocus.Reset();
	if (bWasSet && !IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandFocusChanged.Broadcast(PetCommandFocus);
	}
}

TOptional<FPetCommandFocus> ADefaultPlayerController::CaptureFocusTarget() const
{
	const AActor* Target = PetCommandFocus.IsSet() ? PetCommandFocus->Actor.Get() : nullptr;
	if (!GetWorld() || !IsValid(Target) || Target->IsActorBeingDestroyed() || Target->GetWorld() != GetWorld()
		|| (PetCommandFocus->Enemy.Actor.IsValid() && (!PetCommandFocus->Enemy.IsCurrent()
			|| ICombatReceiver::GetSide(Target) != ECombatSide::Enemy)))
	{
		return {};
	}

	return PetCommandFocus;
}

void ADefaultPlayerController::SetGameInputMode()
{
	FInputModeGameOnly InputMode;
	InputMode.SetConsumeCaptureMouseDown(false);

	SetInputMode(InputMode);

	SetShowMouseCursor(false);

	// UI에서 막았던 이동/시점 입력 복구
	ResetIgnoreInputFlags();

	// 게임 일시정지도 같이 관리할 거면 여기서 해제
	SetPause(false);
}

void ADefaultPlayerController::SetUIInputMode(UUserWidget* WidgetToFocus, bool bInPauseGame)
{
	if (!WidgetToFocus) return;
	
	FInputModeUIOnly InputMode;
	const TSharedRef<SWidget> SlateWidget = WidgetToFocus->TakeWidget();
	if (SlateWidget->SupportsKeyboardFocus())
	{
		InputMode.SetWidgetToFocus(SlateWidget);
	}
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

	SetInputMode(InputMode);

	SetShowMouseCursor(true);

	// UI 전용이면 보통 이동/시점 입력은 막는 게 자연스러움
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);

	//SetPause(bInPauseGame);
}

void ADefaultPlayerController::SetGameAndUIInputMode(UUserWidget* WidgetToFocus, bool bIgnoreMoveInput, bool bIgnoreLookInput, bool bInPauseGame)
{
	if (!WidgetToFocus) return;

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(WidgetToFocus->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);

	SetInputMode(InputMode);

	SetShowMouseCursor(true);

	if (bIgnoreMoveInput)
	{
		SetIgnoreMoveInput(true);
	}

	if (bIgnoreLookInput)
	{
		SetIgnoreLookInput(true);
	}

	SetPause(bInPauseGame);
}

void ADefaultPlayerController::RestoreGameInputMode()
{
	SetGameInputMode();
}

void ADefaultPlayerController::TravelToLobbyLevel()
{
	if (LobbyLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("LobbyLevel is not set. Please set a valid level in the DefaultPlayerController."));
		return;
	}

	UGameplayStatics::OpenLevelBySoftObjectPtr(
		this,
		LobbyLevel,
		true,
		FString()
	);
	UE_LOG(LogTemp, Log, TEXT("Traveling to Lobby Level: %s"), *LobbyLevel.ToString());
}

void ADefaultPlayerController::HandleTabToggleInput()
{
	if (bStoreOpen || !PlayerHUDWidgetInstance)
	{
		return;
	}
	bool bIsPetDetailWidgetVisible = PlayerHUDWidgetInstance->TogglePetDetailWidget();
	if (bIsPetDetailWidgetVisible) SetGameAndUIInputMode(PlayerHUDWidgetInstance, true, false, true);
	else SetGameInputMode();
	UE_LOG(LogTemp, Log, TEXT("[ADefaultPlayerController] TabToggle Input Handled: PetDetailWidget visibility toggled."));
}

bool ADefaultPlayerController::CanProcessGameplayPetCommands() const
{
	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || IsActorBeingDestroyed() || IsPaused() || bStoreOpen)
	{
		return false;
	}

	if (PlayerHUDWidgetInstance && (PlayerHUDWidgetInstance->IsPetDetailVisible() || PlayerHUDWidgetInstance->IsLevelUpRewardOpen()))
	{
		return false;
	}

	// Slate 편집 텍스트 위젯 포커스 중이면 단축키 소비 방지
	if (FSlateApplication::IsInitialized())
	{
		const auto IsEditableTextWidget = [](const TSharedPtr<SWidget>& Widget) -> bool
		{
			if (!Widget.IsValid())
			{
				return false;
			}
			const FName Type = Widget->GetType();
			return Type == TEXT("SEditableText")
				|| Type == TEXT("SMultiLineEditableText")
				|| Type == TEXT("SEditableTextBox");
		};

		const FSlateApplication& SlateApp = FSlateApplication::Get();
		if (IsEditableTextWidget(SlateApp.GetKeyboardFocusedWidget())
			|| IsEditableTextWidget(SlateApp.GetUserFocusedWidget(0)))
		{
			return false;
		}
	}

#if !UE_BUILD_SHIPPING
	if (ImGui::GetCurrentContext())
	{
		const ImGuiIO& IO = ImGui::GetIO();
		if (IO.WantCaptureKeyboard || IO.WantTextInput)
		{
			return false;
		}
	}
#endif

#if WITH_DEV_AUTOMATION_TESTS
	if (bForceImGuiKeyboardCaptureForTest)
	{
		return false;
	}
#endif

	return true;
}

UPetManagerComponent* ADefaultPlayerController::GetPetManagerComponent() const
{
	APawn* ControlledPawn = GetPawn();
	return IsValid(ControlledPawn) && !ControlledPawn->IsActorBeingDestroyed()
		? ControlledPawn->FindComponentByClass<UPetManagerComponent>()
		: nullptr;
}

AActor* ADefaultPlayerController::TraceAimTargetActor() const
{
	const UWorld* World = GetWorld();
	const APawn* ControlledPawn = GetPawn();
	if (!World || !IsValid(ControlledPawn))
	{
		return nullptr;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector TraceEnd = ViewLocation + (ViewRotation.Vector() * 5000.f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PetCommandAimTrace), false, ControlledPawn);
	if (const UPetManagerComponent* Manager = GetPetManagerComponent())
	{
		for (const APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsValid(Pet))
			{
				Params.AddIgnoredActor(Pet);
			}
		}
	}

	// 적 전용 채널 우선 스윕 후 일반 가시 채널 확인
	FHitResult HitResult;
	const FCollisionShape AimSphere = FCollisionShape::MakeSphere(20.f);
	if (World->SweepSingleByChannel(HitResult, ViewLocation, TraceEnd, FQuat::Identity, ECC_GameTraceChannel3, AimSphere, Params)
		&& IsValid(HitResult.GetActor()))
	{
		return HitResult.GetActor();
	}

	if (World->LineTraceSingleByChannel(HitResult, ViewLocation, TraceEnd, ECC_Visibility, Params)
		&& IsValid(HitResult.GetActor()))
	{
		return HitResult.GetActor();
	}

	return nullptr;
}

bool ADefaultPlayerController::TraceGuardTargetLocation(FVector& OutLocation) const
{
	const UWorld* World = GetWorld();
	const APawn* ControlledPawn = GetPawn();
	if (!World || !IsValid(ControlledPawn))
	{
		return false;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	GetPlayerViewPoint(ViewLocation, ViewRotation);
	const FVector TraceEnd = ViewLocation + (ViewRotation.Vector() * 5000.f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PetCommandGuardTrace), false, ControlledPawn);
	if (const UPetManagerComponent* Manager = GetPetManagerComponent())
	{
		for (const APetCompanionCharacter* Pet : Manager->GetPetList())
		{
			if (IsValid(Pet))
			{
				Params.AddIgnoredActor(Pet);
			}
		}
	}

	FHitResult HitResult;
	if (World->LineTraceSingleByChannel(HitResult, ViewLocation, TraceEnd, ECC_Visibility, Params) && HitResult.bBlockingHit)
	{
		OutLocation = HitResult.ImpactPoint;
		return true;
	}

	OutLocation = ControlledPawn->GetActorLocation();
	return true;
}

bool ADefaultPlayerController::HandlePetSelectSlotInput(int32 SlotNumber)
{
	if (!CanProcessGameplayPetCommands())
	{
		return false;
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	return Manager ? Manager->SelectPetSlot(SlotNumber) : false;
}

bool ADefaultPlayerController::HandlePetSelectAllInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return false;
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return false;
	}

	Manager->SelectAllPetSlots();
	return Manager->IsAllSlotsSelected();
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetTacticFollowInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::SetTactic;
	Command.Tactic = EPetTactic::Follow;
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetTacticFreeInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::SetTactic;
	Command.Tactic = EPetTactic::Free;
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetTacticGuardInput()
{
	FVector TargetPoint = FVector::ZeroVector;
	if (!CanProcessGameplayPetCommands() || !TraceGuardTargetLocation(TargetPoint))
	{
		return {};
	}

	return TryIssuePetGuardAtLocation(TargetPoint);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::TryIssuePetGuardAtLocation(const FVector& WorldPoint)
{
	if (!CanProcessGameplayPetCommands() || WorldPoint.ContainsNaN())
	{
		return {};
	}

	const UWorld* World = GetWorld();
	UPetManagerComponent* Manager = GetPetManagerComponent();
	const UNavigationSystemV1* NavSystem = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
	if (!Manager || !NavSystem)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] Guard 지점 검증 실패: Manager 또는 NavSystem 없음"));
		return {};
	}

	// NavMesh 투영 실패 시 기존 Guard 전술·앵커·마커를 변경하지 않고 거부
	FNavLocation ProjectedLocation;
	const FVector QueryExtent(200.f, 200.f, 300.f);
	if (!NavSystem->ProjectPointToNavigation(WorldPoint, ProjectedLocation, QueryExtent))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] Guard 지점 Nav 투영 실패: %s"), *WorldPoint.ToCompactString());
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::SetTactic;
	Command.Tactic = EPetTactic::Guard;
	Command.GuardLocation = ProjectedLocation.Location;
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetStopToggleInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	// 선택된 Pet 중 하나라도 정지 중이 아니면 Stop 켜기, 모두 정지 중이면 해제
	bool bAnySelected = false;
	bool bAllStopped = true;
	for (int32 SlotNumber = 1; SlotNumber <= 4; ++SlotNumber)
	{
		if (!Manager->IsAllSlotsSelected() && Manager->GetSelectedSlot() != SlotNumber)
		{
			continue;
		}
		const APetCompanionCharacter* Pet = Manager->GetPetInSlot(SlotNumber);
		if (IsValid(Pet))
		{
			bAnySelected = true;
			bAllStopped &= Pet->GetCommandState().bStop;
		}
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::SetStop;
	Command.bEnabled = bAnySelected ? !bAllStopped : true;
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetAutoSkillToggleInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	// 선택된 Pet이 모두 AutoSkill ON이면 OFF로, 하나라도 OFF면 ON으로 전환
	bool bAnySelected = false;
	bool bAllAutoSkill = true;
	for (int32 SlotNumber = 1; SlotNumber <= 4; ++SlotNumber)
	{
		if (!Manager->IsAllSlotsSelected() && Manager->GetSelectedSlot() != SlotNumber)
		{
			continue;
		}
		const APetCompanionCharacter* Pet = Manager->GetPetInSlot(SlotNumber);
		if (IsValid(Pet))
		{
			bAnySelected = true;
			bAllAutoSkill &= Pet->GetCommandState().bAutoSkill;
		}
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::SetAutoSkill;
	Command.bEnabled = bAnySelected ? !bAllAutoSkill : true;
	return Manager->DispatchSelected(Command);
}

TOptional<FPetCommandFocus> ADefaultPlayerController::HandlePetSetFocusInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	return TryIssuePetFocusTarget(TraceAimTargetActor());
}

TOptional<FPetCommandFocus> ADefaultPlayerController::TryIssuePetFocusTarget(AActor* Target)
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	return SetFocusTarget(Target);
}

bool ADefaultPlayerController::HandlePetClearFocusInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return false;
	}

	ClearFocusTarget();
	return true;
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetAttackInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	if (CaptureFocusTarget().IsSet())
	{
		return TryIssuePetAttackFromCurrentFocus();
	}

	return TryIssuePetCombinedFocusAttack(TraceAimTargetActor());
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::TryIssuePetAttackFromCurrentFocus()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::Attack;
	if (const TOptional<FPetCommandFocus> Focus = CaptureFocusTarget(); Focus.IsSet())
	{
		Command.Enemy = Focus->Enemy.IsCurrent() ? Focus->Enemy : FCombatTargetRef::Capture(Focus->Actor.Get());
		if (!Command.Enemy.Actor.IsValid())
		{
			Command.Enemy.Actor = Focus->Actor;
		}
	}
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::TryIssuePetCombinedFocusAttack(AActor* Target)
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	// 복합 명령은 신규 Focus 지정이 성공한 경우에만 새 스냅샷으로 공격 발령
	const TOptional<FPetCommandFocus> NewFocus = SetFocusTarget(Target);
	if (!NewFocus.IsSet())
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 복합 Focus+Attack 거부: Focus 지정 실패"));
		return {};
	}

	return TryIssuePetAttackFromCurrentFocus();
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetUseSkillInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	// 선택된 슬롯에서 사용 가능한 유효 스킬 메타(Enemy vs Support)를 우선 탐색
	const UPetActiveSkillDataAsset* TemplateSkill = nullptr;
	const UPetActiveSkillDataAsset* FallbackSkill = nullptr;
	for (int32 SlotNumber = 1; SlotNumber <= 4; ++SlotNumber)
	{
		if (!Manager->IsAllSlotsSelected() && Manager->GetSelectedSlot() != SlotNumber)
		{
			continue;
		}
		const APetCompanionCharacter* Pet = Manager->GetPetInSlot(SlotNumber);
		const UPetCombatComponent* Combat = IsValid(Pet) ? Pet->GetCombatComponent() : nullptr;
		const UPetActiveSkillDataAsset* Skill = IsValid(Combat) ? Combat->GetEffectiveActiveSkill() : nullptr;
		if (!IsValid(Skill))
		{
			continue;
		}
		if (!FallbackSkill)
		{
			FallbackSkill = Skill;
		}
		if (Pet->IsPetReady() && Pet->IsPetAlive() && Combat->GetActiveSkillCooldownRemaining() <= 0.f
			&& !Combat->IsActiveSkillLoading() && !Combat->IsActiveSkillLoadFailed())
		{
			TemplateSkill = Skill;
			break;
		}
	}

	const UPetActiveSkillDataAsset* ResolvedSkill = TemplateSkill ? TemplateSkill : FallbackSkill;
	FPetCommand Command;
	Command.Kind = (ResolvedSkill && ResolvedSkill->Target == EPetActiveSkillTarget::Self)
		? EPetCommandKind::SupportSkill
		: EPetCommandKind::EnemySkill;
	Command.SkillId = ResolvedSkill ? ResolvedSkill->SkillId : NAME_None;

	if (const TOptional<FPetCommandFocus> Focus = CaptureFocusTarget(); Focus.IsSet())
	{
		Command.Enemy = Focus->Enemy.IsCurrent() ? Focus->Enemy : FCombatTargetRef::Capture(Focus->Actor.Get());
		if (!Command.Enemy.Actor.IsValid())
		{
			Command.Enemy.Actor = Focus->Actor;
		}
	}

	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetRecallInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::Recall;
	return Manager->DispatchSelected(Command);
}

TArray<FPetCommandDispatchResult> ADefaultPlayerController::HandlePetResetInput()
{
	if (!CanProcessGameplayPetCommands())
	{
		return {};
	}

	UPetManagerComponent* Manager = GetPetManagerComponent();
	if (!Manager)
	{
		return {};
	}

	FPetCommand Command;
	Command.Kind = EPetCommandKind::Reset;
	return Manager->DispatchSelected(Command);
}

void ADefaultPlayerController::HandleMerchantInteraction()
{
	HandleMerchantInteractionFromActor(nullptr);
}

void ADefaultPlayerController::HandleMerchantInteractionFromActor(AMerchant* MerchantActor)
{
	if (MerchantActor != nullptr && (!IsValid(MerchantActor) || !MerchantActor->CanInteract()))
	{
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] 비활성 또는 퇴장 중인 상인 상호작용 거부"));
		return;
	}

	if (IsPaused() || bStoreOpen || !IsLocalController() || !ItemStoreWidgetClass)
	{
		return;
	}

	ACombatPlayerState* PS = GetPlayerState<ACombatPlayerState>();
	PlayerExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	if (!PlayerExpComp)
	{
		return;
	}

	// 에디터에서 지정한 상점 위젯 클래스로 인스턴스를 생성합니다.
	ItemStoreWidgetInstance = CreateWidget<UItemStoreWidget>(this, ItemStoreWidgetClass);
	if (!ItemStoreWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] ItemStoreWidgetInstance 생성 실패"));
		return;
	}

	// 상점을 열림 상태로 전환하고 상인 액터 및 골드 변경 알림에 연결합니다.
	bStoreOpen = true;
	ActiveStoreMerchant = MerchantActor;
	bStoreBoundToMerchantActor = (MerchantActor != nullptr);
	SelectedStorePet.Reset();
	ItemStoreWidgetInstance->BindCurrency(PlayerExpComp);

	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	const TArray<TObjectPtr<APetCompanionCharacter>> Pets = PetManager ? PetManager->GetPetList() : TArray<TObjectPtr<APetCompanionCharacter>>();
	if (!ItemStoreWidgetInstance->DisplayPets(Pets))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 Pet 목록 표시 실패: 위젯 설정을 확인하세요."));
		CloseItemStore();
		return;
	}

	RerollStoreItems();
	if (!bStoreOpen)
	{
		return;
	}

	ItemStoreWidgetInstance->AddToViewport(50);
	SetGameAndUIInputMode(ItemStoreWidgetInstance, true, true, false);
}

void ADefaultPlayerController::HandleMerchantDespawned(AMerchant* MerchantActor, bool bRestoreInput)
{
	// 퇴장 상인을 가리키던 Pet 명령 Focus 해제
	if (MerchantActor && PetCommandFocus.IsSet() && PetCommandFocus->Actor.Get() == MerchantActor)
	{
		ClearFocusTarget();
	}

	// 플레이어 상호작용 포커스 정리
	if (APawn* ControlledPawn = GetPawn())
	{
		if (UInteractionComponent* InteractionComp = ControlledPawn->FindComponentByClass<UInteractionComponent>())
		{
			InteractionComp->ClearFocusedInteractable(MerchantActor);
		}
	}

	// 해당 상인에 연결된 열린 상점만 안전 종료
	if (bStoreOpen && (MerchantActor == nullptr || (bStoreBoundToMerchantActor && ActiveStoreMerchant.Get() == MerchantActor)))
	{
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] 상인 퇴장으로 열린 상점 자동 종료"));
		CloseItemStore(bRestoreInput);
	}
}

void ADefaultPlayerController::BeginPlay()
{
	Super::BeginPlay();

	SetUpPlayerInputMode();
	SetUpPlayerHUDWidget();
	SetUpDelegates();
	SetGameInputMode();
}

void ADefaultPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SetUpDelegates();
}

void ADefaultPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseItemStore(false);
	OnPetCommandFocusChanged.Clear();
	if (PlayerExpComp && PlayerHUDWidgetInstance)
	{
		PlayerExpComp->OnChangeExpDelegate.RemoveAll(PlayerHUDWidgetInstance);
		PlayerExpComp->OnLevelUpDelegate.RemoveAll(PlayerHUDWidgetInstance);
		PlayerExpComp->OnLevelUpDelegate.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ADefaultPlayerController::SetUpDelegates()
{
	if (!GetLocalPlayer())
	{
		return;
	}

	if (!PlayerHUDWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerHUDWidgetInstance is null. Cannot set up delegates."));
		return;
	}

	ACombatPlayerState* PS = GetPlayerState<ACombatPlayerState>();
	if (!PS)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerState is not of type ACombatPlayerState or is null."));
		return;
	}

	PlayerExpComp = PS->GetPlayerExperienceComponent();
	if (!PlayerExpComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerExperienceComponent not found in PlayerState."));
		return;
	}

	APlayerCharacter* PlayerCharacter = GetPawn<APlayerCharacter>();
	if (!PlayerCharacter) return;
	UPlayerHealthComponent* HealthComp = PlayerCharacter->GetPlayerHealthComp();
	if (!HealthComp) return;

	PlayerHUDWidgetInstance->InitializeWidget(PlayerCharacter); // UI Delegate 초기화

	HealthComp->OnPlayerDeath.RemoveAll(this);
	PlayerExpComp->OnLevelUpDelegate.RemoveAll(this);

	HealthComp->OnPlayerDeath.AddUObject(this, &ADefaultPlayerController::HandlePlayerDeath); /// 플레이어 사망 시 처리
	PlayerExpComp->OnLevelUpDelegate.AddDynamic(this, &ADefaultPlayerController::LevelUpHandler); /// 레벨업 시 레벨업 보상 창 Widget 활성화

	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] DefaultPlayerController Delegate SetUp"));
}

void ADefaultPlayerController::SetUpPlayerInputMode()
{
	// 로컬 플레이어 가져오기 (멀티플레이 시, 다른 유저 컨트롤러에서는 이 값이 null이 된다)
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer) return;

	// 로컬 플레이어에 입력 서브시스템을 가져옵니다.
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!Subsystem) return;

	// 입력 매핑 컨텍스트를 로컬 플레이어 서브시스템에 등록 (우선순위 0)
	Subsystem->AddMappingContext(DefaultMappingContext, 0);
	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerCharacter BeginPlay called. DefaultMappingContext"));
}

void ADefaultPlayerController::SetUpPlayerHUDWidget()
{
	if (!GetLocalPlayer())
	{
		return;
	}

	// Player 메인 UI 적용
	if (PlayerHUDWidgetClass)
	{
		PlayerHUDWidgetInstance = CreateWidget<UPlayerHUDWidget>(this, PlayerHUDWidgetClass);
		if (PlayerHUDWidgetInstance)
		{
			PlayerHUDWidgetInstance->AddToViewport(0);
		}
	}
}

void ADefaultPlayerController::HandlePlayerDeath()
{
	CloseItemStore(false);
	UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] 플레이어 사망 처리"));
}

void ADefaultPlayerController::LevelUpHandler(int32 NewLevel)
{
	CloseItemStore();
	// Pet 목록 가져오기
	FLevelUpDataBundle LevelUpData;
	UPetManagerComponent* PetManager = GetPawn()->FindComponentByClass<UPetManagerComponent>();
	LevelUpData.PetList = PetManager ? PetManager->GetPetList() : TArray<TObjectPtr<APetCompanionCharacter>>(); 

	// 랜덤 Item 가져오기
	UWorld* World = GetWorld();
	if (!World) return;
	UItemPoolSubsystem* ItemPool = World->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>(); /// GameInstance에서 ItemPoolSubsystem을 가져옴
	if (!ItemPool) return;
	LevelUpData.RandomItemHandles = ItemPool->GetRandomItemData(3); /// 레벨업 보상으로 3개의 랜덤 아이템을 가져옴
	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] LevelUpHandler: 가져온 랜덤 아이템 개수 - %d"), LevelUpData.RandomItemHandles.Num());

	if (PlayerHUDWidgetInstance)
	{
		PlayerHUDWidgetInstance->ShowLevelUpWidget(LevelUpData); /// PlayerHUDWidget에 레벨업 보상 창 활성화 요청
	}
}

void ADefaultPlayerController::RerollStoreItems()
{
	if (!bStoreOpen || bStorePurchaseInProgress || !ItemStoreWidgetInstance)
	{
		return;
	}

	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!Pool || (!Pool->WeaponDataTable && !Pool->StatDataTable))
	{
		CloseItemStore();
		return;
	}

	CancelPendingStorePurchase();
	TArray<FItemDataHandle> Offers;
	TArray<int32> Prices;
	StoreOffers.Empty();
	StoreSold.Empty();

	// 추첨한 무기·스탯 아이템 중 유효한 상품만 이번 상점 목록에 등록합니다.
	for (const FItemDataHandle& Handle : Pool->GetRandomStoreItemData(StoreOfferCount))
	{
		const FItemDataRow* Row = Pool->GetItemDataRowByID(Handle.ItemType, Handle.ItemRowName);
		if (!Row || Row->ItemCost < 0)
		{
			continue;
		}

		Offers.Add(Handle);
		Prices.Add(Row->ItemCost);
		StoreOffers.Add(Handle);
		StoreSold.Add(false);
	}

	if (Offers.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 상품 표시 실패: 유효한 상품 데이터가 없습니다."));
		CloseItemStore();
		return;
	}

	// 구성한 상품 목록을 위젯에 전달합니다.
	if (!ItemStoreWidgetInstance->DisplayOffers(Offers, Prices))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 상품 표시 실패: DisplayOffers 호출 실패"));
		CloseItemStore();
	}
}

void ADefaultPlayerController::PurchaseStoreItem(int32 Index)
{
	if (bStoreOpen && bStoreBoundToMerchantActor)
	{
		const AMerchant* StoreMerchant = ActiveStoreMerchant.Get();
		if (!IsValid(StoreMerchant) || !StoreMerchant->CanInteract())
		{
			CloseItemStore(true);
			return;
		}
	}

	if (!bStoreOpen || bStorePurchaseInProgress || !PlayerExpComp ||
		!StoreOffers.IsValidIndex(Index) || !StoreSold.IsValidIndex(Index) || StoreSold[Index])
	{
		return;
	}

	APetCompanionCharacter* Pet = SelectedStorePet.Get();
	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!IsValid(Pet) || !PetManager || !PetManager->GetPetList().Contains(Pet))
	{
		return;
	}

	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FItemDataHandle Offer = StoreOffers[Index];

	// 스탯 아이템은 대기 중인 무기 준비를 취소하고 동기 거래로 즉시 지급
	if (Offer.ItemType == EItemType::Stat)
	{
		const FStatItemDataRow* StatRow = Pool ? Pool->GetStatItemDataRowByID(Offer.ItemRowName) : nullptr;
		if (!StatRow || StatRow->ItemCost < 0 || PlayerExpComp->GetCurrentGold() < StatRow->ItemCost)
		{
			return;
		}

		CancelPendingStorePurchase();
		UItemStoreWidget* ActiveStoreWidget = ItemStoreWidgetInstance.Get();
		TGuardValue<bool> PurchaseGuard(bStorePurchaseInProgress, true);
		const bool bPurchased = PlayerExpComp->TrySpendGoldForPurchase(StatRow->ItemCost, [&]()
		{
			StoreSold[Index] = true;
			const bool bGranted = PetManager->TryGiveItemToPet(Pet, Offer);
			if (!bGranted && bStoreOpen && ItemStoreWidgetInstance.Get() == ActiveStoreWidget && StoreSold.IsValidIndex(Index))
			{
				StoreSold[Index] = false;
			}
			return bGranted;
		});
		if (bPurchased && bStoreOpen && ItemStoreWidgetInstance.Get() == ActiveStoreWidget
			&& StoreSold.IsValidIndex(Index) && StoreOffers.IsValidIndex(Index)
			&& StoreOffers[Index].ItemType == EItemType::Stat && StoreOffers[Index].ItemRowName == Offer.ItemRowName)
		{
			ItemStoreWidgetInstance->MarkSold(Index);
		}
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] 상점 스탯 구매 행=%s 비용=%d 성공=%d"),
			*Offer.ItemRowName.ToString(), StatRow->ItemCost, bPurchased);
		return;
	}

	if (Offer.ItemType != EItemType::Weapon)
	{
		return;
	}

	const FWeaponItemDataRow* Row = Pool ? Pool->GetWeaponItemDataRowByID(Offer.ItemRowName) : nullptr;
	if (!Row || Row->ItemCost < 0)
	{
		return;
	}

	// 준비 중 재클릭은 한 번만 처리하고 새 상품은 이전 요청을 대체
	const FName RowName = Offer.ItemRowName;
	UPetItemComponent* Item = Pet->GetItemComponent();
	if (!IsValid(Item) || PlayerExpComp->GetCurrentGold() < Row->ItemCost)
	{
		return;
	}
	if (PendingStorePurchase && PendingStorePurchase->Index == Index && PendingStorePurchase->Pet.Get() == Pet
		&& PendingStorePurchase->RowName == RowName)
	{
		return;
	}
	CancelPendingStorePurchase();
	const TWeakObjectPtr<ADefaultPlayerController> WeakThis(this);
	const FGuid RequestId = Item->RequestWeaponPreparation(RowName, [WeakThis](FGuid Id, bool bPrepared)
	{
		if (ADefaultPlayerController* Controller = WeakThis.Get())
		{
			Controller->CompleteStorePurchase(Id, bPrepared);
		}
	});
	if (RequestId.IsValid())
	{
		FPendingStorePurchase& Pending = PendingStorePurchase.Emplace();
		Pending.RequestId = RequestId;
		Pending.RowName = RowName;
		Pending.Index = Index;
		Pending.Cost = Row->ItemCost;
		Pending.Pet = Pet;
		Pending.Manager = PetManager;
		Pending.StoreWidget = ItemStoreWidgetInstance.Get();
		Pending.Currency = PlayerExpComp.Get();
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 준비 요청 요청=%s Pet=%s 행=%s 비용=%d"),
			*RequestId.ToString(), *Pet->GetPetInstanceId().ToString(), *RowName.ToString(), Pending.Cost);
	}
}

void ADefaultPlayerController::CompleteStorePurchase(FGuid RequestId, bool bPrepared)
{
	if (!PendingStorePurchase || PendingStorePurchase->RequestId != RequestId)
	{
		return;
	}
	const FPendingStorePurchase Pending = PendingStorePurchase.GetValue();
	PendingStorePurchase.Reset();
	APetCompanionCharacter* Pet = Pending.Pet.Get();
	UPetManagerComponent* Manager = Pending.Manager.Get();
	UPlayerExperienceComponent* Currency = Pending.Currency.Get();
	UPetItemComponent* Item = Pet ? Pet->GetItemComponent() : nullptr;
	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FWeaponItemDataRow* Row = Pool ? Pool->GetWeaponItemDataRowByID(Pending.RowName) : nullptr;
	const int32 Index = Pending.Index;
	const bool bMerchantAvailable = !bStoreBoundToMerchantActor
		|| (IsValid(ActiveStoreMerchant.Get()) && ActiveStoreMerchant->CanInteract());
	const bool bCurrentOffer = bStoreOpen && bMerchantAvailable && Pending.StoreWidget.IsValid() && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get()
		&& StoreOffers.IsValidIndex(Index) && StoreSold.IsValidIndex(Index)
		&& StoreOffers[Index].ItemType == EItemType::Weapon && StoreOffers[Index].ItemRowName == Pending.RowName;
	if (!bPrepared || bStorePurchaseInProgress || !bCurrentOffer || StoreSold[Index] || !Manager
		|| !GetPawn() || GetPawn()->FindComponentByClass<UPetManagerComponent>() != Manager
		|| !Pet || SelectedStorePet.Get() != Pet || !Manager->GetPetList().Contains(Pet)
		|| !Currency || Currency != PlayerExpComp.Get() || !Row || Row->ItemCost != Pending.Cost
		|| Currency->GetCurrentGold() < Pending.Cost || !Item || !Item->CanCommitWeaponPreparation(Pending.RowName, RequestId))
	{
		if (IsValid(Item))
		{
			Item->CancelWeaponPreparation(RequestId);
		}
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 재검증 거부 요청=%s 행=%s 준비=%d"),
			*RequestId.ToString(), *Pending.RowName.ToString(), bPrepared);
		return;
	}

	// 골드와 기존 지급을 하나의 동기 거래로 확정
	TGuardValue<bool> PurchaseGuard(bStorePurchaseInProgress, true);
	const bool bPurchased = Currency->TrySpendGoldForPurchase(Pending.Cost, [&]()
	{
		StoreSold[Index] = true;
		const bool bGranted = Manager->TryGivePreparedWeaponToPet(Pet, Pending.RowName, RequestId);
		if (!bGranted && bStoreOpen && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get() && StoreSold.IsValidIndex(Index))
		{
			StoreSold[Index] = false;
		}
		return bGranted;
	});
	if (bPurchased && bStoreOpen && Pending.StoreWidget.IsValid() && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get()
		&& StoreSold.IsValidIndex(Index) && StoreOffers.IsValidIndex(Index)
		&& StoreOffers[Index].ItemType == EItemType::Weapon && StoreOffers[Index].ItemRowName == Pending.RowName)
	{
		ItemStoreWidgetInstance->MarkSold(Index);
	}
	UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 커밋 요청=%s 행=%s 비용=%d 성공=%d"),
		*RequestId.ToString(), *Pending.RowName.ToString(), Pending.Cost, bPurchased);
}

void ADefaultPlayerController::CancelPendingStorePurchase()
{
	if (!PendingStorePurchase)
	{
		return;
	}
	const FPendingStorePurchase Pending = PendingStorePurchase.GetValue();
	PendingStorePurchase.Reset();
	if (APetCompanionCharacter* Pet = Pending.Pet.Get())
	{
		if (UPetItemComponent* Item = Pet->GetItemComponent())
		{
			Item->CancelWeaponPreparation(Pending.RequestId);
		}
	}
}

void ADefaultPlayerController::CloseItemStore(bool bRestoreInput)
{
	const bool bWasOpen = bStoreOpen;
	bStoreOpen = false;
	ActiveStoreMerchant.Reset();
	bStoreBoundToMerchantActor = false;
	CancelPendingStorePurchase();
	SelectedStorePet.Reset();
	if (ItemStoreWidgetInstance)
	{
		ItemStoreWidgetInstance->Shutdown();
		ItemStoreWidgetInstance->RemoveFromParent();
		ItemStoreWidgetInstance = nullptr;
	}

	StoreOffers.Empty();
	StoreSold.Empty();
	if (bWasOpen && bRestoreInput)
	{
		RestoreGameInputMode();
	}
}

bool ADefaultPlayerController::SelectStorePet(APetCompanionCharacter* Pet)
{
	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!bStoreOpen || !IsValid(Pet) || !PetManager || !PetManager->GetPetList().Contains(Pet))
	{
		return false;
	}

	if (SelectedStorePet.Get() != Pet)
	{
		CancelPendingStorePurchase();
	}
	SelectedStorePet = Pet;
	return true;
}
