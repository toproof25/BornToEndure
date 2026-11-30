/**
 * @file LevelUpRewardWidget.cpp
 * @brief 선택한 Pet에게 보상을 지급하고 성공한 경우 입력과 보상 화면을 정리합니다.
 */
#include "UI/LevelUpRewardWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Core/DefaultPlayerController.h"
#include "UI/PetEntryWidget.h"
#include "UI/ItemEntryWidget.h"
#include "Components/HorizontalBox.h"
#include "Character/Pet/PetCompanionCharacter.h"
#include "Component/PetManagerComponent.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Data/PetItemDataAsset.h"
#include "Subsystem/ItemPoolSubsystem.h"

void ULevelUpRewardWidget::NativeOnInitialized()
{
	if (ExitButton)
	{
		ExitButton->OnClicked.AddDynamic(this, &ULevelUpRewardWidget::ExitButtonClicked);
	}
}

void ULevelUpRewardWidget::InitializeWithLevelUpData(const FLevelUpDataBundle& InLevelUpData)
{
	bRewardClaimed = false;
	if (!PetListBox || !ItemListBox) return;

	// WBP에서 임시 UI들을 제거
	PetListBox->ClearChildren();
	ItemListBox->ClearChildren();

	if (InLevelUpData.PetList.Num() <= 0 || !PetEntryWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ULevelUpRewardWidget] InitializeWithLevelUpData: No pets to display or PetEntryWidgetClass is not set."));
		return;
	}
	
	bool firstPet = true;
	for (TObjectPtr<APetCompanionCharacter> Pet : InLevelUpData.PetList)
	{
		// Pet 위젯 초기화 로직 추가
		UPetEntryWidget* NewPetEntry = CreateWidget<UPetEntryWidget>(this, PetEntryWidgetClass);
		NewPetEntry->InitializeWithPetData(this, Pet);
		NewPetEntry->OnPetSelectedDelegate.AddDynamic(this, &ULevelUpRewardWidget::HandlePetSelected);
		PetListBox->AddChild(NewPetEntry);

		if (firstPet)
		{
			NewPetEntry->OnPetSelectButtonClicked();
			firstPet = false;
		}
	}

	if (InLevelUpData.RandomItemHandles.Num() <= 0 || !ItemEntryWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ULevelUpRewardWidget] InitializeWithLevelUpData: No items to display or ItemEntryWidgetClass is not set."));
		return;
	}

	UWorld* World = GetWorld();
	if (!World) return;
	UItemPoolSubsystem* ItemPool = World->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>();
	if (!ItemPool) return;

	bool firstItem = true;
	for (FItemDataHandle item : InLevelUpData.RandomItemHandles)
	{
		// Item 위젯 초기화 로직 추가
		UItemEntryWidget* NewItemEntry = CreateWidget<UItemEntryWidget>(this, ItemEntryWidgetClass);
		NewItemEntry->InitializeWithItemData(this, ItemPool, item);
		NewItemEntry->OnItemSelectedDelegate.AddDynamic(this, &ULevelUpRewardWidget::HandleItemSelected);
		ItemListBox->AddChild(NewItemEntry);

		if (firstItem)
		{
			NewItemEntry->OnItemSelectButtonClicked();
			firstItem = false;
		}
	}

	// UI 입력 활성화
	ADefaultPlayerController* PC = GetOwningPlayer<ADefaultPlayerController>();
	if (PC) PC->SetUIInputMode(this, true);
}

void ULevelUpRewardWidget::ExitButtonClicked()
{
	if (bRewardClaimed || bRewardInProgress || !IsValid(SelectedPet) || SelectedItem.ItemRowName.IsNone())
	{
		return;
	}
	ADefaultPlayerController* PC = GetOwningPlayer<ADefaultPlayerController>();
	UPetManagerComponent* Manager = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!Manager)
	{
		return;
	}

	TGuardValue<bool> RewardGuard(bRewardInProgress, true);
	if (!Manager->TryGiveItemToPet(SelectedPet, SelectedItem))
	{
		if (DescriptionText)
		{
			DescriptionText->SetText(FText::FromString(TEXT("보상 지급에 실패했습니다. Pet과 아이템 선택을 확인해 주세요.")));
		}
		UE_LOG(LogTemp, Warning, TEXT("[ULevelUpRewardWidget] [P02][ExitButtonClicked] 지급 실패 선택 유지"));
		return;
	}
	bRewardClaimed = true;
	PC->SetGameInputMode();
	RemoveFromParent();
	UE_LOG(LogTemp, Display, TEXT("[ULevelUpRewardWidget] [P02][ExitButtonClicked] 지급 성공 보상 화면 종료"));
}


void ULevelUpRewardWidget::HandlePetSelected(APetCompanionCharacter* InSelectedPet)
{
	SelectedPet = InSelectedPet;
	UE_LOG(LogTemp, Log, TEXT("Pet selected"));
}

void ULevelUpRewardWidget::HandleItemSelected(const FItemDataHandle& InSelectedItem)
{
	SelectedItem = InSelectedItem;
	UE_LOG(LogTemp, Log, TEXT("[LevelUpRewardWidget] SeletedItem %s"), *SelectedItem.ItemRowName.ToString());
	UE_LOG(LogTemp, Log, TEXT("LevelUpRewardWidget Item selected"));
}

void ULevelUpRewardWidget::OnSelectedPetWidget(UPetEntryWidget* InSelectedPetWidget)
{
	if (!InSelectedPetWidget) return;

	if (SelectedPetWidget)
	{
		SelectedPetWidget->SetSelectedVisual(false);
	}

	SelectedPetWidget = InSelectedPetWidget;
	SelectedPetWidget->SetSelectedVisual(true);
}

void ULevelUpRewardWidget::OnSelectedItemWidget(UItemEntryWidget* InSelectedItemWidget)
{
	if (!InSelectedItemWidget) return;

	if (SelectedItemWidget)
	{
		SelectedItemWidget->SetSelectedVisual(false);
	}

	SelectedItemWidget = InSelectedItemWidget;
	SelectedItemWidget->SetSelectedVisual(true);
}
