/**
 * @file EffectSubsystem.cpp
 * @brief 월드의 사운드와 나이아가라 연출 참조를 관리하고 재생합니다.
 */
#include "Subsystem/EffectSubsystem.h"

#include "Data/SoundDataAsset.h"
#include "Data/NiagaraDataAsset.h"

#include "Engine/AssetManager.h" 
#include "Kismet/GameplayStatics.h"
#include "UObject/PrimaryAssetId.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY(LogEffectSubsystem);

bool UEffectSubsystem::IsCueLoaded(const FPrimaryAssetId& Id) const
{
	const UObject* Asset = Id.IsValid() ? UAssetManager::Get().GetPrimaryAssetObject(Id) : nullptr;
	if (const USoundDataAsset* Sound = Cast<USoundDataAsset>(Asset))
	{
		return IsValid(Sound->Sound);
	}
	const UNiagaraDataAsset* Niagara = Cast<UNiagaraDataAsset>(Asset);
	return Niagara && IsValid(Niagara->Niagara);
}

void UEffectSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{

	Super::Initialize(Collection);

	// 이곳에서 필요한 이펙트 관련 초기화 작업을 수행
	UE_LOG(LogEffectSubsystem, Display, TEXT("EffectSubsystem Initialized"));
}


void UEffectSubsystem::PreloadEffectAssets(FPrimaryAssetId PrimaryAssetId)
{
	if (!PrimaryAssetId.IsValid())
	{
		UE_LOG(LogEffectSubsystem, Warning, TEXT("PreloadEffectAssets called with invalid PrimaryAssetId"));
		return;
	}

	FLoadedAsset& Asset = PreloadAsset.FindOrAdd(PrimaryAssetId);

	// TMap에 존재하면, 카운트를 증가시키고 바로 리턴
	if (Asset.Count > 0)
	{
		Asset.Count++;
		return;
	}

	// PreloadAsset에서 직접 값 가져오기 (최초에는 유효하지 않은 값)	
	TSharedPtr<FStreamableHandle>& StreamableHandle = Asset.StreamableHandle;

	// 유효하지 않으면(최초의 경우) 새로 로드 후 TMap에 저장
	UAssetManager& AssetManager = UAssetManager::Get();
	if (!StreamableHandle.IsValid())
	{
		StreamableHandle = AssetManager.LoadPrimaryAsset(PrimaryAssetId);
		// UAssetManager::LoadPrimaryAsset는 이미 로드된 에셋에 대해 작업 없음(nullptr)을 반환하므로 기존 핸들을 재조회
		if (!StreamableHandle.IsValid())
		{
			StreamableHandle = AssetManager.GetPrimaryAssetHandle(PrimaryAssetId);
		}
	}

	if (StreamableHandle.IsValid() || AssetManager.GetPrimaryAssetObject(PrimaryAssetId) != nullptr)
	{
		Asset.Count = 1;
	}
	else
	{
		PreloadAsset.Remove(PrimaryAssetId);
		UE_LOG(LogEffectSubsystem, Error, TEXT("PreloadEffectAssets Failed to load asset for %s"), *PrimaryAssetId.ToString());
	}
}

void UEffectSubsystem::UnloadEffectAssets(FPrimaryAssetId PrimaryAssetId)
{
	FLoadedAsset* Asset = PreloadAsset.Find(PrimaryAssetId);
	if (Asset)
	{
		Asset->Count--;

		if (Asset->Count <= 0)
		{
			if (Asset->StreamableHandle.IsValid())
			{
				Asset->StreamableHandle->ReleaseHandle(); // 핸들 해제
				UAssetManager::Get().UnloadPrimaryAsset(PrimaryAssetId);
			}
			PreloadAsset.Remove(PrimaryAssetId);		   // TMap에서 제거
		}
	}
}


