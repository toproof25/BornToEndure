// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file EffectSubsystem.h
 * @brief 월드의 사운드와 나이아가라 연출 캐시와 재생 계약입니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/AssetManager.h" 
#include "Data/PresentationCueTypes.h"
#include "EffectSubsystem.generated.h"

class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneComponent;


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
	// 월드 서브시스템 초기화 및 종료 정리
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/**
	 * 공용 프레젠테이션 큐를 월드 좌표에 1회 재생합니다.
	 * 메모리에 이미 로드된 에셋만 사용하며 AreCombatCuesEnabled가 꺼져 있으면 생략합니다.
	 */
	static void PlayCueAtLocation(
		UWorld* World,
		const FPresentationCue& Cue,
		const FVector& Location,
		const FRotator& Rotation = FRotator::ZeroRotator);

	/**
	 * 통합 큐를 우선 재생하고, 통합 큐에서 비어 있는 채널만 레거시 PrimaryAssetId로 폴백합니다.
	 * @param bRequireLegacyPreloaded true이면 레거시 ID가 메모리에 로드된 경우에만 재생합니다.
	 */
	static void PlayCueWithLegacyFallback(
		UWorld* World,
		const FPresentationCue& Cue,
		const FPrimaryAssetId& LegacySoundId,
		const FPrimaryAssetId& LegacyNiagaraId,
		const FVector& Location,
		bool bRequireLegacyPreloaded = false,
		const FRotator& Rotation = FRotator::ZeroRotator);

	/** 지정된 씬 컴포넌트에 나이아가라 이펙트를 부착 스폰합니다. */
	static UNiagaraComponent* SpawnAttachedNiagara(
		USceneComponent* AttachComp,
		UNiagaraSystem* Niagara,
		const FVector& LocationOffset = FVector::ZeroVector,
		const FRotator& Rotation = FRotator::ZeroRotator,
		float Scale = 1.0f,
		bool bAutoDestroy = false);

	/** 공용 프레젠테이션 큐의 시각 효과를 컴포넌트에 부착하고 사운드를 위치 재생합니다. */
	static UNiagaraComponent* SpawnAttachedCue(
		USceneComponent* AttachComp,
		const FPresentationCue& Cue,
		bool bAutoDestroy = false);

	/** 호출자가 수명을 직접 종료하는 지속형 위치 연출(예: 회복 장판)을 스폰합니다. */
	static UNiagaraComponent* SpawnPersistentCueAtLocation(
		UWorld* World,
		const FPresentationCue& Cue,
		const FVector& Location,
		const FRotator& Rotation = FRotator::ZeroRotator);

	/**
	 * 풀링·부착형 액터의 Niagara/Audio 컴포넌트에 큐 에셋과 오프셋·스케일·음향 보정을 적용합니다.
	 * @param bApplyEmptyAssets true이면 비어 있는 슬롯도 nullptr로 덮어쓰며, false이면 로드된 채널만 덮어씁니다.
	 */
	static void ApplyCueToComponents(
		const FPresentationCue& Cue,
		UNiagaraComponent* NiagaraComp,
		UAudioComponent* AudioComp,
		bool bApplyEmptyAssets = false);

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
