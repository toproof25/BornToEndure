/**
 * @file PetActiveSkillAssetPreloader.h
 * @brief 액티브 스킬과 파생 공격에서 참조하는 에셋의 비동기 준비와 수명을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/SoftObjectPath.h"

class UPetActiveSkillDataAsset;
struct FStreamableHandle;

class FPetActiveSkillAssetLease
{
private:
	friend class FPetActiveSkillAssetPreloader;

	TArray<TSharedPtr<FStreamableHandle>> LoadHandles;
};

using FOnPetActiveSkillPrepared =
	TFunction<void(TSharedPtr<const FPetActiveSkillAssetLease>, FString)>;

class FPetActiveSkillAssetPreloader : public TSharedFromThis<FPetActiveSkillAssetPreloader>
{
public:
	/** 게임 스레드에서 요청하고 완료 전에 취소할 수 있습니다. */
	static TSharedPtr<FPetActiveSkillAssetPreloader> Request(
		const FSoftObjectPath& SkillPath, FOnPetActiveSkillPrepared OnComplete);
	void Cancel();

private:
	void LoadBatch(TArray<FSoftObjectPath> Paths, bool bOptional = false);
	void OnBatchLoaded();
	void Finish(FString Error);

	FSoftObjectPath SkillPath;
	TSet<FSoftObjectPath> RequestedPaths;
	TSharedPtr<FPetActiveSkillAssetLease> Lease;
	FOnPetActiveSkillPrepared Completion;
};
