/**
 * @file GameStatusRowWidget.h
 * @brief 게임 오버 통계 위젯에서 개별 Pet 인스턴스의 요약(처치·총 피해)과 출처별 세부 피해 내역을 표시합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Data/CombatStatisticsTypes.h"
#include "GameStatusRowWidget.generated.h"

class UImage;
class UTextBlock;
class UTexture2D;
class UVerticalBox;

UCLASS()
class BORNTOENDURE_API UGameStatusRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UImage> Icon;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> Name;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TotalCount;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> TotalDamage;

	/** 선택적 세부 피해 목록 컨테이너입니다. WBP에 없으면 프로그램 폴백 텍스트로 표시합니다. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> BreakdownList;

	/** 선택적 단일 텍스트 블록 세부 피해 요약입니다. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> BreakdownSummaryText;

	/** 기존 레거시 통계 표시 진입점을 유지합니다. */
	void InitializeWidget(UTexture2D* InIcon, FName InName, int32 InTotalCount, int32 InTotalDamage);

	/** 개별 Pet 인스턴스의 총 피해·처치 수·세부 출처별 피해 내역을 표시합니다. */
	void InitializeWithPetStats(
		UTexture2D* InIcon,
		const FPetInstanceCombatStats& InStats,
		bool bShowInstanceOrdinal,
		float RunTotalDamage);

	/** 동일 종 다수 인스턴스 여부에 따라 표시 제목을 포맷합니다. */
	static FText FormatPetDisplayTitle(const FPetInstanceCombatStats& Stats, bool bShowInstanceOrdinal);

	/** 출처별 세부 피해를 읽기 쉬운 다중 행 문자열로 포맷합니다. */
	static FString BuildBreakdownSummaryString(const FPetInstanceCombatStats& Stats);

private:
	void PopulateBreakdownUI(const FPetInstanceCombatStats& Stats);

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FallbackBreakdownText;
};
