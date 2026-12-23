/**
 * @file WeaponEffectDataAsset.cpp
 * @brief 무기 효과의 허용 트리거를 제공하고 Editor에서 효과 참조 그래프를 검증합니다.
 */
#include "Data/WeaponEffectDataAsset.h"

#include "Combat/CombatCascadeBudget.h"
#include "Combat/WeaponEffectExecutor.h"
#include "Data/CombatStatusEffectDataAsset.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Subsystem/EffectSubsystem.h"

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

bool UWeaponEffectDataAsset::SupportsScope(EWeaponProcScope Scope) const
{
	return Scope <= EWeaponProcScope::PerWeaponCooldown;
}

void UWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>&) const
{
}

void UWeaponEffectDataAsset::AppendOptionalAssetPaths(TArray<FSoftObjectPath>&) const {}
void UWeaponEffectDataAsset::ValidateParameters(TArray<FString>&, bool) const {}
float UWeaponEffectDataAsset::ModifyDamage(float) const { return 0.f; }
bool UWeaponEffectDataAsset::PrepareOnHit(FWeaponEffectExecution&) const { return false; }
void UWeaponEffectDataAsset::ExecuteOnHit(FWeaponEffectExecution&) const {}

bool UWeaponDamageModifierEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::BeforeDamage;
}

void UWeaponDamageModifierEffectDataAsset::ValidateParameters(TArray<FString>& Errors, bool) const
{
	if (!FMath::IsFinite(DamageMultiplier) || DamageMultiplier <= 0.f)
	{
		Errors.Add(FString::Printf(TEXT("피해 배율은 유한한 양수여야 함: %s"), *GetPathName()));
	}
}

float UWeaponDamageModifierEffectDataAsset::ModifyDamage(float Damage) const
{
	const double Scaled = static_cast<double>(Damage) * DamageMultiplier;
	return FMath::IsFinite(Scaled) && Scaled > 0.0 && Scaled <= MAX_flt ? static_cast<float>(Scaled) : 0.f;
}

bool UStatusWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnHitConfirmed || Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

void UStatusWeaponEffectDataAsset::AppendRequiredAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	OutPaths.Add(StatusDefinition.ToSoftObjectPath());
}

void UStatusWeaponEffectDataAsset::AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (const UCombatStatusEffectDataAsset* Status = StatusDefinition.Get(); IsValid(Status))
	{
		if (!Status->ApplyNiagara.IsNull())
		{
			OutPaths.Add(Status->ApplyNiagara.ToSoftObjectPath());
		}
		if (!Status->ApplySound.IsNull())
		{
			OutPaths.Add(Status->ApplySound.ToSoftObjectPath());
		}
	}
}

void UStatusWeaponEffectDataAsset::ValidateParameters(TArray<FString>& Errors, bool bAllowEditorLoad) const
{
	const UCombatStatusEffectDataAsset* Status = StatusDefinition.Get();
#if WITH_EDITOR
	if (bAllowEditorLoad && !IsValid(Status))
	{
		Status = StatusDefinition.LoadSynchronous();
	}
#endif
	if (!IsValid(Status) || !Status->IsEffectSpecValid())
	{
		Errors.Add(FString::Printf(TEXT("상태이상 정의 누락 또는 설정 오류: %s"), *GetPathName()));
	}
}

bool UStatusWeaponEffectDataAsset::PrepareOnHit(FWeaponEffectExecution& Execution) const
{
	const UCombatStatusEffectDataAsset* Status = StatusDefinition.Get();
	return IsValid(Status) && Status->IsEffectSpecValid() && Execution.CanApplyStatus();
}

