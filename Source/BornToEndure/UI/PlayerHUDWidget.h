/**
 * @file PlayerHUDWidget.h
 * @brief 플레이어의 HUD를 관리하는 위젯 헤더
 * 
 * - 이 파일은 플레이어의 Main HUD를 관리를 목적으로 구현
 * - 경험치 Bar과 레벨 텍스트를 관리한다
 */
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Component/PetManagerComponent.h"
#include "Core/DefaultPlayerController.h"
#include "Data/GameTypes.h"
#include "Stat/PetStatTypes.h"

#include "PlayerHUDWidget.generated.h"

class UCanvasPanel;
class UTextBlock;
class UProgressBar;
class UVerticalBox;
class UPlayerHealthBarWidget;
class APlayerCharacter;
class APetCompanionCharacter;
class UGameOverWidget;
class UPlayerExpBarWidget;
class UGameStatusWidget;
class ULevelUpRewardWidget;
class UPetSelectionWidget;
class UPetManagerComponent;
class UPetDetailWidget;

/** Guard 전술 마커의 슬롯별 읽기 전용 스냅샷입니다. */
struct FPetGuardMarkerSnapshot
{
	int32 SlotNumber = 0;
	FGuid PetId;
	FVector Location = FVector::ZeroVector;
};

/** 전투 명령 슬롯 HUD 표시용 읽기 전용 스냅샷입니다. */
struct FPetCombatSlotSnapshot
{
	int32 SlotNumber = 0;
	FGuid PetId;
	FString DisplayName;
	bool bOccupied = false;
	bool bSelected = false;
	EPetLifeState LifeState = EPetLifeState::Alive;
	EPetTactic Tactic = EPetTactic::Follow;
	bool bStop = false;
	bool bAutoSkill = true;
	bool bHasGuardLocation = false;
	FVector GuardLocation = FVector::ZeroVector;
};

UCLASS()
class BORNTOENDURE_API UPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UCanvasPanel> RootCanvasPanel;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPlayerHealthBarWidget> HealthBarWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPlayerExpBarWidget> PlayerExpBarWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPetSelectionWidget> PetSelectionWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPetDetailWidget> PetDetailWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UGameOverWidget> GameOverWidget;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UGameStatusWidget> GameStatusWidget;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = UI)
	TSubclassOf<ULevelUpRewardWidget> LevelUpWidgetClass;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PetCommandSlotsText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PetFocusStatusText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PetCommandResultText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PetGuardMarkerText;

	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	void InitializeWidget(APlayerCharacter* PlayerCharacter);

	void ShowLevelUpWidget(FLevelUpDataBundle LevelUpData);

	bool TogglePetDetailWidget();

	bool IsPetDetailVisible() const { return bIsPetDetailWidgetVisible; }
	bool IsLevelUpRewardOpen() const;

	/** 현재 PetManager·Focus·Pet 상태 스냅샷으로 HUD와 Guard 마커를 즉시 동기화합니다. */
	void RefreshCommandHUDFromSnapshots();

	const TArray<FPetCombatSlotSnapshot>& GetCombatSlotSnapshots() const { return CombatSlotSnapshots; }
	const TArray<FPetGuardMarkerSnapshot>& GetGuardMarkerSnapshots() const { return GuardMarkerSnapshots; }
	const TArray<FPetCommandDispatchResult>& GetLatestCommandResultSnapshots() const { return LatestCommandResultSnapshots; }
	FString GetDisplayedFocusSummary() const { return DisplayedFocusSummary; }

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetP08InputTestAccess;
	bool bForceLevelUpRewardOpenForTest = false;
#endif

	struct FBoundPetHandles
	{
		TWeakObjectPtr<APetCompanionCharacter> Pet;
		FDelegateHandle CommandResultsHandle;
		FDelegateHandle LifeStateHandle;
	};

	void UnbindCommandDelegates();
	void RebindOwnedPetDelegates(UPetManagerComponent* PetManagerComp);
	void EnsureCommandOverlayWidgets();
	void UpdateCommandOverlayText();

	void HandlePetCommandSelectionChanged(UPetManagerComponent* PetManagerComp);
	void HandlePetCommandDispatched(const TArray<FPetCommandDispatchResult>& Results);
	void HandlePetCommandFocusChanged(const TOptional<FPetCommandFocus>& NewFocus);
	void HandlePetCommandResults(const TArray<FPetCommandResult>& Results);
	void HandlePetLifeStateChanged(APetCompanionCharacter* Pet, EPetLifeState NewLifeState);

	bool bIsPetDetailWidgetVisible = false;

	TWeakObjectPtr<APlayerCharacter> WeakPlayerCharacter;
	TWeakObjectPtr<UPetManagerComponent> BoundPetManager;
	TWeakObjectPtr<ADefaultPlayerController> BoundPlayerController;
	TWeakObjectPtr<ULevelUpRewardWidget> ActiveLevelUpWidget;

	FDelegateHandle PetAddedHandle;
	FDelegateHandle PetRemovedHandle;
	FDelegateHandle PetItemReceivedHandle;
	FDelegateHandle CommandSelectionHandle;
	FDelegateHandle CommandDispatchedHandle;
	FDelegateHandle CommandFocusHandle;
	TArray<FBoundPetHandles> BoundPets;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> FallbackCommandOverlayBox;

	TArray<FPetCombatSlotSnapshot> CombatSlotSnapshots;
	TArray<FPetGuardMarkerSnapshot> GuardMarkerSnapshots;
	TArray<FPetCommandDispatchResult> LatestCommandResultSnapshots;
	FString DisplayedFocusSummary;

	UFUNCTION()
	void HandlePetAddAndRemove(UPetManagerComponent* PetManagerComp);

	UFUNCTION()
	void HandlePetSelected(APetCompanionCharacter* InSelectedPet);
};
