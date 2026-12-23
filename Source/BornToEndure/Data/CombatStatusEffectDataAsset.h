/**
 * @file CombatStatusEffectDataAsset.h
 * @brief 여러 무기와 스킬이 공유하는 상태이상 설정과 표시 정보를 보관합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/CombatStatusEffectTypes.h"
#include "CombatStatusEffectDataAsset.generated.h"

class UNiagaraSystem;
class USoundBase;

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

	/** 상태이상 적용 시 재생할 선택적 연출입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> ApplyNiagara;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Presentation")
	TSoftObjectPtr<USoundBase> ApplySound;

	/** 공격 설정에 복사할 수 있는 정의인지 검사합니다. */
	bool IsEffectSpecValid() const
	{
		return EffectSpec.IsValid();
	}
};
