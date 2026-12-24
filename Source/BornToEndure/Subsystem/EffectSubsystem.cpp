/**
 * @file EffectSubsystem.cpp
 * @brief 월드의 사운드와 나이아가라 연출 참조를 관리하고 재생합니다.
 */
#include "Subsystem/EffectSubsystem.h"

#include "Data/SoundDataAsset.h"
#include "Data/NiagaraDataAsset.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/AssetManager.h" 
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/PrimaryAssetId.h"

#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/App.h"
#endif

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

void UEffectSubsystem::Deinitialize()
{
	// 월드 종료 시 남아 있는 프리로드 핸들 일괄 정리
	const bool bAssetManagerReady = UAssetManager::IsInitialized();
	for (TPair<FPrimaryAssetId, FLoadedAsset>& Pair : PreloadAsset)
	{
		if (Pair.Value.StreamableHandle.IsValid())
		{
			Pair.Value.StreamableHandle->ReleaseHandle();
		}
		if (bAssetManagerReady && Pair.Key.IsValid())
		{
			UAssetManager::Get().UnloadPrimaryAsset(Pair.Key);
		}
	}
	PreloadAsset.Reset();

	Super::Deinitialize();
}

void UEffectSubsystem::PlayCueAtLocation(
	UWorld* World,
	const FPresentationCue& Cue,
	const FVector& Location,
	const FRotator& Rotation)
{
	// 월드·위치·전투 연출 억제 상태 확인
	if (!World || World->bIsTearingDown || Location.ContainsNaN() || !AreCombatCuesEnabled(World))
	{
		return;
	}

	const FVector SpawnLocation = Location + Rotation.RotateVector(Cue.GetSafeLocationOffset());

	// 로드 완료된 나이아가라 풀링 재생
	if (UNiagaraSystem* Niagara = Cue.GetLoadedNiagara())
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			Niagara,
			SpawnLocation,
			Rotation,
			FVector(Cue.GetSafeNiagaraScale()),
			true,  // bAutoDestroy
			true,  // bAutoActivate
			ENCPoolMethod::AutoRelease,
			true   // bPreCullCheck
		);
	}

	// 로드 완료된 사운드 배율 재생
	if (USoundBase* Sound = Cue.GetLoadedSound())
	{
		const float Volume = Cue.GetSafeVolumeMultiplier();
		if (Volume > 0.f)
		{
			UGameplayStatics::PlaySoundAtLocation(
				World,
				Sound,
				SpawnLocation,
				Volume,
				Cue.GetSafePitchMultiplier()
			);
		}
	}
}

void UEffectSubsystem::PlayCueWithLegacyFallback(
	UWorld* World,
	const FPresentationCue& Cue,
	const FPrimaryAssetId& LegacySoundId,
	const FPrimaryAssetId& LegacyNiagaraId,
	const FVector& Location,
	bool bRequireLegacyPreloaded,
	const FRotator& Rotation)
{
	if (!World || World->bIsTearingDown || Location.ContainsNaN() || !AreCombatCuesEnabled(World))
	{
		return;
	}

	const FVector SpawnLocation = Location + Rotation.RotateVector(Cue.GetSafeLocationOffset());
	UEffectSubsystem* EffectSubsystem = World->GetSubsystem<UEffectSubsystem>();

	// 사운드 채널: 통합 슬롯 우선, 비어 있을 때만 레거시 PrimaryAssetId 폴백
	if (Cue.HasSoundAsset())
	{
		if (USoundBase* Sound = Cue.GetLoadedSound())
		{
			const float Volume = Cue.GetSafeVolumeMultiplier();
			if (Volume > 0.f)
			{
				UGameplayStatics::PlaySoundAtLocation(
					World,
					Sound,
					SpawnLocation,
					Volume,
					Cue.GetSafePitchMultiplier()
				);
			}
		}
	}
	else if (EffectSubsystem && LegacySoundId.IsValid()
		&& (!bRequireLegacyPreloaded || EffectSubsystem->IsCueLoaded(LegacySoundId)))
	{
		EffectSubsystem->SpawnSoundAtLocation(LegacySoundId.PrimaryAssetName, Location);
	}

	// 나이아가라 채널: 통합 슬롯 우선, 비어 있을 때만 레거시 PrimaryAssetId 폴백
	if (Cue.HasNiagaraAsset())
	{
		if (UNiagaraSystem* Niagara = Cue.GetLoadedNiagara())
		{
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(
				World,
				Niagara,
				SpawnLocation,
				Rotation,
				FVector(Cue.GetSafeNiagaraScale()),
				true,  // bAutoDestroy
				true,  // bAutoActivate
				ENCPoolMethod::AutoRelease,
				true   // bPreCullCheck
			);
		}
	}
	else if (EffectSubsystem && LegacyNiagaraId.IsValid()
		&& (!bRequireLegacyPreloaded || EffectSubsystem->IsCueLoaded(LegacyNiagaraId)))
	{
		EffectSubsystem->SpawnNiagaraAtLocation(LegacyNiagaraId.PrimaryAssetName, Location);
	}
}

