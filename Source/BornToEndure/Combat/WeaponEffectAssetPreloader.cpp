/**
 * @file WeaponEffectAssetPreloader.cpp
 * @brief 효과 참조를 순차 해소하고 완료된 로드 핸들을 공격 소비자에게 양도합니다.
 */
#include "Combat/WeaponEffectAssetPreloader.h"

#include "Async/Async.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Data/PetFireWeaponItemDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Item/Projectile/BaseProjectile.h"
#include "Item/Weapon/BaseWeapon.h"

namespace
{
constexpr int32 MaxPreparationPaths = 256;
}

FWeaponEffectAssetLease::~FWeaponEffectAssetLease()
{
	UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectAssetLease] [P07][M01][C1] 마지막 리소스 참조 해제 Lease=%s 참조=%p 무기=%s 배치=%d"),
		*LeaseId.ToString(), this, *WeaponPath.ToString(), LoadHandles.Num());
}

const UPetWeaponItemDataAsset* FWeaponEffectAssetLease::GetWeapon() const
{
	return Cast<UPetWeaponItemDataAsset>(WeaponPath.ResolveObject());
}

const FSoftObjectPath& FWeaponEffectAssetLease::GetWeaponPath() const
{
	return WeaponPath;
}

TSharedPtr<FWeaponEffectAssetPreloader> FWeaponEffectAssetPreloader::Request(
	const FSoftObjectPath& WeaponPath, TArray<FSoftObjectPath> AdditionalPaths, FOnWeaponAssetsPrepared OnComplete)
{
	check(IsInGameThread());
	TSharedRef<FWeaponEffectAssetPreloader> Work = MakeShared<FWeaponEffectAssetPreloader>();
	Work->LeaseId = FGuid::NewGuid();
	Work->WeaponPath = WeaponPath;
	Work->PendingPaths = MoveTemp(AdditionalPaths);
	Work->PendingPaths.Add(WeaponPath);
	Work->Completion = MoveTemp(OnComplete);
	Work->StartSeconds = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectAssetPreloader] [P07][M01][C1] 준비 요청 Lease=%s 무기=%s"),
		*Work->LeaseId.ToString(), *WeaponPath.ToString());

	const TWeakPtr<FWeaponEffectAssetPreloader> WeakWork = Work;
	AsyncTask(ENamedThreads::GameThread, [WeakWork]()
	{
		if (const TSharedPtr<FWeaponEffectAssetPreloader> Active = WeakWork.Pin())
		{
			Active->LoadNextBatch();
		}
	});
	return Work;
}

void FWeaponEffectAssetPreloader::Cancel()
{
	if (!Completion)
	{
		return;
	}
	Completion = nullptr;
	for (const TSharedPtr<FStreamableHandle>& Handle : LoadHandles)
	{
		if (Handle->IsLoadingInProgress())
		{
			Handle->CancelHandle();
		}
	}
	LoadHandles.Reset();
	UE_LOG(LogTemp, Verbose, TEXT("[FWeaponEffectAssetPreloader] [P07][M01][C1] 준비 취소 Lease=%s 무기=%s"),
		*LeaseId.ToString(), *WeaponPath.ToString());
}

void FWeaponEffectAssetPreloader::LoadNextBatch()
{
	if (!Completion)
	{
		return;
	}
	if (!DiscoveryError.IsEmpty())
	{
		ValidateAndFinish(MoveTemp(DiscoveryError));
		return;
	}

	// 이번 탐색 단계의 새 경로 수집
	TArray<FSoftObjectPath> Batch;
	for (const FSoftObjectPath& Path : PendingPaths)
	{
		if (Path.IsNull())
		{
			ValidateAndFinish(TEXT("필수 리소스 경로 누락"));
			return;
		}
		bool bAlreadyVisited = false;
		VisitedPaths.Add(Path, &bAlreadyVisited);
		if (!bAlreadyVisited)
		{
			Batch.Add(Path);
		}
		if (VisitedPaths.Num() > MaxPreparationPaths)
		{
			ValidateAndFinish(FString::Printf(TEXT("준비 경로 수 초과: %s"), *Path.ToString()));
			return;
		}
	}
	PendingPaths.Reset();
	if (Batch.IsEmpty())
	{
		ValidateAndFinish();
		return;
	}

	const TWeakPtr<FWeaponEffectAssetPreloader> WeakWork = AsShared();
	const TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
		Batch, FStreamableDelegate::CreateLambda([WeakWork, Batch]()
		{
			if (const TSharedPtr<FWeaponEffectAssetPreloader> Active = WeakWork.Pin())
			{
				Active->OnBatchLoaded(Batch);
			}
		}), FStreamableManager::DefaultAsyncLoadPriority, false, true);
	if (!Handle)
	{
		ValidateAndFinish(FString::Printf(TEXT("리소스 요청 실패: %s"), *Batch[0].ToString()));
		return;
	}
	LoadHandles.Add(Handle);
	Handle->StartStalledHandle();
}

