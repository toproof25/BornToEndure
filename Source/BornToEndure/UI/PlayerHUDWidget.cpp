/**
 * @file PlayerHUDWidget.cpp
 * @brief 플레이어의 Main HUD, 레벨업 보상 연결 및 읽기 전용 Pet 명령·Guard 마커 관측 UI를 관리합니다.
 */
#include "UI/PlayerHUDWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/VerticalBox.h"
#include "Core/BornToEndureGameModeBase.h"
#include "DrawDebugHelpers.h"
#include "TimerManager.h"

#include "UI/PlayerHealthBarWidget.h"
#include "UI/GameOverWidget.h"
#include "UI/GameStatusWidget.h"
#include "UI/LevelUpRewardWidget.h"
#include "UI/PlayerExpBarWidget.h"
#include "UI/PetSelectionWidget.h"
#include "UI/PetDetailWidget.h"

#include "PlayerState/CombatPlayerState.h"
#include "Character/Player/PlayerCharacter.h"
#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PetManagerComponent.h"
#include "Character/Pet/PetCompanionCharacter.h"

#include "Data/GameTypes.h"

namespace
{
	const TCHAR* GetTacticDisplayLabel(EPetTactic Tactic)
	{
		switch (Tactic)
		{
		case EPetTactic::Follow: return TEXT("Follow");
		case EPetTactic::Guard: return TEXT("Guard");
		case EPetTactic::Free: return TEXT("Free");
		default: return TEXT("Unknown");
		}
	}

	const TCHAR* GetOutcomeDisplayLabel(EPetCommandOutcome Outcome)
	{
		switch (Outcome)
		{
		case EPetCommandOutcome::Accepted: return TEXT("Accepted");
		case EPetCommandOutcome::Deferred: return TEXT("Deferred");
		case EPetCommandOutcome::Rejected: return TEXT("Rejected");
		case EPetCommandOutcome::Completed: return TEXT("Completed");
		case EPetCommandOutcome::Failed: return TEXT("Failed");
		case EPetCommandOutcome::Cancelled: return TEXT("Cancelled");
		case EPetCommandOutcome::Superseded: return TEXT("Superseded");
		case EPetCommandOutcome::Expired: return TEXT("Expired");
		default: return TEXT("Unknown");
		}
	}

	const TCHAR* GetReasonDisplayLabel(EPetCommandReason Reason)
	{
		switch (Reason)
		{
		case EPetCommandReason::None: return TEXT("None");
		case EPetCommandReason::WrongRecipient: return TEXT("WrongRecipient");
		case EPetCommandReason::NotReady: return TEXT("NotReady");
		case EPetCommandReason::Downed: return TEXT("Downed");
		case EPetCommandReason::Gone: return TEXT("Gone");
		case EPetCommandReason::Duplicate: return TEXT("Duplicate");
		case EPetCommandReason::Stale: return TEXT("Stale");
		case EPetCommandReason::InvalidPayload: return TEXT("InvalidPayload");
		case EPetCommandReason::TargetLost: return TEXT("TargetLost");
		case EPetCommandReason::UnsupportedTarget: return TEXT("UnsupportedTarget");
		case EPetCommandReason::SkillUnavailable: return TEXT("SkillUnavailable");
		case EPetCommandReason::MovementOwnedByPlayer: return TEXT("MovementOwnedByPlayer");
		case EPetCommandReason::Deadline: return TEXT("Deadline");
		case EPetCommandReason::PathFailed: return TEXT("PathFailed");
		case EPetCommandReason::EffectFailed: return TEXT("EffectFailed");
		case EPetCommandReason::Replaced: return TEXT("Replaced");
		case EPetCommandReason::SettingsChanged: return TEXT("SettingsChanged");
		case EPetCommandReason::UnsupportedExecutor: return TEXT("UnsupportedExecutor");
		case EPetCommandReason::InvalidTarget: return TEXT("InvalidTarget");
		default: return TEXT("Unknown");
		}
	}
}

void UPlayerHUDWidget::NativeDestruct()
{
	// 위젯 파괴 시 모든 명령·수명·안내 델리게이트와 타이머 정리
	HideAnnouncement();
	UnbindCommandDelegates();
	CombatSlotSnapshots.Reset();
	GuardMarkerSnapshots.Reset();
	LatestCommandResultSnapshots.Reset();
	DisplayedFocusSummary.Reset();
	WeakPlayerCharacter.Reset();
	ActiveLevelUpWidget.Reset();

	Super::NativeDestruct();
}

void UPlayerHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown || !World->IsGameWorld() || GuardMarkerSnapshots.IsEmpty())
	{
		return;
	}

	// 활성 Guard 좌표마다 슬롯별 비충돌 월드 마커 렌더링
	for (const FPetGuardMarkerSnapshot& Marker : GuardMarkerSnapshots)
	{
		const FColor MarkerColor = Marker.SlotNumber == 1 ? FColor(90, 215, 255)
			: Marker.SlotNumber == 2 ? FColor(255, 190, 80)
			: Marker.SlotNumber == 3 ? FColor(135, 240, 145)
			: FColor(235, 130, 230);
		const FVector MarkerPos = Marker.Location + FVector(0.f, 0.f, 6.f);
		DrawDebugCircle(World, MarkerPos, 55.f, 24, MarkerColor, false, -1.f, 0, 2.f,
			FVector::ForwardVector, FVector::RightVector, false);
		DrawDebugString(World, MarkerPos + FVector(0.f, 0.f, 36.f),
			FString::Printf(TEXT("Guard S%d"), Marker.SlotNumber), nullptr, MarkerColor, 0.f, false, 1.f);
	}
}

void UPlayerHUDWidget::InitializeWidget(APlayerCharacter* PlayerCharacter)
{
	if (!PlayerCharacter)
	{
		return;
	}

	// 재초기화 시 이전 바인딩을 먼저 해제하여 중복 구독 방지
	UnbindCommandDelegates();
	WeakPlayerCharacter = PlayerCharacter;

	UPlayerHealthComponent* HealthComp = PlayerCharacter->GetPlayerHealthComp();
	ACombatPlayerState* PlayerState = PlayerCharacter->GetPlayerState<ACombatPlayerState>();
	UPlayerExperienceComponent* ExperienceComp = PlayerState ? PlayerState->GetPlayerExperienceComponent() : nullptr;
	UPetManagerComponent* PetManagerComp = PlayerCharacter->GetPetManagerComp();
	ADefaultPlayerController* PlayerController = Cast<ADefaultPlayerController>(PlayerCharacter->GetController());

	if (HealthComp)
	{
		if (HealthBarWidget)
		{
			HealthBarWidget->InitializeWidget(HealthComp);
		}
		if (GameOverWidget)
		{
			GameOverWidget->InitializeWidget(HealthComp);
		}
		UE_LOG(LogTemp, Display, TEXT("[UPlayerHUDWidget] HealthComp 초기화 완료"));
	}

	if (PlayerState && ExperienceComp && PlayerExpBarWidget)
	{
		PlayerExpBarWidget->InitializeWidget(ExperienceComp);
		UE_LOG(LogTemp, Display, TEXT("[UPlayerHUDWidget] PlayerState와 ExperienceComp 초기화 완료"));
	}

	if (HealthComp && PlayerState && GameStatusWidget)
	{
		GameStatusWidget->InitializeWidget(HealthComp, PlayerState);
		UE_LOG(LogTemp, Display, TEXT("[UPlayerHUDWidget] GameStatusWidget 초기화 완료"));
	}

	if (PetManagerComp)
	{
		BoundPetManager = PetManagerComp;
		if (PetSelectionWidget)
		{
			PetSelectionWidget->OnPetSelected.RemoveDynamic(this, &UPlayerHUDWidget::HandlePetSelected);
			PetSelectionWidget->OnPetSelected.AddDynamic(this, &UPlayerHUDWidget::HandlePetSelected);
		}

		PetAddedHandle = PetManagerComp->OnPetAdded.AddUObject(this, &UPlayerHUDWidget::HandlePetAddAndRemove);
		PetRemovedHandle = PetManagerComp->OnPetRemoved.AddUObject(this, &UPlayerHUDWidget::HandlePetAddAndRemove);
		CommandSelectionHandle = PetManagerComp->OnPetCommandSelectionChanged.AddUObject(this, &UPlayerHUDWidget::HandlePetCommandSelectionChanged);
		CommandDispatchedHandle = PetManagerComp->OnPetCommandDispatched.AddUObject(this, &UPlayerHUDWidget::HandlePetCommandDispatched);
		HandlePetAddAndRemove(PetManagerComp);
		UE_LOG(LogTemp, Display, TEXT("[UPlayerHUDWidget] PetManagerComp 초기화 완료"));
	}

	if (PlayerController)
	{
		BoundPlayerController = PlayerController;
		CommandFocusHandle = PlayerController->OnPetCommandFocusChanged.AddUObject(this, &UPlayerHUDWidget::HandlePetCommandFocusChanged);
	}

	if (PetDetailWidget && PetManagerComp)
	{
		PetItemReceivedHandle = PetManagerComp->OnPetItemReceived.AddUObject(PetDetailWidget, &UPetDetailWidget::UpdatePetDetail);
		PetDetailWidget->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 게임 이벤트 안내 배너 구독 및 폴백 위젯 준비
	if (UWorld* World = GetWorld())
	{
		if (ABornToEndureGameModeBase* GameMode = World->GetAuthGameMode<ABornToEndureGameModeBase>())
		{
			BoundGameMode = GameMode;
			GameAnnouncementHandle = GameMode->OnGameAnnouncement.AddUObject(this, &UPlayerHUDWidget::ShowAnnouncement);
		}
	}
	EnsureAnnouncementWidgets();

	// 선택적 바인딩 위젯이 없으면 런타임 오버레이 구성 후 소스 스냅샷으로 즉시 복원
	EnsureCommandOverlayWidgets();
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::ShowLevelUpWidget(FLevelUpDataBundle LevelUpData)
{
	if (!LevelUpWidgetClass)
	{
		return;
	}

	ULevelUpRewardWidget* LevelUpWidget = CreateWidget<ULevelUpRewardWidget>(GetWorld(), LevelUpWidgetClass);
	if (LevelUpWidget)
	{
		ActiveLevelUpWidget = LevelUpWidget;
		LevelUpWidget->InitializeWithLevelUpData(LevelUpData); /// 레벨업 보상 창에 데이터 전달
		LevelUpWidget->AddToViewport(100);
		UE_LOG(LogTemp, Warning, TEXT("[UPlayerHUDWidget] 레벨업 창 활성화"));
	}
}

bool UPlayerHUDWidget::TogglePetDetailWidget()
{
	if (!PetDetailWidget)
	{
		return false;
	}

	bIsPetDetailWidgetVisible = !bIsPetDetailWidgetVisible;
	PetDetailWidget->SetVisibility(bIsPetDetailWidgetVisible ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	UE_LOG(LogTemp, Warning, TEXT("[UPlayerHUDWidget] TogglePetDetailWidget: %s"), bIsPetDetailWidgetVisible ? TEXT("Visible") : TEXT("Hidden"));
	return bIsPetDetailWidgetVisible;
}

bool UPlayerHUDWidget::IsLevelUpRewardOpen() const
{
#if WITH_DEV_AUTOMATION_TESTS
	if (bForceLevelUpRewardOpenForTest)
	{
		return true;
	}
#endif
	const ULevelUpRewardWidget* RewardWidget = ActiveLevelUpWidget.Get();
	if (!IsValid(RewardWidget) || !RewardWidget->IsInViewport())
	{
		return false;
	}

	const ESlateVisibility CurrentVisibility = RewardWidget->GetVisibility();
	return CurrentVisibility != ESlateVisibility::Collapsed && CurrentVisibility != ESlateVisibility::Hidden;
}

void UPlayerHUDWidget::RefreshCommandHUDFromSnapshots()
{
	CombatSlotSnapshots.Reset();
	GuardMarkerSnapshots.Reset();
	DisplayedFocusSummary = TEXT("Focus: None");

	const UPetManagerComponent* Manager = BoundPetManager.Get();
	if (IsValid(Manager))
	{
		CombatSlotSnapshots.Reserve(4);
		for (int32 SlotNumber = 1; SlotNumber <= 4; ++SlotNumber)
		{
			FPetCombatSlotSnapshot SlotSnap;
			SlotSnap.SlotNumber = SlotNumber;
			SlotSnap.PetId = Manager->GetSlotPetId(SlotNumber);

			const APetCompanionCharacter* Pet = Manager->GetPetInSlot(SlotNumber);
			if (IsValid(Pet) && !Pet->IsActorBeingDestroyed())
			{
				const FPetCommandState& State = Pet->GetCommandState();
				const FText PetName = Pet->GetPetName();
				SlotSnap.bOccupied = true;
				SlotSnap.bSelected = Manager->IsAllSlotsSelected() || Manager->GetSelectedSlot() == SlotNumber;
				SlotSnap.DisplayName = PetName.IsEmpty() ? Pet->GetName() : PetName.ToString();
				SlotSnap.LifeState = Pet->GetLifeState();
				SlotSnap.Tactic = State.Tactic;
				SlotSnap.bStop = State.bStop;
				SlotSnap.bAutoSkill = State.bAutoSkill;
				SlotSnap.bHasGuardLocation = State.GuardLocation.IsSet();
				SlotSnap.GuardLocation = State.GuardLocation.Get(FVector::ZeroVector);

				if (State.Tactic == EPetTactic::Guard && State.GuardLocation.IsSet())
				{
					FPetGuardMarkerSnapshot Marker;
					Marker.SlotNumber = SlotNumber;
					Marker.PetId = Pet->GetPetInstanceId();
					Marker.Location = State.GuardLocation.GetValue();
					GuardMarkerSnapshots.Add(Marker);
				}
			}
			CombatSlotSnapshots.Add(MoveTemp(SlotSnap));
		}

		if (LatestCommandResultSnapshots.IsEmpty() && !Manager->GetLastDispatchResults().IsEmpty())
		{
			LatestCommandResultSnapshots = Manager->GetLastDispatchResults();
		}
	}

	if (const ADefaultPlayerController* PC = BoundPlayerController.Get(); IsValid(PC))
	{
		if (const TOptional<FPetCommandFocus> Focus = PC->CaptureFocusTarget(); Focus.IsSet())
		{
			if (const AActor* TargetActor = Focus->Actor.Get(); IsValid(TargetActor))
			{
				DisplayedFocusSummary = Focus->Enemy.IsCurrent()
					? FString::Printf(TEXT("Focus: %s (Gen %u)"), *TargetActor->GetName(), Focus->Enemy.ActivationGeneration)
					: FString::Printf(TEXT("Focus: %s"), *TargetActor->GetName());
			}
		}
	}

	UpdateCommandOverlayText();
}

void UPlayerHUDWidget::UnbindCommandDelegates()
{
	if (UPetManagerComponent* Manager = BoundPetManager.Get())
	{
		Manager->OnPetAdded.Remove(PetAddedHandle);
		Manager->OnPetRemoved.Remove(PetRemovedHandle);
		Manager->OnPetItemReceived.Remove(PetItemReceivedHandle);
		Manager->OnPetCommandSelectionChanged.Remove(CommandSelectionHandle);
		Manager->OnPetCommandDispatched.Remove(CommandDispatchedHandle);
	}
	PetAddedHandle.Reset();
	PetRemovedHandle.Reset();
	PetItemReceivedHandle.Reset();
	CommandSelectionHandle.Reset();
	CommandDispatchedHandle.Reset();
	BoundPetManager.Reset();

	if (ADefaultPlayerController* PC = BoundPlayerController.Get())
	{
		PC->OnPetCommandFocusChanged.Remove(CommandFocusHandle);
	}
	CommandFocusHandle.Reset();
	BoundPlayerController.Reset();

	if (ABornToEndureGameModeBase* GameMode = BoundGameMode.Get())
	{
		GameMode->OnGameAnnouncement.Remove(GameAnnouncementHandle);
	}
	GameAnnouncementHandle.Reset();
	BoundGameMode.Reset();

	if (PetSelectionWidget)
	{
		PetSelectionWidget->OnPetSelected.RemoveDynamic(this, &UPlayerHUDWidget::HandlePetSelected);
	}

	for (const FBoundPetHandles& Entry : BoundPets)
	{
		if (APetCompanionCharacter* Pet = Entry.Pet.Get())
		{
			Pet->OnPetCommandResults.Remove(Entry.CommandResultsHandle);
			Pet->OnPetLifeStateChanged.Remove(Entry.LifeStateHandle);
		}
	}
	BoundPets.Reset();
}

void UPlayerHUDWidget::RebindOwnedPetDelegates(UPetManagerComponent* PetManagerComp)
{
	for (const FBoundPetHandles& Entry : BoundPets)
	{
		if (APetCompanionCharacter* Pet = Entry.Pet.Get())
		{
			Pet->OnPetCommandResults.Remove(Entry.CommandResultsHandle);
			Pet->OnPetLifeStateChanged.Remove(Entry.LifeStateHandle);
		}
	}
	BoundPets.Reset();

	if (!IsValid(PetManagerComp))
	{
		return;
	}

	for (APetCompanionCharacter* Pet : PetManagerComp->GetPetList())
	{
		if (!IsValid(Pet) || Pet->IsActorBeingDestroyed())
		{
			continue;
		}

		FBoundPetHandles Entry;
		Entry.Pet = Pet;
		Entry.CommandResultsHandle = Pet->OnPetCommandResults.AddUObject(this, &UPlayerHUDWidget::HandlePetCommandResults);
		Entry.LifeStateHandle = Pet->OnPetLifeStateChanged.AddUObject(this, &UPlayerHUDWidget::HandlePetLifeStateChanged);
		BoundPets.Add(Entry);
	}
}

void UPlayerHUDWidget::EnsureCommandOverlayWidgets()
{
	if (!RootCanvasPanel || !WidgetTree)
	{
		return;
	}

	const bool bNeedFallback = !PetCommandSlotsText || !PetFocusStatusText || !PetCommandResultText || !PetGuardMarkerText;
	if (!bNeedFallback)
	{
		return;
	}

	if (!FallbackCommandOverlayBox)
	{
		FallbackCommandOverlayBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PetCommandFallbackOverlay"));
		if (!FallbackCommandOverlayBox)
		{
			return;
		}
		FallbackCommandOverlayBox->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (UCanvasPanelSlot* CanvasSlot = RootCanvasPanel->AddChildToCanvas(FallbackCommandOverlayBox))
		{
			CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 0.f, 0.f));
			CanvasSlot->SetPosition(FVector2D(24.f, 180.f));
			CanvasSlot->SetAutoSize(true);
		}
	}

	const auto CreateFallbackText = [this](TObjectPtr<UTextBlock>& Field, const TCHAR* WidgetName)
	{
		if (!Field && FallbackCommandOverlayBox)
		{
			Field = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WidgetName);
			if (Field)
			{
				Field->SetVisibility(ESlateVisibility::HitTestInvisible);
				FSlateFontInfo FontInfo = Field->GetFont();
				FontInfo.Size = 13;
				Field->SetFont(FontInfo);
				Field->SetShadowOffset(FVector2D(1.f, 1.f));
				Field->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.85f));
				FallbackCommandOverlayBox->AddChildToVerticalBox(Field);
			}
		}
	};

	CreateFallbackText(PetCommandSlotsText, TEXT("PetCommandSlotsText"));
	CreateFallbackText(PetFocusStatusText, TEXT("PetFocusStatusText"));
	CreateFallbackText(PetCommandResultText, TEXT("PetCommandResultText"));
	CreateFallbackText(PetGuardMarkerText, TEXT("PetGuardMarkerText"));
}

