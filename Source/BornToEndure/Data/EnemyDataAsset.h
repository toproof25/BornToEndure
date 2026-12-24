/**
* @file EnemyDataAsset.h
* @brief 적마다 다른 데이터를 저장하는 DataAsset 클래스 정의
*/

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Data/PresentationCueTypes.h"
#include "EnemyDataAsset.generated.h"

class USkeletalMesh;
class UMaterialInterface;
class UAnimSequence;
class UNiagaraSystem;
class UStaticMesh;

UCLASS()
class BORNTOENDURE_API UEnemyDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	// 적이 사용하는 Mesh, Hit Sound, HitNiagara 등의 데이터를 정의
	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<USkeletalMesh> EnemyMesh;

	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UMaterialInterface> EnemyMaterial;

	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UAnimSequence> WalkAnimation;

	/** 걷기 애니메이션의 기준 지면 속도(cm/s). */
	UPROPERTY(EditAnywhere)
	float WalkReferenceSpeed = 300.f;

	UPROPERTY(EditAnywhere)
	FTransform MeshOffset = FTransform::Identity;

	UPROPERTY(EditAnywhere)
	float SwiftMeshScale = 1.15f;

	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UNiagaraSystem> SwiftAura;

	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UStaticMesh> BonusGoldMesh;

	/** 피격·사망 시 재생할 통합 선택 연출 큐입니다. 비어 있는 채널만 레거시 PrimaryAssetId로 폴백합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FPresentationCue HitCue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FPresentationCue DeathCue;

	/** @deprecated HitCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditAnywhere, Category = "Presentation|Legacy", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId HitEnemySoundId;

	/** @deprecated HitCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditAnywhere, Category = "Presentation|Legacy", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId HitEnemyNiagaraId;

	/** @deprecated DeathCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditAnywhere, Category = "Presentation|Legacy", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId DeathEnemySoundId;

	/** @deprecated DeathCue로 대체. 기존 .uasset 호환 폴백 전용입니다. */
	UPROPERTY(EditAnywhere, Category = "Presentation|Legacy", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId DeathEnemyNiagaraId;

	/** Game 번들이 준비된 후 필수 외형과 선택한 걷기 애니메이션을 검증합니다. */
	bool ValidatePreparedPresentation(bool bRequireWalk, FString& OutError) const;

	/** 웨이브 준비 시 비차단 선택 프리로드에 포함할 피격·사망 연출 경로를 수집합니다. */
	void AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(FPrimaryAssetType("EnemyData"), GetFName());
	}

};
