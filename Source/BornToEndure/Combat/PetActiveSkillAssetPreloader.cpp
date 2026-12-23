/**
 * @file PetActiveSkillAssetPreloader.cpp
 * @brief 스킬 정의, 발사체 클래스, 적중 효과 그래프를 비동기로 준비합니다.
 */
#include "Combat/PetActiveSkillAssetPreloader.h"

#include "Async/Async.h"
#include "Data/PetActiveSkillDataAsset.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Combat/PetSkillProjectile.h"

TSharedPtr<FPetActiveSkillAssetPreloader> FPetActiveSkillAssetPreloader::Request(
	const FSoftObjectPath& SkillPath, FOnPetActiveSkillPrepared OnComplete)
{
	TSharedPtr<FPetActiveSkillAssetPreloader> Request = MakeShared<FPetActiveSkillAssetPreloader>();
	Request->SkillPath = SkillPath;
	Request->Lease = MakeShared<FPetActiveSkillAssetLease>();
	Request->Completion = MoveTemp(OnComplete);
	const TWeakPtr<FPetActiveSkillAssetPreloader> WeakRequest = Request;
	AsyncTask(ENamedThreads::GameThread, [WeakRequest, SkillPath]()
	{
		if (const TSharedPtr<FPetActiveSkillAssetPreloader> Active = WeakRequest.Pin(); Active && Active->Lease)
		{
			Active->LoadBatch({SkillPath});
		}
	});
	return Request;
}

void FPetActiveSkillAssetPreloader::LoadBatch(TArray<FSoftObjectPath> Paths, bool bOptional)
{
	// 로드 핸들을 보관한 뒤 콜백이 실행되도록 정지 상태에서 요청
	FStreamableManager& Streamable = UAssetManager::GetStreamableManager();
	const TWeakPtr<FPetActiveSkillAssetPreloader> WeakRequest = AsShared();
	TArray<FSoftObjectPath> RequiredPaths = bOptional ? TArray<FSoftObjectPath>{} : Paths;
	TSharedPtr<FStreamableHandle> Handle = Streamable.RequestAsyncLoad(
		MoveTemp(Paths), FStreamableDelegate::CreateLambda([WeakRequest, bOptional, RequiredPaths = MoveTemp(RequiredPaths)]()
		{
			if (const TSharedPtr<FPetActiveSkillAssetPreloader> Active = WeakRequest.Pin(); Active && Active->Lease && Active->Completion)
			{
				if (bOptional)
				{
					Active->Finish({});
				}
				else
				{
					for (const FSoftObjectPath& Path : RequiredPaths)
					{
						if (!IsValid(Path.ResolveObject()))
						{
							Active->Finish(FString::Printf(TEXT("스킬 필수 경로 해소 실패: %s"), *Path.ToString()));
							return;
						}
					}
					Active->OnBatchLoaded();
				}
			}
		}),
		FStreamableManager::DefaultAsyncLoadPriority, false, true);
	if (!Handle)
	{
		Finish(bOptional ? FString() : FString(TEXT("스킬 에셋 로드 요청 실패")));
		return;
	}
	Lease->LoadHandles.Add(Handle);
	Handle->StartStalledHandle();
}

