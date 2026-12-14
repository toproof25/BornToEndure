/**
* @file EnemyDataAsset.h
* @brief 적마다 다른 데이터를 저장하는 DataAsset 클래스 정의
*/

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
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

	UPROPERTY(EditAnywhere)
	FPrimaryAssetId HitEnemySoundId;

	UPROPERTY(EditAnywhere)
	FPrimaryAssetId HitEnemyNiagaraId;


	UPROPERTY(EditAnywhere)
	FPrimaryAssetId DeathEnemySoundId;

	UPROPERTY(EditAnywhere)
	FPrimaryAssetId DeathEnemyNiagaraId;

	/** Game 번들이 준비된 후 필수 외형과 선택한 걷기 애니메이션을 검증합니다. */
	bool ValidatePreparedPresentation(bool bRequireWalk, FString& OutError) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(FPrimaryAssetType("EnemyData"), GetFName());
	}

};