void UStatusWeaponEffectDataAsset::ExecuteOnHit(FWeaponEffectExecution& Execution) const
{
	if (const UCombatStatusEffectDataAsset* Status = StatusDefinition.Get(); IsValid(Status))
	{
		if (Execution.ApplyStatus(Status->EffectSpec))
		{
			UWorld& World = Execution.GetWorld();
			const AActor* TargetActor = Execution.GetHit().Target.Actor.Get();
			if (IsValid(TargetActor) && UEffectSubsystem::AreCombatCuesEnabled(&World))
			{
				const FVector Location = TargetActor->GetActorLocation();
				if (UNiagaraSystem* Niagara = Status->ApplyNiagara.Get())
				{
					UNiagaraFunctionLibrary::SpawnSystemAtLocation(&World, Niagara, Location);
				}
				if (USoundBase* Sound = Status->ApplySound.Get())
				{
					UGameplayStatics::PlaySoundAtLocation(&World, Sound, Location);
				}
			}
		}
	}
}

bool UExplosionWeaponEffectDataAsset::SupportsTrigger(EWeaponEffectTrigger Trigger) const
{
	return Trigger == EWeaponEffectTrigger::OnDamageApplied;
}

bool UExplosionWeaponEffectDataAsset::CanCreateHit() const
{
	return true;
}

bool UExplosionWeaponEffectDataAsset::SupportsScope(EWeaponProcScope Scope) const
{
	return Scope == EWeaponProcScope::PerAttack;
}

void UExplosionWeaponEffectDataAsset::AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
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

void UExplosionWeaponEffectDataAsset::ValidateParameters(TArray<FString>& Errors, bool) const
{
	if (!HasValidParameters())
	{
		Errors.Add(FString::Printf(TEXT("폭발 반경, 피해 배율 또는 넉백 속도 설정 오류: %s"), *GetPathName()));
	}
}

bool UExplosionWeaponEffectDataAsset::PrepareOnHit(FWeaponEffectExecution& Execution) const
{
	return HasValidParameters() && Execution.CanCreateChild(DamageMultiplier);
}

void UExplosionWeaponEffectDataAsset::ExecuteOnHit(FWeaponEffectExecution& Execution) const
{
	Execution.HitRadialTargets(RadiusCm, DamageMultiplier, bRequireClearPath, KnockbackSpeedCmPerSecond,
		ExplosionNiagara.Get(), ExplosionSound.Get());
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

bool UAreaWeaponEffectDataAsset::SupportsScope(EWeaponProcScope Scope) const
{
	return Scope == EWeaponProcScope::PerAttack;
}

void UAreaWeaponEffectDataAsset::AppendOptionalAssetPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!AreaNiagara.IsNull())
	{
		OutPaths.Add(AreaNiagara.ToSoftObjectPath());
	}
	if (!AreaSound.IsNull())
	{
		OutPaths.Add(AreaSound.ToSoftObjectPath());
	}
}

void UAreaWeaponEffectDataAsset::ValidateParameters(TArray<FString>& Errors, bool) const
{
	if (!HasValidParameters())
	{
		Errors.Add(FString::Printf(TEXT("장판 반경, 피해, 틱 또는 슬롯 설정 오류: %s"), *GetPathName()));
	}
}

bool UAreaWeaponEffectDataAsset::PrepareOnHit(FWeaponEffectExecution& Execution) const
{
	return Execution.PrepareArea(*this);
}

void UAreaWeaponEffectDataAsset::ExecuteOnHit(FWeaponEffectExecution& Execution) const
{
	Execution.ActivateArea(*this);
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
	return TickCount >= 1.0 && TickCount <= 256.0 && FMath::IsNearlyEqual(TickCount, FMath::RoundToDouble(TickCount));
}

namespace
{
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

void ValidateList(
	const UObject& Owner, TConstArrayView<FWeaponEffectBinding> Bindings, bool bEventList,
	TArray<FString>& Errors, bool bAllowEditorLoad, bool bHasCooldownOwner, TSet<FName>& SeenBindingIds,
	TArray<const UWeaponEffectDataAsset*>& Children,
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
		if (!Definition->SupportsScope(Binding.ProcScope))
		{
			Errors.Add(FString::Printf(TEXT("효과 정의가 발동 범위를 지원하지 않음: %s"), *Label));
		}
		if (!bHasCooldownOwner && Binding.ProcScope == EWeaponProcScope::PerWeaponCooldown)
		{
			Errors.Add(FString::Printf(TEXT("장착 쿨다운 소유자가 없는 바인딩: %s"), *Label));
		}
		Children.Add(Definition.Get());
	}
}