void FPetActiveSkillAssetPreloader::OnBatchLoaded()
{
	if (!Lease || !Completion)
	{
		return;
	}

	const UPetActiveSkillDataAsset* Skill = Cast<UPetActiveSkillDataAsset>(SkillPath.ResolveObject());
	TArray<FString> Errors;
	if (!Skill || !Skill->ValidateDefinition(Errors))
	{
		Finish(Errors.IsEmpty() ? FString(TEXT("스킬 정의 로드 실패")) : FString::Join(Errors, TEXT(", ")));
		return;
	}

	// 이번 단계에서 확인된 스킬 참조와 효과 그래프를 수집
	TArray<FSoftObjectPath> PendingPaths;
	const auto AddPath = [this, &PendingPaths](const FSoftObjectPath& Path)
	{
		if (!Path.IsNull() && !RequestedPaths.Contains(Path))
		{
			RequestedPaths.Add(Path);
			PendingPaths.Add(Path);
		}
	};
	const FInstancedStruct& Entry = Skill->Effects[0];
	const auto* Effect = Entry.GetPtr<FPetActiveSkillEffect>();
	TArray<FSoftObjectPath> OptionalPaths{
		Effect->CastNiagara.ToSoftObjectPath(),
		Effect->CastSound.ToSoftObjectPath(),
		Effect->LaunchNiagara.ToSoftObjectPath(),
		Effect->LaunchSound.ToSoftObjectPath(),
		Effect->Niagara.ToSoftObjectPath(),
		Effect->Sound.ToSoftObjectPath(),
		Effect->HitNiagara.ToSoftObjectPath(),
		Effect->HitSound.ToSoftObjectPath()
	};

	const auto* Projectile = Entry.GetPtr<FPetSkillProjectileEffect>();
	const auto* AreaDamage = Entry.GetPtr<FPetSkillAreaDamageEffect>();
	TConstArrayView<FWeaponEffectBinding> RootBindings;
	if (Projectile)
	{
		AddPath(Projectile->ProjectileClass.ToSoftObjectPath());
		RootBindings = Projectile->OnHitEffects;
	}
	else if (AreaDamage)
	{
		RootBindings = AreaDamage->OnHitEffects;
	}

	TArray<TConstArrayView<FWeaponEffectBinding>> Lists;
	Lists.Add(RootBindings);
	TSet<const UWeaponEffectDataAsset*> Visited;
	while (!Lists.IsEmpty())
	{
		for (const FWeaponEffectBinding& Binding : Lists.Pop(EAllowShrinking::No))
		{
			AddPath(Binding.EffectDefinition.ToSoftObjectPath());
			const UWeaponEffectDataAsset* Definition = Binding.EffectDefinition.Get();
			if (!Definition || Visited.Contains(Definition))
			{
				continue;
			}
			Visited.Add(Definition);
			TArray<FSoftObjectPath> Dependencies;
			Definition->AppendRequiredAssetPaths(Dependencies);
			Definition->AppendOptionalAssetPaths(OptionalPaths);
			for (const FSoftObjectPath& Path : Dependencies)
			{
				if (Path.IsNull())
				{
					Finish(FString::Printf(TEXT("스킬 효과 필수 경로 누락: %s"), *Definition->GetPathName()));
					return;
				}
				AddPath(Path);
			}
			Lists.Add(Definition->OnHitEffects);
		}
	}
	if (!PendingPaths.IsEmpty())
	{
		if (RequestedPaths.Num() > 256)
		{
			Finish(TEXT("스킬 준비 경로 수 초과"));
			return;
		}
		LoadBatch(MoveTemp(PendingPaths));
		return;
	}

	// 필수 실행 리소스 검증 후 준비 결과 전달
	if (Projectile)
	{
		const UClass* ProjectileClass = Projectile->ProjectileClass.Get();
		if (!ProjectileClass || !ProjectileClass->IsChildOf(APetSkillProjectile::StaticClass())
			|| ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
		{
			Finish(TEXT("생성 가능한 스킬 전용 발사체 클래스를 지정해야 합니다."));
			return;
		}
	}
	if (!UWeaponEffectDataAsset::ValidateLoadedBindings(*Skill, RootBindings, {}, Errors, false))
	{
		Finish(FString::Join(Errors, TEXT(", ")));
		return;
	}
	TArray<FSoftObjectPath> OptionalBatch;
	for (const FSoftObjectPath& Path : OptionalPaths)
	{
		if (RequestedPaths.Num() + OptionalBatch.Num() >= 256)
		{
			break;
		}
		if (!Path.IsNull() && !RequestedPaths.Contains(Path))
		{
			OptionalBatch.AddUnique(Path);
		}
	}
	if (!OptionalBatch.IsEmpty())
	{
		LoadBatch(MoveTemp(OptionalBatch), true);
		return;
	}
	Finish({});
}

void FPetActiveSkillAssetPreloader::Finish(FString Error)
{
	FOnPetActiveSkillPrepared Callback = MoveTemp(Completion);
	TSharedPtr<const FPetActiveSkillAssetLease> Result = MoveTemp(Lease);
	if (Callback)
	{
		// 콜백 인수의 평가 순서와 무관하게 실패한 후보의 리소스 폐기
		if (!Error.IsEmpty())
		{
			Result.Reset();
		}
		Callback(MoveTemp(Result), MoveTemp(Error));
	}
}

void FPetActiveSkillAssetPreloader::Cancel()
{
	Completion = {};
	if (!Lease)
	{
		return;
	}
	for (const TSharedPtr<FStreamableHandle>& Handle : Lease->LoadHandles)
	{
		Handle->CancelHandle();
	}
	Lease.Reset();
}