void UPlayerHUDWidget::EnsureAnnouncementWidgets()
{
	if (!RootCanvasPanel || !WidgetTree)
	{
		return;
	}

	if (AnnouncementTitleText)
	{
		if (AnnouncementContainer && !bAnnouncementVisible)
		{
			AnnouncementContainer->SetVisibility(ESlateVisibility::Collapsed);
		}
		return;
	}

	if (!FallbackAnnouncementBox)
	{
		FallbackAnnouncementBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("GameAnnouncementFallbackBox"));
		if (!FallbackAnnouncementBox)
		{
			return;
		}
		FallbackAnnouncementBox->SetVisibility(ESlateVisibility::Collapsed);
		if (UCanvasPanelSlot* CanvasSlot = RootCanvasPanel->AddChildToCanvas(FallbackAnnouncementBox))
		{
			CanvasSlot->SetAnchors(FAnchors(0.5f, 0.14f, 0.5f, 0.14f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			CanvasSlot->SetPosition(FVector2D(0.f, 0.f));
			CanvasSlot->SetAutoSize(true);
		}
	}

	if (!AnnouncementContainer)
	{
		AnnouncementContainer = FallbackAnnouncementBox;
	}

	// 단순 안내 제목·부제 텍스트 생성
	const auto CreateNoticeText = [this](TObjectPtr<UTextBlock>& Field, const TCHAR* Name, int32 FontSize, const FLinearColor& Color)
	{
		if (!Field && FallbackAnnouncementBox)
		{
			Field = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
			if (Field)
			{
				Field->SetVisibility(ESlateVisibility::HitTestInvisible);
				Field->SetJustification(ETextJustify::Center);
				Field->SetColorAndOpacity(FSlateColor(Color));
				FSlateFontInfo FontInfo = Field->GetFont();
				FontInfo.Size = FontSize;
				Field->SetFont(FontInfo);
				Field->SetShadowOffset(FVector2D(1.5f, 1.5f));
				Field->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.9f));
				FallbackAnnouncementBox->AddChildToVerticalBox(Field);
			}
		}
	};

	CreateNoticeText(AnnouncementTitleText, TEXT("AnnouncementTitleText"), 28, FLinearColor(1.f, 0.95f, 0.65f, 1.f));
	CreateNoticeText(AnnouncementSubtitleText, TEXT("AnnouncementSubtitleText"), 16, FLinearColor(0.95f, 0.95f, 0.95f, 1.f));
}