bool ValidateEffectGraph(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
	TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& Errors, bool bAllowEditorLoad, bool bHasCooldownOwner)
{
	const int32 InitialErrors = Errors.Num();
	TSet<const UWeaponEffectDataAsset*> Visiting;
	TMap<const UWeaponEffectDataAsset*, int32> DeepestVisit;
	TMap<FSoftObjectPath, TStrongObjectPtr<UWeaponEffectDataAsset>> LoadedDefinitions;
	const auto Visit = [&](auto&& Self, const UWeaponEffectDataAsset& Asset, int32 ParentDepth) -> void
	{
		if (Visiting.Contains(&Asset))
		{
			Errors.Add(FString::Printf(TEXT("효과 정의 순환 참조: %s"), *Asset.GetPathName()));
			return;
		}
		const bool bCreatesHit = Asset.CanCreateHit();
		const int32 Depth = ParentDepth + (bCreatesHit ? 1 : 0);
		if (Depth > FCombatCascadeLimits::SupportedDepth)
		{
			Errors.Add(FString::Printf(TEXT("효과 정의 파생 깊이 초과: %s"), *Asset.GetPathName()));
			return;
		}
		if (const int32* PreviousDepth = DeepestVisit.Find(&Asset); PreviousDepth && *PreviousDepth >= Depth)
		{
			return;
		}
		DeepestVisit.Add(&Asset, Depth);
		Asset.ValidateParameters(Errors, bAllowEditorLoad);
		if (!bCreatesHit && !Asset.OnHitEffects.IsEmpty())
		{
			Errors.Add(FString::Printf(TEXT("말단 효과에 하위 적중 목록이 있음: %s"), *Asset.GetPathName()));
		}
		Visiting.Add(&Asset);
		TSet<FName> BindingIds;
		TArray<const UWeaponEffectDataAsset*> Children;
		ValidateList(Asset, Asset.OnHitEffects, false, Errors, bAllowEditorLoad, bHasCooldownOwner, BindingIds, Children, LoadedDefinitions);
		for (const UWeaponEffectDataAsset* Child : Children)
		{
			// 잘못 연결된 말단도 경로 한도 안에서 순환 진단
			Self(Self, *Child, Depth + (bCreatesHit ? 0 : 1));
		}
		Visiting.Remove(&Asset);
	};

	if (const UWeaponEffectDataAsset* RootEffect = Cast<UWeaponEffectDataAsset>(&Owner))
	{
		Visit(Visit, *RootEffect, 0);
	}
	else
	{
		TSet<FName> RootBindingIds;
		TArray<const UWeaponEffectDataAsset*> Children;
		ValidateList(Owner, OnHitEffects, false, Errors, bAllowEditorLoad, bHasCooldownOwner, RootBindingIds, Children, LoadedDefinitions);
		ValidateList(Owner, EventEffects, true, Errors, bAllowEditorLoad, bHasCooldownOwner, RootBindingIds, Children, LoadedDefinitions);
		for (const UWeaponEffectDataAsset* Child : Children)
		{
			Visit(Visit, *Child, 0);
		}
	}
	return Errors.Num() == InitialErrors;
}
}

bool UWeaponEffectDataAsset::ValidateLoadedBindings(const UObject& Owner, TConstArrayView<FWeaponEffectBinding> OnHitEffects,
	TConstArrayView<FWeaponEffectBinding> EventEffects, TArray<FString>& OutErrors, bool bHasCooldownOwner)
{
	return ValidateEffectGraph(Owner, OnHitEffects, EventEffects, OutErrors, false, bHasCooldownOwner);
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
	FDataValidationContext& Context, bool bHasCooldownOwner)
{
	TArray<FString> Errors;
	const bool bValid = ValidateEffectGraph(Owner, OnHitEffects, EventEffects, Errors, true, bHasCooldownOwner);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