void UEffectSubsystem::SpawnSoundAtLocation(FName SoundName, FVector SoundSpawnLocation)
{
	if (!AreCombatCuesEnabled(GetWorld()))
	{
		return;
	}

	// 설정한 ID "SoundDataAsset" + 에셋 파일명
	FPrimaryAssetType AssetType(FName(TEXT("SoundDataAsset")));
	FPrimaryAssetId AssetId(AssetType, SoundName);

	// 에셋 매니저 참조
	UAssetManager& AssetManager = UAssetManager::Get();
	// 로드된 에셋도 완료 콜백과 같은 경로로 재생
	if (IsValid(AssetManager.GetPrimaryAssetObject(AssetId)))
	{
		OnSoundLoaded(AssetId, SoundSpawnLocation);
		return;
	}

	// AssetId 비동기 로드 후 콜백
	TSharedPtr<FStreamableHandle> Handle = AssetManager.LoadPrimaryAsset(AssetId);
	if (Handle.IsValid())
	{
		Handle->BindCompleteDelegate(
			FStreamableDelegate::CreateUObject(
				this,
				&UEffectSubsystem::OnSoundLoaded,
				AssetId,
				SoundSpawnLocation
			)
		);
	}
	else
	{
		UE_LOG(LogEffectSubsystem, Error, TEXT("Sound: Failed to load asset for %s"), *AssetId.ToString());
	}




}

void UEffectSubsystem::OnSoundLoaded(FPrimaryAssetId LoadedAssetId, FVector Location)
{
	if (!AreCombatCuesEnabled(GetWorld()))
	{
		return;
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	USoundDataAsset* LoadedData = Cast<USoundDataAsset>(AssetManager.GetPrimaryAssetObject(LoadedAssetId));
	// 즉시 재생과 비동기 완료에 동일한 데이터 배율 적용
	if (IsValid(LoadedData) && IsValid(LoadedData->Sound))
	{
		UGameplayStatics::PlaySoundAtLocation(this, LoadedData->Sound, Location, LoadedData->VolumeMultiplier);
	}
	else
	{
		UE_LOG(LogEffectSubsystem, Error, TEXT("Loaded asset invalid or missing sound for %s"), *LoadedAssetId.ToString());
	}
}

void UEffectSubsystem::SpawnNiagaraAtLocation(FName NiagaraName, FVector NiagaraSpawnLocation)
{
	if (!AreCombatCuesEnabled(GetWorld()))
	{
		return;
	}

	// 설정한 ID "NiagaraDataAsset" + 에셋 파일명
	FPrimaryAssetType AssetType(FName(TEXT("NiagaraDataAsset")));
	FPrimaryAssetId AssetId(AssetType, NiagaraName);

	// 에셋 매니저 참조
	UAssetManager& AssetManager = UAssetManager::Get();
	UNiagaraDataAsset* LoadedData = Cast<UNiagaraDataAsset>(AssetManager.GetPrimaryAssetObject(AssetId));

	// 이미 메모리에 로드되어 있는지 체크 후 재생
	if (LoadedData && LoadedData->Niagara)
	{
		UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			LoadedData->Niagara,
			NiagaraSpawnLocation,
			FRotator::ZeroRotator,
			FVector(1.0f),
			true,  // bAutoDestroy
			true,  // bAutoActivate
			ENCPoolMethod::AutoRelease,
			true   // bPreCullCheck
		);
		return;
	}

	// AssetId 비동기 로드 후 콜백
	TSharedPtr<FStreamableHandle> Handle = AssetManager.LoadPrimaryAsset(AssetId);
	if (Handle.IsValid())
	{
		Handle->BindCompleteDelegate(
			FStreamableDelegate::CreateUObject(
				this,
				&UEffectSubsystem::OnNiagaraLoaded,
				AssetId,
				NiagaraSpawnLocation
			)
		);
	}
	else
	{
		UE_LOG(LogEffectSubsystem, Error, TEXT("Sound: Failed to load asset for %s"), *AssetId.ToString());
	}


}

void UEffectSubsystem::OnNiagaraLoaded(FPrimaryAssetId LoadedAssetId, FVector Location)
{
	if (!AreCombatCuesEnabled(GetWorld()))
	{
		return;
	}

	UAssetManager& AssetManager = UAssetManager::Get();
	UNiagaraDataAsset* LoadedData = Cast<UNiagaraDataAsset>(AssetManager.GetPrimaryAssetObject(LoadedAssetId));
	if (LoadedData && LoadedData->Niagara)
	{
		UNiagaraComponent* NiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			LoadedData->Niagara,
			Location,
			FRotator::ZeroRotator,
			FVector(1.0f),
			true,  // bAutoDestroy
			true,  // bAutoActivate
			ENCPoolMethod::AutoRelease,
			true   // bPreCullCheck
		);
	}
	else
	{
		UE_LOG(LogEffectSubsystem, Error, TEXT("Loaded asset invalid or missing Niagara for %s"), *LoadedAssetId.ToString());
	}
}