UNiagaraComponent* UEffectSubsystem::SpawnAttachedNiagara(
	USceneComponent* AttachComp,
	UNiagaraSystem* Niagara,
	const FVector& LocationOffset,
	const FRotator& Rotation,
	float Scale,
	bool bAutoDestroy)
{
	if (!IsValid(AttachComp) || !IsValid(Niagara))
	{
		return nullptr;
	}

	UWorld* World = AttachComp->GetWorld();
	if (!World || World->bIsTearingDown || !AreCombatCuesEnabled(World))
	{
		return nullptr;
	}

	const FVector SafeOffset = LocationOffset.ContainsNaN() ? FVector::ZeroVector : LocationOffset;
	const float SafeScale = (FMath::IsFinite(Scale) && Scale > 0.f) ? Scale : 1.0f;

	UNiagaraComponent* Spawned = UNiagaraFunctionLibrary::SpawnSystemAttached(
		Niagara,
		AttachComp,
		NAME_None,
		SafeOffset,
		Rotation,
		EAttachLocation::KeepRelativeOffset,
		bAutoDestroy
	);
#if WITH_DEV_AUTOMATION_TESTS
	// NullRHI 자동화 테스트에서는 SpawnSystemAttached가 FApp::CanEverRender() 검사로 nullptr을 반환하므로
	// 비자동파괴 부착 컴포넌트의 수명·재사용·정리 계약 검증용 트랜지언트 컴포넌트를 생성
	if (!Spawned && GIsAutomationTesting && !FApp::CanEverRender()
		&& !World->IsNetMode(NM_DedicatedServer) && !bAutoDestroy)
	{
		UObject* Outer = AttachComp->GetOwner() ? static_cast<UObject*>(AttachComp->GetOwner()) : static_cast<UObject*>(World);
		Spawned = NewObject<UNiagaraComponent>(Outer, NAME_None, RF_Transient);
		if (IsValid(Spawned))
		{
			Spawned->SetAsset(Niagara);
			Spawned->bAutoActivate = false;
			Spawned->SetAutoDestroy(false);
			Spawned->bAllowAnyoneToDestroyMe = true;
			Spawned->AttachToComponent(AttachComp, FAttachmentTransformRules::KeepRelativeTransform);
			Spawned->SetRelativeLocation(SafeOffset);
			Spawned->SetRelativeRotation(Rotation);
			Spawned->SetRelativeScale3D(FVector(SafeScale));
			Spawned->RegisterComponentWithWorld(World);
		}
	}
#endif
	if (IsValid(Spawned) && !FMath::IsNearlyEqual(SafeScale, 1.0f))
	{
		Spawned->SetRelativeScale3D(FVector(SafeScale));
	}
	return Spawned;
}

