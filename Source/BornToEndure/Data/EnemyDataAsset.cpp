// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file EnemyDataAsset.cpp
 * @brief 준비된 적 메시, 외형 보정과 걷기 애니메이션을 검증합니다.
 */
#include "Data/EnemyDataAsset.h"

#include "Animation/AnimSequence.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "NiagaraSystem.h"

bool UEnemyDataAsset::ValidatePreparedPresentation(bool bRequireWalk, FString& OutError) const
{
	OutError.Reset();
	const USkeletalMesh* Mesh = EnemyMesh.Get();
	if (!Mesh || !Mesh->GetSkeleton() || Mesh->GetImportedBounds().BoxExtent.GetMin() <= 0.0
		|| (!EnemyMaterial.IsNull() && (!EnemyMaterial.IsValid() || Mesh->GetMaterials().IsEmpty()))
		|| MeshOffset.ContainsNaN() || !MeshOffset.IsRotationNormalized() || MeshOffset.GetScale3D().GetMin() <= 0.0
		|| !FMath::IsFinite(SwiftMeshScale) || SwiftMeshScale <= 0.f
		|| (!SwiftAura.IsNull() && !SwiftAura.IsValid())
		|| (!BonusGoldMesh.IsNull() && !BonusGoldMesh.IsValid()))
	{
		OutError = TEXT("적 메시 또는 Game 번들의 외형 설정 오류");
		return false;
	}

	// 레거시 외형에는 걷기 에셋이 없을 수 있음
	const UAnimSequence* Walk = WalkAnimation.Get();
	if ((bRequireWalk || !WalkAnimation.IsNull())
		&& (!Walk || Walk->GetSkeleton() != Mesh->GetSkeleton()
			|| !FMath::IsFinite(WalkReferenceSpeed) || WalkReferenceSpeed <= 0.f))
	{
		OutError = TEXT("적 걷기 애니메이션, 스켈레톤 또는 기준 속도 오류");
		return false;
	}
	return true;
}

void UEnemyDataAsset::AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const
{
	// 통합 피격·사망 큐 경로 수집
	HitCue.AppendAssetPaths(OutPaths);
	DeathCue.AppendAssetPaths(OutPaths);

	// 레거시 PrimaryAssetId 폴백 경로 수집
	if (!UAssetManager::IsInitialized())
	{
		return;
	}
	const UAssetManager& Assets = UAssetManager::Get();
	for (const FPrimaryAssetId& LegacyId : {HitEnemySoundId, HitEnemyNiagaraId, DeathEnemySoundId, DeathEnemyNiagaraId})
	{
		if (LegacyId.IsValid())
		{
			const FSoftObjectPath Path = Assets.GetPrimaryAssetPath(LegacyId);
			if (!Path.IsNull())
			{
				OutPaths.AddUnique(Path);
			}
		}
	}
}
