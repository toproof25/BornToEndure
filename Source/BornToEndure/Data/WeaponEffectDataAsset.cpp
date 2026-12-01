/**
 * @file WeaponEffectDataAsset.cpp
 * @brief 무기 효과의 허용 트리거를 제공하고 Editor에서 효과 참조 그래프를 검증합니다.
 */
#include "Data/WeaponEffectDataAsset.h"

#include "Data/CombatStatusEffectDataAsset.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif
#include "UObject/StrongObjectPtr.h"

bool UWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger) const
{
	return false;
}

bool UWeaponEffectDataAsset::CanCreateHit() const
{
	return false;
}

void UWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>&) const
{
}

bool UWeaponDamageModifierEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::BeforeDamage;
}

bool UStatusWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnHitConfirmed || Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

void UStatusWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	OutPaths.Add(StatusDefinition.ToSoftObjectPath());
}

bool UExplosionWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

bool UExplosionWeaponEffectDataAsset::CanCreateHit() const
{
	return true;
}

void UExplosionWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!ExplosionNiagara.IsNull())
	{
		OutPaths.Add(ExplosionNiagara.ToSoftObjectPath());
	}
	if (!ExplosionSound.IsNull())
	{
		OutPaths.Add(ExplosionSound.ToSoftObjectPath());
	}
}

bool UExplosionWeaponEffectDataAsset::HasValidParameters() const
{
	return FMath::IsFinite(RadiusCm) && RadiusCm > 0.f
		&& FMath::IsFinite(DamageMultiplier) && DamageMultiplier > 0.f
		&& FMath::IsFinite(KnockbackSpeedCmPerSecond) && KnockbackSpeedCmPerSecond >= 0.f;
}

bool UAreaWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

bool UAreaWeaponEffectDataAsset::CanCreateHit() const
{
	return true;
}

void UAreaWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!AreaNiagara.IsNull())
	{
		OutPaths.Add(AreaNiagara.ToSoftObjectPath());
	}
}

bool UAreaWeaponEffectDataAsset::HasValidParameters() const
{
	if (!FMath::IsFinite(RadiusCm) || RadiusCm <= 0.f || !FMath::IsFinite(DamageMultiplier) || DamageMultiplier <= 0.f
		|| !FMath::IsFinite(DurationSeconds) || DurationSeconds <= 0.f
		|| !FMath::IsFinite(TickIntervalSeconds) || TickIntervalSeconds <= 0.f || MaxActivePerSourceAndEffect <= 0)
	{
		return false;
	}

	const double TickCount = static_cast<double>(DurationSeconds) / TickIntervalSeconds;
	return TickCount >= 1.0 && TickCount <= MAX_int32 && FMath::IsNearlyEqual(TickCount, FMath::RoundToDouble(TickCount));
}