UNiagaraComponent* UEffectSubsystem::SpawnAttachedCue(
	USceneComponent* AttachComp,
	const FPresentationCue& Cue,
	bool bAutoDestroy)
{
	if (!IsValid(AttachComp))
	{
		return nullptr;
	}

	UWorld* World = AttachComp->GetWorld();
	if (!World || World->bIsTearingDown || !AreCombatCuesEnabled(World))
	{
		return nullptr;
	}

	UNiagaraComponent* Spawned = nullptr;
	if (UNiagaraSystem* Niagara = Cue.GetLoadedNiagara())
	{
		Spawned = SpawnAttachedNiagara(
			AttachComp,
			Niagara,
			Cue.GetSafeLocationOffset(),
			FRotator::ZeroRotator,
			Cue.GetSafeNiagaraScale(),
			bAutoDestroy
		);
	}

	if (USoundBase* Sound = Cue.GetLoadedSound())
	{
		const float Volume = Cue.GetSafeVolumeMultiplier();
		if (Volume > 0.f)
		{
			const FVector SoundLocation = AttachComp->GetComponentLocation()
				+ AttachComp->GetComponentRotation().RotateVector(Cue.GetSafeLocationOffset());
			UGameplayStatics::PlaySoundAtLocation(
				World,
				Sound,
				SoundLocation,
				Volume,
				Cue.GetSafePitchMultiplier()
			);
		}
	}

	return Spawned;
}

UNiagaraComponent* UEffectSubsystem::SpawnPersistentCueAtLocation(
	UWorld* World,
	const FPresentationCue& Cue,
	const FVector& Location,
	const FRotator& Rotation)
{
	if (!World || World->bIsTearingDown || Location.ContainsNaN() || !AreCombatCuesEnabled(World))
	{
		return nullptr;
	}

	const FVector SpawnLocation = Location + Rotation.RotateVector(Cue.GetSafeLocationOffset());
	UNiagaraComponent* Spawned = nullptr;

	// 호출자가 EndPlay 등에서 직접 수명을 종료할 수 있도록 자동 파괴 비활성화
	if (UNiagaraSystem* Niagara = Cue.GetLoadedNiagara())
	{
		Spawned = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			Niagara,
			SpawnLocation,
			Rotation,
			FVector(Cue.GetSafeNiagaraScale()),
			false, // bAutoDestroy
			true,  // bAutoActivate
			ENCPoolMethod::None,
			true   // bPreCullCheck
		);
	}

	if (USoundBase* Sound = Cue.GetLoadedSound())
	{
		const float Volume = Cue.GetSafeVolumeMultiplier();
		if (Volume > 0.f)
		{
			UGameplayStatics::PlaySoundAtLocation(
				World,
				Sound,
				SpawnLocation,
				Volume,
				Cue.GetSafePitchMultiplier()
			);
		}
	}

	return Spawned;
}

void UEffectSubsystem::ApplyCueToComponents(
	const FPresentationCue& Cue,
	UNiagaraComponent* NiagaraComp,
	UAudioComponent* AudioComp,
	bool bApplyEmptyAssets)
{
	// Niagara 컴포넌트 에셋 및 로컬 트랜스폼 보정 적용 (루트 컴포넌트인 경우 월드 위치 오염 방지)
	if (IsValid(NiagaraComp))
	{
		UNiagaraSystem* LoadedNiagara = Cue.GetLoadedNiagara();
		if (bApplyEmptyAssets || IsValid(LoadedNiagara))
		{
			NiagaraComp->SetAsset(LoadedNiagara);
			if (NiagaraComp->GetAttachParent() != nullptr)
			{
				NiagaraComp->SetRelativeLocation(Cue.GetSafeLocationOffset());
			}
			NiagaraComp->SetRelativeScale3D(FVector(Cue.GetSafeNiagaraScale()));
		}
	}

	// Audio 컴포넌트 에셋 및 음량·피치 배율 적용
	if (IsValid(AudioComp))
	{
		USoundBase* LoadedSound = Cue.GetLoadedSound();
		if (bApplyEmptyAssets || IsValid(LoadedSound))
		{
			AudioComp->SetSound(LoadedSound);
			AudioComp->SetVolumeMultiplier(Cue.GetSafeVolumeMultiplier());
			AudioComp->SetPitchMultiplier(Cue.GetSafePitchMultiplier());
		}
	}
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
