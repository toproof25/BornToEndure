/**
 * @file GameStatusRowWidget.cpp
 * @brief 개별 Pet 인스턴스의 처치 수, 총 피해 및 출처별 세부 내역 UI 렌더링을 구현합니다.
 */

#include "UI/GameStatusRowWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"

void UGameStatusRowWidget::InitializeWidget(UTexture2D* InIcon, FName InName, int32 InTotalCount, int32 InTotalDamage)
{
	if (Icon && InIcon)
	{
		Icon->SetBrushFromTexture(InIcon);
	}

	if (Name)
	{
		Name->SetText(FText::FromName(InName));
	}

	if (TotalCount)
	{
		TotalCount->SetText(FText::FromString(FString::Printf(TEXT("처치 %d"), InTotalCount)));
	}

	if (TotalDamage)
	{
		TotalDamage->SetText(FText::FromString(FString::Printf(TEXT("피해 %d"), InTotalDamage)));
	}

	if (BreakdownList)
	{
		BreakdownList->ClearChildren();
		BreakdownList->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (BreakdownSummaryText)
	{
		BreakdownSummaryText->SetText(FText::GetEmpty());
		BreakdownSummaryText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (FallbackBreakdownText)
	{
		FallbackBreakdownText->SetText(FText::GetEmpty());
		FallbackBreakdownText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UGameStatusRowWidget::InitializeWithPetStats(
	UTexture2D* InIcon,
	const FPetInstanceCombatStats& InStats,
	bool bShowInstanceOrdinal,
	float RunTotalDamage)
{
	if (Icon && InIcon)
	{
		Icon->SetBrushFromTexture(InIcon);
	}

	if (Name)
	{
		Name->SetText(FormatPetDisplayTitle(InStats, bShowInstanceOrdinal));
	}

	if (TotalCount)
	{
		TotalCount->SetText(FText::FromString(FString::Printf(TEXT("처치 %d"), InStats.KillCount)));
	}

	if (TotalDamage)
	{
		const int32 RoundedDamage = FMath::RoundToInt(InStats.TotalDamage);
		if (RunTotalDamage > KINDA_SMALL_NUMBER)
		{
			const float SharePercent = FMath::Clamp((InStats.TotalDamage / RunTotalDamage) * 100.f, 0.f, 100.f);
			TotalDamage->SetText(FText::FromString(
				FString::Printf(TEXT("피해 %d (%.1f%%)"), RoundedDamage, SharePercent)));
		}
		else
		{
			TotalDamage->SetText(FText::FromString(FString::Printf(TEXT("피해 %d"), RoundedDamage)));
		}
	}

	PopulateBreakdownUI(InStats);
}

FText UGameStatusRowWidget::FormatPetDisplayTitle(const FPetInstanceCombatStats& Stats, bool bShowInstanceOrdinal)
{
	const FString BaseName = !Stats.PetDisplayName.IsEmpty()
		? Stats.PetDisplayName.ToString()
		: (!Stats.PetRowName.IsNone() ? Stats.PetRowName.ToString() : TEXT("Pet"));

	if (bShowInstanceOrdinal && Stats.InstanceOrdinal > 0)
	{
		return FText::FromString(FString::Printf(TEXT("%s #%d"), *BaseName, Stats.InstanceOrdinal));
	}
	return FText::FromString(BaseName);
}

FString UGameStatusRowWidget::BuildBreakdownSummaryString(const FPetInstanceCombatStats& Stats)
{
	const TArray<FCombatDamageSourceStat> Breakdown = Stats.GetSortedDamageBreakdown();
	if (Breakdown.IsEmpty())
	{
		return TEXT("세부 피해 기록 없음");
	}

	TArray<FString> Lines;
	Lines.Reserve(Breakdown.Num());
	for (const FCombatDamageSourceStat& Entry : Breakdown)
	{
		const FString CategoryLabel = FPetInstanceCombatStats::GetCategoryDisplayLabel(Entry.Category).ToString();
		const FString SourceLabel = !Entry.DisplayName.IsEmpty()
			? Entry.DisplayName.ToString()
			: Entry.SourceId.ToString();
		const int32 Rounded = FMath::RoundToInt(Entry.TotalDamage);
		const float Share = Stats.TotalDamage > KINDA_SMALL_NUMBER
			? FMath::Clamp((Entry.TotalDamage / Stats.TotalDamage) * 100.f, 0.f, 100.f)
			: 0.f;
		Lines.Add(FString::Printf(TEXT("  [%s] %s: %d (%.1f%%)"), *CategoryLabel, *SourceLabel, Rounded, Share));
	}
	return FString::Join(Lines, TEXT("\n"));
}

void UGameStatusRowWidget::PopulateBreakdownUI(const FPetInstanceCombatStats& Stats)
{
	const TArray<FCombatDamageSourceStat> Breakdown = Stats.GetSortedDamageBreakdown();

	// 1. Designer에서 BreakdownList가 바인딩된 경우 항목별 텍스트 행으로 구성
	if (BreakdownList && WidgetTree)
	{
		BreakdownList->ClearChildren();
		if (Breakdown.IsEmpty())
		{
			BreakdownList->SetVisibility(ESlateVisibility::Collapsed);
			return;
		}

		BreakdownList->SetVisibility(ESlateVisibility::Visible);
		for (const FCombatDamageSourceStat& Entry : Breakdown)
		{
			UTextBlock* LineText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			if (!LineText)
			{
				continue;
			}
			const FString CategoryLabel = FPetInstanceCombatStats::GetCategoryDisplayLabel(Entry.Category).ToString();
			const FString SourceLabel = !Entry.DisplayName.IsEmpty()
				? Entry.DisplayName.ToString()
				: Entry.SourceId.ToString();
			const int32 Rounded = FMath::RoundToInt(Entry.TotalDamage);
			const float Share = Stats.TotalDamage > KINDA_SMALL_NUMBER
				? FMath::Clamp((Entry.TotalDamage / Stats.TotalDamage) * 100.f, 0.f, 100.f)
				: 0.f;

			LineText->SetText(FText::FromString(
				FString::Printf(TEXT("[%s] %s · %d (%.1f%%)"), *CategoryLabel, *SourceLabel, Rounded, Share)));
			FSlateFontInfo Font = LineText->GetFont();
			Font.Size = 12;
			LineText->SetFont(Font);
			LineText->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.90f, 0.96f, 0.95f)));

			if (UVerticalBoxSlot* BoxSlot = BreakdownList->AddChildToVerticalBox(LineText))
			{
				BoxSlot->SetPadding(FMargin(12.f, 2.f, 4.f, 2.f));
			}
		}
		return;
	}

	// 2. 단일 요약 TextBlock이 바인딩된 경우 다중 행 텍스트로 채움
	const FString SummaryStr = BuildBreakdownSummaryString(Stats);
	if (BreakdownSummaryText)
	{
		BreakdownSummaryText->SetText(FText::FromString(SummaryStr));
		BreakdownSummaryText->SetVisibility(Breakdown.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		return;
	}

	// 3. 선택적 Designer 바인딩이 모두 없는 WBP를 위한 안전한 프로그램 폴백
	if (!WidgetTree)
	{
		return;
	}
	if (!FallbackBreakdownText)
	{
		if (UPanelWidget* RootPanel = Cast<UPanelWidget>(WidgetTree->RootWidget))
		{
			FallbackBreakdownText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
			if (FallbackBreakdownText)
			{
				FSlateFontInfo Font = FallbackBreakdownText->GetFont();
				Font.Size = 12;
				FallbackBreakdownText->SetFont(Font);
				FallbackBreakdownText->SetColorAndOpacity(FSlateColor(FLinearColor(0.86f, 0.90f, 0.96f, 0.95f)));

				if (UGridPanel* Grid = Cast<UGridPanel>(RootPanel))
				{
					if (UGridSlot* GridSlot = Grid->AddChildToGrid(FallbackBreakdownText, 1, 1))
					{
						GridSlot->SetColumnSpan(3);
						GridSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 6.f));
					}
				}
				else
				{
					RootPanel->AddChild(FallbackBreakdownText);
				}
			}
		}
	}

	if (FallbackBreakdownText)
	{
		FallbackBreakdownText->SetText(FText::FromString(SummaryStr));
		FallbackBreakdownText->SetVisibility(Breakdown.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}
