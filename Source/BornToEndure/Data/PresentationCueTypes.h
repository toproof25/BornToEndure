/**
 * @file PresentationCueTypes.h
 * @brief Niagara와 사운드 연출을 단일 슬롯으로 묶는 공용 프레젠테이션 큐 구조체를 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"
#include "UObject/SoftObjectPtr.h"
#include "PresentationCueTypes.generated.h"

class UNiagaraSystem;
class USoundBase;

/**
 * 펫, 적, 무기, 발사체, 무기 효과, 액티브 스킬, 상태이상에서 공용으로 사용하는 선택적 연출 슬롯입니다.
 * 비어 있는 슬롯은 준비 검증을 막지 않으며 재생 시 안전하게 생략됩니다.
 */
USTRUCT(BlueprintType)
struct BORNTOENDURE_API FPresentationCue
{
	GENERATED_BODY()

	/** 선택적 나이아가라 시각 효과입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation")
	TSoftObjectPtr<UNiagaraSystem> Niagara;

	/** 선택적 사운드 효과입니다. 비어 있으면 생략합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation")
	TSoftObjectPtr<USoundBase> Sound;

	/** 기준 위치 또는 부착 컴포넌트에 더할 로컬 오프셋(cm)입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Transform")
	FVector LocationOffset = FVector::ZeroVector;

	/** 나이아가라 스폰 또는 컴포넌트에 적용할 균일 스케일 배율입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Transform", meta = (ClampMin = "0.01"))
	float NiagaraScale = 1.0f;

	/** 사운드 재생 시 적용할 음량 배율입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float VolumeMultiplier = 1.0f;

	/** 사운드 재생 시 적용할 피치 배율입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Presentation|Audio", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float PitchMultiplier = 1.0f;

	/** 시각·음향 중 하나라도 에셋 경로가 지정되어 있으면 true입니다. */
	bool HasAnyAsset() const
	{
		return !Niagara.IsNull() || !Sound.IsNull();
	}

	bool HasNiagaraAsset() const
	{
		return !Niagara.IsNull();
	}

	bool HasSoundAsset() const
	{
		return !Sound.IsNull();
	}

	/** 이미 메모리에 로드된 Niagara 에셋만 반환합니다. 동기 로드를 수행하지 않습니다. */
	UNiagaraSystem* GetLoadedNiagara() const;

	/** 이미 메모리에 로드된 Sound 에셋만 반환합니다. 동기 로드를 수행하지 않습니다. */
	USoundBase* GetLoadedSound() const;

	/** 로드 완료된 시각·음향 에셋이 하나라도 있으면 true입니다. */
	bool HasLoadedAssets() const
	{
		return GetLoadedNiagara() != nullptr || GetLoadedSound() != nullptr;
	}

	/** 비어 있지 않은 선택 연출 경로를 중복 없이 수집합니다. */
	void AppendAssetPaths(TArray<FSoftObjectPath>& OutPaths) const;

	/** 비어 있는 채널만 지정된 폴백 에셋으로 채운 병합 사본을 반환합니다. */
	FPresentationCue WithFallbackAssets(
		const TSoftObjectPtr<UNiagaraSystem>& FallbackNiagara,
		const TSoftObjectPtr<USoundBase>& FallbackSound) const;

	FVector GetSafeLocationOffset() const
	{
		return LocationOffset.ContainsNaN() ? FVector::ZeroVector : LocationOffset;
	}

	float GetSafeNiagaraScale() const
	{
		return (FMath::IsFinite(NiagaraScale) && NiagaraScale > 0.f) ? NiagaraScale : 1.0f;
	}

	float GetSafeVolumeMultiplier() const
	{
		return (FMath::IsFinite(VolumeMultiplier) && VolumeMultiplier >= 0.f) ? VolumeMultiplier : 1.0f;
	}

	float GetSafePitchMultiplier() const
	{
		return (FMath::IsFinite(PitchMultiplier) && PitchMultiplier > 0.f) ? PitchMultiplier : 1.0f;
	}

	void Reset()
	{
		Niagara.Reset();
		Sound.Reset();
		LocationOffset = FVector::ZeroVector;
		NiagaraScale = 1.0f;
		VolumeMultiplier = 1.0f;
		PitchMultiplier = 1.0f;
	}
};
