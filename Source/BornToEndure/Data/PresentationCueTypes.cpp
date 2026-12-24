/**
 * @file PresentationCueTypes.cpp
 * @brief 공용 프레젠테이션 큐의 에셋 조회와 선택 프리로드 경로 수집을 구현합니다.
 */
#include "Data/PresentationCueTypes.h"

#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

UNiagaraSystem* FPresentationCue::GetLoadedNiagara() const
{
	UNiagaraSystem* Loaded = Niagara.Get();
	return IsValid(Loaded) ? Loaded : nullptr;
}

USoundBase* FPresentationCue::GetLoadedSound() const
{
	USoundBase* Loaded = Sound.Get();
	return IsValid(Loaded) ? Loaded : nullptr;
}

void FPresentationCue::AppendAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!Niagara.IsNull())
	{
		OutPaths.AddUnique(Niagara.ToSoftObjectPath());
	}
	if (!Sound.IsNull())
	{
		OutPaths.AddUnique(Sound.ToSoftObjectPath());
	}
}

FPresentationCue FPresentationCue::WithFallbackAssets(
	const TSoftObjectPtr<UNiagaraSystem>& FallbackNiagara,
	const TSoftObjectPtr<USoundBase>& FallbackSound) const
{
	FPresentationCue Resolved = *this;
	if (Resolved.Niagara.IsNull() && !FallbackNiagara.IsNull())
	{
		Resolved.Niagara = FallbackNiagara;
	}
	if (Resolved.Sound.IsNull() && !FallbackSound.IsNull())
	{
		Resolved.Sound = FallbackSound;
	}
	return Resolved;
}
