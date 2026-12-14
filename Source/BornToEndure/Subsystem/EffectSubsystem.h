// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file EffectSubsystem.h
 * @brief 월드의 사운드와 나이아가라 연출 캐시와 재생 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/AssetManager.h" 
#include "EffectSubsystem.generated.h"


DECLARE_LOG_CATEGORY_EXTERN(LogEffectSubsystem, Log, All);

USTRUCT()
struct FLoadedAsset
{
	GENERATED_BODY()

	TSharedPtr<FStreamableHandle> StreamableHandle;
	int32 Count = 0;
};

UCLASS()
class BORNTOENDURE_API UEffectSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** 수동 PIE에서만 전투 연출을 생략하고 게임플레이는 유지합니다. */
	static bool AreCombatCuesEnabled(UWorld* World)
	{
#if WITH_EDITOR && UE_BUILD_DEVELOPMENT
		const UEffectSubsystem* Effects = World ? World->GetSubsystem<UEffectSubsystem>() : nullptr;
		return !Effects || !Effects->bSuppressCombatCues;
#else
		return true;
#endif
	}

#if WITH_EDITOR && UE_BUILD_DEVELOPMENT
	bool bSuppressCombatCues = false;
#endif
	// 월드 서브시스템 초기화 시 호출 (BeginPlay와 비슷한 느낌)
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	void PreloadEffectAssets(FPrimaryAssetId PrimaryAssetId);
	/** 로드 및 타입이 확인된 선택 연출만 준비된 재생 경로에 전달합니다. */
	bool IsCueLoaded(const FPrimaryAssetId& Id) const;
	void UnloadEffectAssets(FPrimaryAssetId PrimaryAssetId);

	UFUNCTION()
	void SpawnSoundAtLocation(FName SoundName, FVector SoundSpawnLocation);

	UFUNCTION()
	void OnSoundLoaded(FPrimaryAssetId LoadedAssetId, FVector Location);



	UFUNCTION()
	void SpawnNiagaraAtLocation(FName NiagaraName, FVector NiagaraSpawnLocation);

	UFUNCTION()
	void OnNiagaraLoaded(FPrimaryAssetId LoadedAssetId, FVector Location);


private:

	TMap<FPrimaryAssetId, FLoadedAsset> PreloadAsset;


public:
	/**
	 * @brief ImGui에서 로드된 에셋 카운트를 확인하기 위한 Getter
	 * @return Load된 에셋의 PrimaryAssetId와 카운트가 담긴 TMap
	 */
	const TMap<FPrimaryAssetId, FLoadedAsset>& GetPreloadAssetCounts() const { return PreloadAsset; }

};