void FWeaponEffectAssetPreloader::OnBatchLoaded(TArray<FSoftObjectPath> Batch)
{
	if (!Completion)
	{
		return;
	}

	// 실제 해소된 객체에서 다음 효과와 필수 리소스 조회
	for (const FSoftObjectPath& Path : Batch)
	{
		const UObject* Loaded = Path.ResolveObject();
		if (!IsValid(Loaded))
		{
			ValidateAndFinish(FString::Printf(TEXT("리소스 해소 실패: %s"), *Path.ToString()));
			return;
		}
		if (Path == WeaponPath)
		{
			const UPetWeaponItemDataAsset* Weapon = Cast<UPetWeaponItemDataAsset>(Loaded);
			if (!Weapon || !Weapon->WeaponClass || Weapon->WeaponClass->HasAnyClassFlags(CLASS_Abstract))
			{
				ValidateAndFinish(FString::Printf(TEXT("무기 DA 또는 클래스 무효: %s"), *Path.ToString()));
				return;
			}
			if (!Weapon->WeaponStaticMesh.IsNull())
			{
				PendingPaths.Add(Weapon->WeaponStaticMesh.ToSoftObjectPath());
			}
			AddEffectBindings(Weapon->OnHitEffects);
			AddEffectBindings(Weapon->EventEffects);
			const FWeaponPrimaryAssetIds& Ids = Weapon->WeaponPrimaryAssetIds;
			for (const FPrimaryAssetId& Id : {Ids.SpawnSoundId, Ids.SpawnNiagaraId, Ids.AttackSoundId, Ids.AttackNiagaraId})
			{
				AddPrimaryAsset(Id);
			}
			if (const UPetFireWeaponItemDataAsset* FireWeapon = Cast<UPetFireWeaponItemDataAsset>(Weapon))
			{
				const ABaseProjectile* Projectile = FireWeapon->ProjectileClass.GetDefaultObject();
				if (!Projectile || FireWeapon->ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
				{
					ValidateAndFinish(FString::Printf(TEXT("발사체 클래스 무효: %s"), *Path.ToString()));
					return;
				}
				TArray<FPrimaryAssetId> ImpactIds;
				Projectile->AppendImpactEffectAssetIds(ImpactIds);
				for (const FPrimaryAssetId& Id : ImpactIds)
				{
					AddPrimaryAsset(Id);
				}

				// 발사체 DA 선택 연출 오버라이드 경로 수집
				const FProjectilePresentationOverrides& Presentation = FireWeapon->ProjectilePresentation;
				for (const FSoftObjectPath& OptPath : {
					Presentation.MeshOverride.ToSoftObjectPath(),
					Presentation.TravelNiagaraOverride.ToSoftObjectPath(),
					Presentation.TravelSoundOverride.ToSoftObjectPath(),
					Presentation.HitNiagaraOverride.ToSoftObjectPath(),
					Presentation.HitSoundOverride.ToSoftObjectPath()})
				{
					if (!OptPath.IsNull())
					{
						OptionalPaths.AddUnique(OptPath);
					}
				}
			}
		}
		else if (const UWeaponEffectDataAsset* Effect = Cast<UWeaponEffectDataAsset>(Loaded))
		{
			AddEffectBindings(Effect->OnHitEffects);
			Effect->AppendRequiredAssetPaths(PendingPaths);
			Effect->AppendOptionalAssetPaths(OptionalPaths);
		}
		else if (const UCombatStatusEffectDataAsset* Status = Cast<UCombatStatusEffectDataAsset>(Loaded))
		{
			if (!Status->ApplyNiagara.IsNull())
			{
				OptionalPaths.AddUnique(Status->ApplyNiagara.ToSoftObjectPath());
			}
			if (!Status->ApplySound.IsNull())
			{
				OptionalPaths.AddUnique(Status->ApplySound.ToSoftObjectPath());
			}
		}
	}
	LoadNextBatch();
}

void FWeaponEffectAssetPreloader::AddEffectBindings(TConstArrayView<FWeaponEffectBinding> Bindings)
{
	for (const FWeaponEffectBinding& Binding : Bindings)
	{
		const FSoftObjectPath Path = Binding.EffectDefinition.ToSoftObjectPath();
		if (Path.IsNull())
		{
			DiscoveryError = FString::Printf(TEXT("효과 정의 경로 누락 바인딩=%s"), *Binding.BindingId.ToString());
			return;
		}
		PendingPaths.Add(Path);
	}
}

void FWeaponEffectAssetPreloader::AddPrimaryAsset(const FPrimaryAssetId& Id)
{
	if (!Id.IsValid())
	{
		return;
	}
	const FSoftObjectPath Path = UAssetManager::Get().GetPrimaryAssetPath(Id);
	if (!Path.IsNull())
	{
		OptionalPaths.AddUnique(Path);
	}
}

void FWeaponEffectAssetPreloader::ValidateAndFinish(FString Error)
{
	if (!Completion)
	{
		return;
	}
	const UPetWeaponItemDataAsset* Weapon = Cast<UPetWeaponItemDataAsset>(WeaponPath.ResolveObject());
	if (Error.IsEmpty() && (!Weapon || (!Weapon->WeaponStaticMesh.IsNull() && !Weapon->WeaponStaticMesh.Get())))
	{
		Error = FString::Printf(TEXT("무기 또는 Mesh 무효: %s"), *WeaponPath.ToString());
	}
	if (Error.IsEmpty())
	{
		TArray<FString> Errors;
		if (!UWeaponEffectDataAsset::ValidateLoadedBindings(*Weapon, Weapon->OnHitEffects, Weapon->EventEffects, Errors))
		{
			Error = FString::Join(Errors, TEXT(" / "));
		}
	}
	if (Error.IsEmpty() && !bRequestedOptional)
	{
		// 필수 준비를 통과한 다음 선택 연출만 별도로 요청
		bRequestedOptional = true;
		TArray<FSoftObjectPath> Batch;
		for (const FSoftObjectPath& Path : OptionalPaths)
		{
			if (Batch.Num() + VisitedPaths.Num() >= MaxPreparationPaths)
			{
				break;
			}
			if (!Path.IsNull() && !VisitedPaths.Contains(Path))
			{
				Batch.AddUnique(Path);
			}
		}
		if (!Batch.IsEmpty())
		{
			const TWeakPtr<FWeaponEffectAssetPreloader> WeakWork = AsShared();
			const TSharedPtr<FStreamableHandle> Handle = UAssetManager::GetStreamableManager().RequestAsyncLoad(
				MoveTemp(Batch), FStreamableDelegate::CreateLambda([WeakWork]()
				{
					if (const TSharedPtr<FWeaponEffectAssetPreloader> Active = WeakWork.Pin())
					{
						Active->ValidateAndFinish();
					}
				}), FStreamableManager::DefaultAsyncLoadPriority, false, true);
			if (Handle)
			{
				LoadHandles.Add(Handle);
				Handle->StartStalledHandle();
				return;
			}
		}
	}

	TSharedPtr<FWeaponEffectAssetLease> Lease;
	if (Error.IsEmpty())
	{
		Lease = MakeShareable(new FWeaponEffectAssetLease);
		Lease->LeaseId = LeaseId;
		Lease->WeaponPath = WeaponPath;
		Lease->LoadHandles = MoveTemp(LoadHandles);
	}
	LoadHandles.Reset();
	FOnWeaponAssetsPrepared Done = MoveTemp(Completion);
	UE_LOG(LogTemp, Display, TEXT("[FWeaponEffectAssetPreloader] [P07][M01][C1] 준비 결과 Lease=%s 참조=%p 무기=%s 리소스=%d 시간ms=%.2f 성공=%d 사유=%s"),
		*LeaseId.ToString(), Lease.Get(), *WeaponPath.ToString(), VisitedPaths.Num(), (FPlatformTime::Seconds() - StartSeconds) * 1000.0,
		Lease.IsValid(), *Error);
	Done(StaticCastSharedPtr<const FWeaponEffectAssetLease>(MoveTemp(Lease)), MoveTemp(Error));
}
