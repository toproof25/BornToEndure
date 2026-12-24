/**
 * @file GameStatusWidget.h
 * @brief 게임 오버 시 Pet 인스턴스별 처치 수, 총 피해 및 세부 출처별 피해 통계를 표시하는 위젯입니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"

#include "GameStatusWidget.generated.h"

class ACombatPlayerState;
class UGameStatusRowWidget;
class UPlayerHealthComponent;
class UTextBlock;
class UTexture2D;
class UVerticalBox;

UCLASS()
class BORNTOENDURE_API UGameStatusWidget : public UUserWidget
{
	GENERATED_BODY()

public:

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> GameStatusList;

	/** 선택적 런 전체 요약(총 처치·총 피해) 텍스트입니다. 미바인딩 시 목록 상단에 폴백 표시합니다. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RunSummaryText;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GameStatus")
	TSubclassOf<UGameStatusRowWidget> GameStatusRowWidgetClass;

	void InitializeWidget(UPlayerHealthComponent* InPlayerHealthComponent, ACombatPlayerState* InCombatPlayerState);
	void UpdateGameStatus();

protected:
	virtual void NativeDestruct() override;

private:
	UTexture2D* ResolvePetIconTexture(FName PetRowName) const;

	TWeakObjectPtr<UPlayerHealthComponent> PlayerHealthComp;
	TWeakObjectPtr<ACombatPlayerState> CombatPlayerState;
};
