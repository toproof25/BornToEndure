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

/** 적 외형 렌더링에 사용할 메시 종류입니다. */
UENUM(BlueprintType)
enum class EEnemyPresentationType : uint8
{
	/** 기존 스켈레탈 메시 및 걷기 애니메이션을 사용합니다. */
	SkeletalMesh UMETA(DisplayName = "SkeletalMesh"),

	/** 정적 메시 또는 엔진 기본 도형(Cube/Sphere/Cone 등)을 사용합니다. */
	StaticMesh UMETA(DisplayName = "StaticMesh")
};

UCLASS()
class BORNTOENDURE_API UEnemyDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:

	/** 적 외형을 스켈레탈 메시와 정적/도형 메시 중 어떤 방식으로 표시할지 선택합니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	EEnemyPresentationType PresentationType = EEnemyPresentationType::SkeletalMesh;

	// 적이 사용하는 Mesh, Hit Sound, HitNiagara 등의 데이터를 정의
	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<USkeletalMesh> EnemyMesh;

	/** PresentationType이 StaticMesh일 때 사용할 정적/도형 메시입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation", meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UStaticMesh> StaticEnemyMesh;

	UPROPERTY(EditAnywhere, meta = (AssetBundles = "Game"))
	TSoftObjectPtr<UMaterialInterface> EnemyMaterial;

	/** true이면 적용된 머티리얼에 동적 색상 파라미터(TintColor)를 덮어씁니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	bool bApplyTintColor = false;

	/** bApplyTintColor가 true일 때 적용할 머티리얼 색상입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FLinearColor TintColor = FLinearColor::White;

	/** bApplyTintColor 적용 시 사용할 머티리얼 벡터 파라미터 이름입니다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Presentation")
	FName TintColorParameterName = TEXT("Color");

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

	/** 현재 DataAsset이 정적/도형 메시 외형을 사용하는지 반환합니다. */
	bool UsesStaticMeshPresentation() const { return PresentationType == EEnemyPresentationType::StaticMesh; }

	/** Game 번들이 준비된 후 필수 외형과 선택한 걷기 애니메이션을 검증합니다. */
	bool ValidatePreparedPresentation(bool bRequireWalk, FString& OutError) const;

	/** 웨이브 준비 시 비차단 선택 프리로드에 포함할 피격·사망 연출 경로를 수집합니다. */
	void AppendOptionalCuePaths(TArray<FSoftObjectPath>& OutPaths) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(FPrimaryAssetType("EnemyData"), GetFName());
	}

};
