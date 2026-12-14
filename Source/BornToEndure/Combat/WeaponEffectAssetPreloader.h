/**
 * @file WeaponEffectAssetPreloader.h
 * @brief 장착에 필요한 무기 리소스를 비동기로 준비하고 소비자 수명 동안 보유합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "UObject/PrimaryAssetId.h"
#include "UObject/SoftObjectPath.h"

class UPetWeaponItemDataAsset;
struct FStreamableHandle;
struct FWeaponEffectBinding;

class BORNTOENDURE_API FWeaponEffectAssetLease
{
public:
	~FWeaponEffectAssetLease();
	const UPetWeaponItemDataAsset* GetWeapon() const;
	const FSoftObjectPath& GetWeaponPath() const;

private:
	friend class FWeaponEffectAssetPreloader;

	FGuid LeaseId;
	FSoftObjectPath WeaponPath;
	TArray<TSharedPtr<FStreamableHandle>> LoadHandles;
};

using FOnWeaponAssetsPrepared = TFunction<void(TSharedPtr<const FWeaponEffectAssetLease>, FString)>;

class BORNTOENDURE_API FWeaponEffectAssetPreloader : public TSharedFromThis<FWeaponEffectAssetPreloader>
{
public:
	/** 게임 스레드 전용. 요청 반환 뒤에 완료되며, 취소한 작업은 완료를 통지하지 않습니다. */
	static TSharedPtr<FWeaponEffectAssetPreloader> Request(const FSoftObjectPath& WeaponPath,
		TArray<FSoftObjectPath> AdditionalPaths, FOnWeaponAssetsPrepared OnComplete);
	void Cancel();

private:
	void LoadNextBatch();
	void OnBatchLoaded(TArray<FSoftObjectPath> Batch);
	void ValidateAndFinish(FString Error = {});
	void AddEffectBindings(TConstArrayView<FWeaponEffectBinding> Bindings);
	void AddPrimaryAsset(const FPrimaryAssetId& Id);

	FGuid LeaseId;
	FSoftObjectPath WeaponPath;
	TArray<FSoftObjectPath> PendingPaths;
	TArray<FSoftObjectPath> OptionalPaths;
	TSet<FSoftObjectPath> VisitedPaths;
	TArray<TSharedPtr<FStreamableHandle>> LoadHandles;
	FOnWeaponAssetsPrepared Completion;
	FString DiscoveryError;
	bool bRequestedOptional = false;
	double StartSeconds = 0.0;
};
