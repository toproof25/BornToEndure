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
#include "Component/PetItemComponent.h"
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
	CancelPendingReward();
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
	if (bRewardClaimed || bRewardInProgress || PendingRewardRequest.IsValid() || !IsValid(SelectedPet) || SelectedItem.ItemRowName.IsNone())
	{
		return;
	}
	ADefaultPlayerController* PC = GetOwningPlayer<ADefaultPlayerController>();
	UPetManagerComponent* Manager = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!Manager)
	{
		return;
	}

	if (SelectedItem.ItemType == EItemType::Weapon)
	{
		if (!Manager->GetPetList().Contains(SelectedPet) || !SelectedPet->GetItemComponent())
		{
			return;
		}
		const TWeakObjectPtr<ULevelUpRewardWidget> WeakThis(this);
		PendingRewardRequest = SelectedPet->GetItemComponent()->RequestWeaponPreparation(SelectedItem.ItemRowName,
			[WeakThis](FGuid Id, bool bPrepared)
			{
				if (ULevelUpRewardWidget* Widget = WeakThis.Get())
				{
					Widget->CompleteRewardClaim(Id, bPrepared);
				}
			});
		if (PendingRewardRequest.IsValid())
		{
			PendingRewardPet = SelectedPet;
			PendingRewardItem = SelectedItem;
		}
		if (DescriptionText)
		{
			DescriptionText->SetText(FText::FromString(PendingRewardRequest.IsValid()
				? TEXT("무기 보상을 준비하고 있습니다.") : TEXT("보상 준비 요청에 실패했습니다.")));
		}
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


void ULevelUpRewardWidget::CompleteRewardClaim(FGuid RequestId, bool bPrepared)
{
	if (!PendingRewardRequest.IsValid() || PendingRewardRequest != RequestId)
	{
		return;
	}
	ADefaultPlayerController* PC = GetOwningPlayer<ADefaultPlayerController>();
	UPetManagerComponent* Manager = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	APetCompanionCharacter* Pet = PendingRewardPet.Get();
	const FName RowName = PendingRewardItem.ItemRowName;
	TGuardValue<bool> RewardGuard(bRewardInProgress, true);
	const bool bClaimed = bPrepared && !bRewardClaimed && IsInViewport() && Manager && Pet && Pet == SelectedPet
		&& SelectedItem.ItemType == EItemType::Weapon && SelectedItem.ItemRowName == RowName
		&& Manager->TryGivePreparedWeaponToPet(Pet, RowName, RequestId);
	if (PendingRewardRequest != RequestId)
	{
		return;
	}
	CancelPendingReward();
	UE_LOG(LogTemp, Display, TEXT("[ULevelUpRewardWidget] [P07][M01][C2] 보상 커밋 결과 요청=%s 행=%s 성공=%d"),
		*RequestId.ToString(), *RowName.ToString(), bClaimed);
	if (bClaimed)
	{
		bRewardClaimed = true;
		PC->SetGameInputMode();
		RemoveFromParent();
	}
	else if (DescriptionText)
	{
		DescriptionText->SetText(FText::FromString(TEXT("보상 지급에 실패했습니다. 다시 시도해 주세요.")));
	}
}

void ULevelUpRewardWidget::CancelPendingReward()
{
	const FGuid RequestId = PendingRewardRequest;
	APetCompanionCharacter* Pet = PendingRewardPet.Get();
	PendingRewardRequest.Invalidate();
	PendingRewardPet.Reset();
	PendingRewardItem = FItemDataHandle();
	if (RequestId.IsValid() && Pet && Pet->GetItemComponent())
	{
		Pet->GetItemComponent()->CancelWeaponPreparation(RequestId);
	}
}

void ULevelUpRewardWidget::NativeDestruct()
{
	CancelPendingReward();
	Super::NativeDestruct();
}

void ULevelUpRewardWidget::HandlePetSelected(APetCompanionCharacter* InSelectedPet)
{
	if (SelectedPet != InSelectedPet)
	{
		CancelPendingReward();
	}
	SelectedPet = InSelectedPet;
	UE_LOG(LogTemp, Log, TEXT("Pet selected"));
}

void ULevelUpRewardWidget::HandleItemSelected(const FItemDataHandle& InSelectedItem)
{
	if (SelectedItem.ItemType != InSelectedItem.ItemType || SelectedItem.ItemRowName != InSelectedItem.ItemRowName)
	{
		CancelPendingReward();
	}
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
