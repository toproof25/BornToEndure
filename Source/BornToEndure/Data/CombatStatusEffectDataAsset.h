/**
 * @file CombatStatusEffectDataAsset.h
 * @brief 여러 무기와 스킬이 공유하는 상태이상 설정과 표시 정보를 보관합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/CombatStatusEffectTypes.h"
#include "Data/PresentationCueTypes.h"
#include "CombatStatusEffectDataAsset.generated.h"

UCLASS(BlueprintType)
class BORNTOENDURE_API UCombatStatusEffectDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly)
	FCombatStatusEffectSpec EffectSpec;

	/** 상태이상 적용 시 재생할 선택적 연출 큐입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	FPresentationCue ApplyCue;

	/** 상태이상이 유지되는 동안 대상에 부착해 재생할 선택적 지속 연출 큐입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	FPresentationCue LoopCue;

	/** 주기 피해(DoT) 틱 실행 시 재생할 선택적 단발 연출 큐입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	FPresentationCue TickCue;

	/** 상태이상 적용·지속·주기 틱에 쓰이는 모든 선택 연출 경로를 중복 없이 수집합니다. */
	void AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const
	{
		ApplyCue.AppendAssetPaths(OutPaths);
		LoopCue.AppendAssetPaths(OutPaths);
		TickCue.AppendAssetPaths(OutPaths);
	}

	/** 공격 설정에 복사할 수 있는 정의인지 검사합니다. */
	bool IsEffectSpecValid() const
	{
		return EffectSpec.IsValid();
	}
};
