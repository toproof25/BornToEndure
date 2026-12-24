/**
 * @file GameStatusWidget.cpp
 * @brief PlayerState의 Pet 인스턴스별 전투 통계를 게임 오버 화면에 렌더링합니다.
 */

#include "UI/GameStatusWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Component/PlayerHealthComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Data/DataTableRow/PetDataRow.h"
#include "Data/GameTypes.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "PlayerState/CombatPlayerState.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "UI/GameStatusRowWidget.h"

void UGameStatusWidget::InitializeWidget(UPlayerHealthComponent* InPlayerHealthComponent, ACombatPlayerState* InCombatPlayerState)
{
	if (!InPlayerHealthComponent || !InCombatPlayerState)
	{
		return;
	}

	// 재초기화 시 이전 구독을 정리해 중복 바인딩 방지
	if (UPlayerHealthComponent* OldHealth = PlayerHealthComp.Get())
	{
		OldHealth->OnPlayerDeath.RemoveAll(this);
	}

	PlayerHealthComp = InPlayerHealthComponent;
	CombatPlayerState = InCombatPlayerState;

	if (GameStatusList)
	{
		GameStatusList->ClearChildren();
	}

	InPlayerHealthComponent->OnPlayerDeath.AddUObject(this, &UGameStatusWidget::UpdateGameStatus);
	SetVisibility(ESlateVisibility::Hidden);
}

void UGameStatusWidget::UpdateGameStatus()
{
	ACombatPlayerState* PS = CombatPlayerState.Get();
	if (!PS || !GameStatusList)
	{
		return;
	}

	SetVisibility(ESlateVisibility::Visible);
	GameStatusList->ClearChildren();

	const TArray<FPetInstanceCombatStats> InstanceStats = PS->GetSortedPetInstanceCombatStats();
	const float RunTotalDamage = PS->GetTotalRunDamage();
	const int32 RunTotalKills = PS->GetTotalRunKills();

	// 전체 요약 헤더 표시
	const FText HeaderText = FText::FromString(FString::Printf(
		TEXT("전투 통계 요약  |  총 처치 %d  |  총 피해 %d"),
		RunTotalKills,
		FMath::RoundToInt(RunTotalDamage)));
	if (RunSummaryText)
	{
		RunSummaryText->SetText(HeaderText);
		RunSummaryText->SetVisibility(ESlateVisibility::Visible);
	}
	else if (WidgetTree)
	{
		if (UTextBlock* FallbackHeader = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass()))
		{
			FallbackHeader->SetText(HeaderText);
			FSlateFontInfo Font = FallbackHeader->GetFont();
			Font.Size = 15;
			FallbackHeader->SetFont(Font);
			FallbackHeader->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.92f, 0.55f, 1.0f)));
			if (UVerticalBoxSlot* HeaderSlot = GameStatusList->AddChildToVerticalBox(FallbackHeader))
			{
				HeaderSlot->SetPadding(FMargin(8.f, 4.f, 8.f, 10.f));
			}
		}
	}

	if (!GameStatusRowWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[UGameStatusWidget] GameStatusRowWidgetClass 미지정으로 행 생성 생략"));
		return;
	}

	// Pet 인스턴스별 세부 통계가 있으면 GUID 단위로 표시
	if (!InstanceStats.IsEmpty())
	{
		TMap<FName, int32> SpeciesCounts;
		for (const FPetInstanceCombatStats& Stats : InstanceStats)
		{
			++SpeciesCounts.FindOrAdd(Stats.PetRowName);
		}

		for (const FPetInstanceCombatStats& Stats : InstanceStats)
		{
			UGameStatusRowWidget* NewRowWidget = CreateWidget<UGameStatusRowWidget>(this, GameStatusRowWidgetClass);
			if (!NewRowWidget)
			{
				continue;
			}
			const bool bShowOrdinal = SpeciesCounts.FindRef(Stats.PetRowName) > 1;
			UTexture2D* PetIcon = ResolvePetIconTexture(Stats.PetRowName);
			NewRowWidget->InitializeWithPetStats(PetIcon, Stats, bShowOrdinal, RunTotalDamage);
			if (UVerticalBoxSlot* RowSlot = GameStatusList->AddChildToVerticalBox(NewRowWidget))
			{
				RowSlot->SetPadding(FMargin(4.f, 4.f, 4.f, 8.f));
			}
		}
		return;
	}

	// 레거시 행별 피해 통계만 기록된 경우 안전 폴백 표시
	const TMap<FName, float>& LegacyStats = PS->GetPetDamageStats();
	for (const TPair<FName, float>& RowData : LegacyStats)
	{
		UGameStatusRowWidget* NewRowWidget = CreateWidget<UGameStatusRowWidget>(this, GameStatusRowWidgetClass);
		if (!NewRowWidget)
		{
			continue;
		}
		NewRowWidget->InitializeWidget(ResolvePetIconTexture(RowData.Key), RowData.Key, 0, FMath::RoundToInt(RowData.Value));
		GameStatusList->AddChildToVerticalBox(NewRowWidget);
	}
}

UTexture2D* UGameStatusWidget::ResolvePetIconTexture(FName PetRowName) const
{
	if (PetRowName.IsNone())
	{
		return nullptr;
	}
	UGameInstance* GI = GetGameInstance();
	UItemPoolSubsystem* Pool = GI ? GI->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FPetDataRow* Row = Pool ? Pool->GetPetDataRowByID(PetRowName) : nullptr;
	if (!Row || Row->PetIcon.IsNull())
	{
		return nullptr;
	}
	return Row->PetIcon.IsValid() ? Row->PetIcon.Get() : Row->PetIcon.LoadSynchronous();
}

void UGameStatusWidget::NativeDestruct()
{
	if (UPlayerHealthComponent* Health = PlayerHealthComp.Get())
	{
		Health->OnPlayerDeath.RemoveAll(this);
	}
	PlayerHealthComp.Reset();
	CombatPlayerState.Reset();

	Super::NativeDestruct();
}