void UPlayerHUDWidget::ShowAnnouncement(const FGameAnnouncementData& Data)
{
	if (Data.Title.IsEmpty())
	{
		return;
	}

	EnsureAnnouncementWidgets();
	CurrentAnnouncementTitle = Data.Title;
	bAnnouncementVisible = true;

	if (AnnouncementTitleText)
	{
		AnnouncementTitleText->SetText(Data.Title);
	}
	if (AnnouncementSubtitleText)
	{
		AnnouncementSubtitleText->SetText(Data.Subtitle);
		AnnouncementSubtitleText->SetVisibility(Data.Subtitle.IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}
	if (AnnouncementContainer)
	{
		AnnouncementContainer->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	else if (FallbackAnnouncementBox)
	{
		FallbackAnnouncementBox->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	// 자동 숨김 타이머 갱신
	if (UWorld* World = GetWorld(); World && !World->bIsTearingDown)
	{
		World->GetTimerManager().ClearTimer(AnnouncementTimerHandle);
		const float Duration = FMath::IsFinite(Data.DurationSeconds) ? FMath::Clamp(Data.DurationSeconds, 0.25f, 30.f) : 2.5f;
		World->GetTimerManager().SetTimer(AnnouncementTimerHandle, this, &UPlayerHUDWidget::HideAnnouncement, Duration, false);
	}
}

void UPlayerHUDWidget::HideAnnouncement()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AnnouncementTimerHandle);
	}

	bAnnouncementVisible = false;
	CurrentAnnouncementTitle = FText::GetEmpty();

	if (AnnouncementContainer)
	{
		AnnouncementContainer->SetVisibility(ESlateVisibility::Collapsed);
	}
	else if (FallbackAnnouncementBox)
	{
		FallbackAnnouncementBox->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UPlayerHUDWidget::UpdateCommandOverlayText()
{
	if (PetCommandSlotsText)
	{
		TArray<FString> Parts;
		for (const FPetCombatSlotSnapshot& SlotSnap : CombatSlotSnapshots)
		{
			if (!SlotSnap.bOccupied)
			{
				Parts.Add(FString::Printf(TEXT("[%d:-]"), SlotSnap.SlotNumber));
				continue;
			}
			Parts.Add(FString::Printf(TEXT("%s%d:%s(%s%s%s)%s"),
				SlotSnap.bSelected ? TEXT("*") : TEXT(""),
				SlotSnap.SlotNumber,
				*SlotSnap.DisplayName,
				GetTacticDisplayLabel(SlotSnap.Tactic),
				SlotSnap.bStop ? TEXT(",Stop") : TEXT(""),
				SlotSnap.bAutoSkill ? TEXT("") : TEXT(",Manual"),
				SlotSnap.LifeState == EPetLifeState::Downed ? TEXT("[Downed]") : TEXT("")));
		}
		PetCommandSlotsText->SetText(FText::FromString(FString::Join(Parts, TEXT(" "))));
	}

	if (PetFocusStatusText)
	{
		PetFocusStatusText->SetText(FText::FromString(DisplayedFocusSummary));
	}

	if (PetCommandResultText)
	{
		if (LatestCommandResultSnapshots.IsEmpty())
		{
			PetCommandResultText->SetText(FText::FromString(TEXT("Cmd: None")));
		}
		else
		{
			TArray<FString> Parts;
			for (const FPetCommandDispatchResult& Entry : LatestCommandResultSnapshots)
			{
				Parts.Add(FString::Printf(TEXT("S%d#%llu:%s(%s)"),
					Entry.SlotNumber,
					Entry.Result.OrderSequence,
					GetOutcomeDisplayLabel(Entry.Result.Outcome),
					GetReasonDisplayLabel(Entry.Result.Reason)));
			}
			PetCommandResultText->SetText(FText::FromString(TEXT("Cmd: ") + FString::Join(Parts, TEXT(" | "))));
		}
	}

	if (PetGuardMarkerText)
	{
		if (GuardMarkerSnapshots.IsEmpty())
		{
			PetGuardMarkerText->SetText(FText::FromString(TEXT("Guard Markers: 0")));
		}
		else
		{
			TArray<FString> Parts;
			for (const FPetGuardMarkerSnapshot& Marker : GuardMarkerSnapshots)
			{
				Parts.Add(FString::Printf(TEXT("S%d(%.0f,%.0f,%.0f)"),
					Marker.SlotNumber, Marker.Location.X, Marker.Location.Y, Marker.Location.Z));
			}
			PetGuardMarkerText->SetText(FText::FromString(
				FString::Printf(TEXT("Guard Markers(%d): %s"), GuardMarkerSnapshots.Num(), *FString::Join(Parts, TEXT(", ")))));
		}
	}
}

void UPlayerHUDWidget::HandlePetCommandSelectionChanged(UPetManagerComponent* PetManagerComp)
{
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::HandlePetCommandDispatched(const TArray<FPetCommandDispatchResult>& Results)
{
	LatestCommandResultSnapshots = Results;
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::HandlePetCommandFocusChanged(const TOptional<FPetCommandFocus>& NewFocus)
{
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::HandlePetCommandResults(const TArray<FPetCommandResult>& Results)
{
	const UPetManagerComponent* Manager = BoundPetManager.Get();
	if (IsValid(Manager))
	{
		for (const FPetCommandResult& Result : Results)
		{
			const int32 SlotNumber = Manager->FindPetSlot(Result.PetId);
			FPetCommandDispatchResult* Existing = LatestCommandResultSnapshots.FindByPredicate([&Result](const FPetCommandDispatchResult& Entry)
			{
				return Entry.Result.PetId == Result.PetId && Entry.Result.OrderSequence == Result.OrderSequence;
			});
			if (Existing)
			{
				Existing->Result = Result;
				if (SlotNumber != 0)
				{
					Existing->SlotNumber = SlotNumber;
				}
			}
			else
			{
				LatestCommandResultSnapshots.Add({ SlotNumber, Result });
			}
		}
	}
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::HandlePetLifeStateChanged(APetCompanionCharacter* Pet, EPetLifeState NewLifeState)
{
	RefreshCommandHUDFromSnapshots();
}

void UPlayerHUDWidget::HandlePetAddAndRemove(UPetManagerComponent* PetManagerComp)
{
	if (PetSelectionWidget && PetManagerComp)
	{
		PetSelectionWidget->InitializeWidget(PetManagerComp);
	}
	RebindOwnedPetDelegates(PetManagerComp);
	RefreshCommandHUDFromSnapshots();
	UE_LOG(LogTemp, Display, TEXT("[UPlayerHUDWidget] PetManagerComp 초기화 완료"));
}

void UPlayerHUDWidget::HandlePetSelected(APetCompanionCharacter* InSelectedPet)
{
	if (!InSelectedPet || !PetDetailWidget)
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("[UPlayerHUDWidget] HandlePetSelected: 선택된 펫: %s"), *InSelectedPet->GetName());

	// 능력치 위젯, 아이템 위젯에 데이터를 전달
	PetDetailWidget->UpdatePetDetail(InSelectedPet);
}