namespace
{
struct FEffectGraphVisit
{
	const UWeaponEffectDataAsset* Asset = nullptr;
	bool bLeave = false;
};

bool IsTriggerInList(EWeaponEffectTrigger Trigger, bool bEventList)
{
	switch (Trigger)
	{
	case EWeaponEffectTrigger::OnHitConfirmed:
	case EWeaponEffectTrigger::OnDamageApplied:
	case EWeaponEffectTrigger::OnKill:
		return !bEventList;
	case EWeaponEffectTrigger::OnEquip:
	case EWeaponEffectTrigger::OnUnequip:
	case EWeaponEffectTrigger::OnAttackCommitted:
	case EWeaponEffectTrigger::BeforeDamage:
	case EWeaponEffectTrigger::OnSynergyChanged:
		return bEventList;
	default:
		return false;
	}
}

void ValidateDefinition(const UWeaponEffectDataAsset& Asset, TArray<FString>& Errors, bool bAllowEditorLoad)
{
	if (!Asset.CanCreateHit() && !Asset.OnHitEffects.IsEmpty())
	{
		Errors.Add(FString::Printf(TEXT("말단 효과에 하위 적중 목록이 있음: %s"), *Asset.GetPathName()));
	}

	if (const UWeaponDamageModifierEffectDataAsset* Modifier = Cast<UWeaponDamageModifierEffectDataAsset>(&Asset))
	{
		if (!FMath::IsFinite(Modifier->DamageMultiplier) || Modifier->DamageMultiplier <= 0.f)
		{
			Errors.Add(FString::Printf(TEXT("피해 배율은 유한한 양수여야 함: %s"), *Asset.GetPathName()));
		}
	}
	else if (const UExplosionWeaponEffectDataAsset* Explosion = Cast<UExplosionWeaponEffectDataAsset>(&Asset))
	{
		if (!Explosion->HasValidParameters())
		{
			Errors.Add(FString::Printf(TEXT("폭발 반경, 피해 배율 또는 넉백 속도 설정 오류: %s"), *Asset.GetPathName()));
		}
	}
	else if (const UAreaWeaponEffectDataAsset* Area = Cast<UAreaWeaponEffectDataAsset>(&Asset))
	{
		if (!Area->HasValidParameters())
		{
			Errors.Add(FString::Printf(TEXT("장판 반경, 피해, 틱 또는 슬롯 설정 오류: %s"), *Asset.GetPathName()));
		}
	}
	else if (const UStatusWeaponEffectDataAsset* StatusEffect = Cast<UStatusWeaponEffectDataAsset>(&Asset))
	{
		const UCombatStatusEffectDataAsset* Status = StatusEffect->StatusDefinition.Get();
#if WITH_EDITOR
		if (bAllowEditorLoad && !IsValid(Status))
		{
			Status = StatusEffect->StatusDefinition.LoadSynchronous();
		}
#endif
		if (!IsValid(Status) || !Status->IsEffectSpecValid())
		{
			Errors.Add(FString::Printf(TEXT("상태이상 정의 누락 또는 설정 오류: %s"), *Asset.GetPathName()));
		}
	}
}

void ValidateList(
	const UObject& Owner, TConstArrayView<FWeaponEffectBinding> Bindings, bool bEventList,
	TArray<FString>& Errors, bool bAllowEditorLoad, TSet<FName>& SeenBindingIds, TArray<FEffectGraphVisit>& Stack,
	TMap<FSoftObjectPath, TStrongObjectPtr<UWeaponEffectDataAsset>>& LoadedDefinitions)
{
	for (const FWeaponEffectBinding& Binding : Bindings)
	{
		const FString Label = FString::Printf(TEXT("%s [%s]"), *Owner.GetPathName(), *Binding.BindingId.ToString());

		// 소유자 내 ID와 발동 조건 검증
		if (Binding.BindingId.IsNone() || SeenBindingIds.Contains(Binding.BindingId))
		{
			Errors.Add(FString::Printf(TEXT("바인딩 ID 누락 또는 중복: %s"), *Label));
		}
		SeenBindingIds.Add(Binding.BindingId);
		if (Binding.EffectId.IsNone() || !FMath::IsFinite(Binding.Chance) || Binding.Chance < 0.f || Binding.Chance > 1.f
			|| !FMath::IsFinite(Binding.CooldownSeconds) || Binding.CooldownSeconds < 0.f
			|| Binding.ProcScope > EWeaponProcScope::PerWeaponCooldown)
		{
			Errors.Add(FString::Printf(TEXT("효과 ID 또는 확률 설정 오류: %s"), *Label));
		}
		if (!IsTriggerInList(Binding.Trigger, bEventList))
		{
			Errors.Add(FString::Printf(TEXT("효과 배열과 트리거 불일치: %s"), *Label));
		}

		// Editor 검증 중 참조 로드 및 하위 탐색 예약
		const FSoftObjectPath Path = Binding.EffectDefinition.ToSoftObjectPath();
		TStrongObjectPtr<UWeaponEffectDataAsset>& Definition = LoadedDefinitions.FindOrAdd(Path);
		if (!Definition.IsValid() && !Path.IsNull())
		{
			Definition.Reset(Binding.EffectDefinition.Get());
#if WITH_EDITOR
			if (bAllowEditorLoad && !Definition.IsValid())
			{
				Definition.Reset(Binding.EffectDefinition.LoadSynchronous());
			}
#endif
		}
		if (!Definition.IsValid())
		{
			Errors.Add(FString::Printf(TEXT("효과 정의 참조 누락 또는 타입 오류: %s (%s)"), *Label, *Path.ToString()));
			continue;
		}
		if (!Definition->SupportsTrigger(Binding.Trigger))
		{
			Errors.Add(FString::Printf(TEXT("효과 정의가 트리거를 지원하지 않음: %s"), *Label));
		}
		if (Definition->IsA<UExplosionWeaponEffectDataAsset>() && Binding.ProcScope != EWeaponProcScope::PerAttack)
		{
			Errors.Add(FString::Printf(TEXT("폭발 바인딩은 PerAttack이어야 함: %s"), *Label));
		}
		if (Definition->IsA<UAreaWeaponEffectDataAsset>() && Binding.ProcScope != EWeaponProcScope::PerAttack)
		{
			Errors.Add(FString::Printf(TEXT("장판 바인딩은 PerAttack이어야 함: %s"), *Label));
		}
		Stack.Add({ Definition.Get(), false });
	}
}

bool ValidateEffectGraph(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
	TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& Errors, bool bAllowEditorLoad)
{
	const int32 InitialErrors = Errors.Num();
	TSet<const UWeaponEffectDataAsset*> Visiting;
	TSet<const UWeaponEffectDataAsset*> Visited;
	TArray<FEffectGraphVisit> Stack;
	TMap<FSoftObjectPath, TStrongObjectPtr<UWeaponEffectDataAsset>> LoadedDefinitions;
	if (const UWeaponEffectDataAsset* RootEffect = Cast<UWeaponEffectDataAsset>(&Owner))
	{
		Visiting.Add(RootEffect);
		Stack.Add({ RootEffect, true });
		ValidateDefinition(*RootEffect, Errors, bAllowEditorLoad);
	}

	TSet<FName> RootBindingIds;
	ValidateList(Owner, OnHitEffects, false, Errors, bAllowEditorLoad, RootBindingIds, Stack, LoadedDefinitions);
	ValidateList(Owner, EventEffects, true, Errors, bAllowEditorLoad, RootBindingIds, Stack, LoadedDefinitions);

	// 현재 경로의 재방문과 이미 검증한 공유 참조 구분
	while (!Stack.IsEmpty())
	{
		const FEffectGraphVisit Visit = Stack.Pop(EAllowShrinking::No);
		if (Visit.bLeave)
		{
			Visiting.Remove(Visit.Asset);
			Visited.Add(Visit.Asset);
			continue;
		}
		if (Visiting.Contains(Visit.Asset))
		{
			Errors.Add(FString::Printf(TEXT("효과 정의 순환 참조: %s"), *Visit.Asset->GetPathName()));
			continue;
		}
		if (Visited.Contains(Visit.Asset))
		{
			continue;
		}

		Visiting.Add(Visit.Asset);
		Stack.Add({ Visit.Asset, true });
		ValidateDefinition(*Visit.Asset, Errors, bAllowEditorLoad);
		TSet<FName> NestedBindingIds;
		ValidateList(*Visit.Asset, Visit.Asset->OnHitEffects, false, Errors, bAllowEditorLoad, NestedBindingIds, Stack, LoadedDefinitions);
	}
	return Errors.Num() == InitialErrors;
}
}

bool UWeaponEffectDataAsset::ValidateLoadedBindings(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
	TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& OutErrors)
{
	return ValidateEffectGraph(Owner, OnHitEffects, EventEffects, OutErrors, false);
}

#if WITH_EDITOR
EDataValidationResult UWeaponEffectDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Parent = Super::IsDataValid(Context);
	const EDataValidationResult Effects = ValidateBindings(*this, OnHitEffects, {}, Context);
	return CombineDataValidationResults(Parent, Effects);
}

EDataValidationResult UWeaponEffectDataAsset::ValidateBindings(const UObject& Owner,
	TConstArrayView<FWeaponEffectBinding> OnHitEffects, TConstArrayView<FWeaponEffectBinding> EventEffects,
	FDataValidationContext& Context)
{
	TArray<FString> Errors;
	const bool bValid = ValidateEffectGraph(Owner, OnHitEffects, EventEffects, Errors, true);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
