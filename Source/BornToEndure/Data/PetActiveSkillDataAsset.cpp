/**
 * @file PetActiveSkillDataAsset.cpp
 * @brief 펫 액티브 스킬의 시전 규칙과 효과 설정을 검증합니다.
 */
#include "Data/PetActiveSkillDataAsset.h"

#include "Algo/AllOf.h"
#include "Component/PetStatComponent.h"
#include "Data/WeaponEffectDataAsset.h"
#include "Combat/PetSkillProjectile.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

namespace
{
bool IsPositive(float Value)
{
	return FMath::IsFinite(Value) && Value > 0.f;
}

bool IsNonNegative(float Value)
{
	return FMath::IsFinite(Value) && Value >= 0.f;
}
}

bool UPetActiveSkillDataAsset::ValidateDefinition(TArray<FString>& OutErrors) const
{
	const int32 InitialErrorCount = OutErrors.Num();

	// 식별자와 시전 조건 검증
	if (SkillId.IsNone() || !IsNonNegative(CastSeconds) || !IsPositive(CooldownSeconds)
		|| !IsNonNegative(CastRangeCm) || (Target == EPetActiveSkillTarget::Enemy && CastRangeCm <= 0.f))
	{
		OutErrors.Add(TEXT("스킬 식별자, 사거리 또는 시전 시간이 유효하지 않습니다."));
	}
	if (Effects.Num() != 1)
	{
		OutErrors.Add(TEXT("지원하는 주 효과를 하나 지정해야 합니다."));
		return false;
	}

	// 효과별 대상과 입력 범위 검증
	const FInstancedStruct& Effect = Effects[0];
	bool bValidEffect = false;
	if (const auto* Projectile = Effect.GetPtr<FPetSkillProjectileEffect>())
	{
		bValidEffect = Target == EPetActiveSkillTarget::Enemy && !Projectile->ProjectileClass.IsNull()
			&& IsPositive(Projectile->Damage) && Projectile->ProjectileData.ProjectileCount == 1
			&& IsPositive(Projectile->ProjectileData.ProjectileSpeed) && IsPositive(Projectile->ProjectileData.ProjectileSize);
	}
	else if (const auto* Healing = Effect.GetPtr<FPetSkillHealingAreaEffect>())
	{
		bValidEffect = Target == EPetActiveSkillTarget::Self && IsPositive(Healing->RadiusCm)
			&& IsPositive(Healing->HealPerTick) && IsPositive(Healing->TickIntervalSeconds)
			&& IsPositive(Healing->DurationSeconds) && Healing->DurationSeconds >= Healing->TickIntervalSeconds;
	}
	else if (const auto* AreaDamage = Effect.GetPtr<FPetSkillAreaDamageEffect>())
	{
		bValidEffect = Target == EPetActiveSkillTarget::Self && IsPositive(AreaDamage->RadiusCm)
			&& IsPositive(AreaDamage->Damage);
	}
	else if (const auto* Modifier = Effect.GetPtr<FPetSkillSelfStatEffect>())
	{
		bValidEffect = Target == EPetActiveSkillTarget::Self && IsPositive(Modifier->DurationSeconds)
			&& !Modifier->Modifiers.IsEmpty()
			&& Algo::AllOf(Modifier->Modifiers, &UPetStatComponent::IsValidStatModifier);
	}
	else if (const auto* Guaranteed = Effect.GetPtr<FPetSkillGuaranteedHitEffects>())
	{
		bValidEffect = Target == EPetActiveSkillTarget::Self && IsPositive(Guaranteed->DurationSeconds);
	}
	if (!bValidEffect)
	{
		OutErrors.Add(TEXT("스킬 효과의 대상 또는 입력값이 유효하지 않습니다."));
	}

	return OutErrors.Num() == InitialErrorCount;
}

#if WITH_EDITOR
EDataValidationResult UPetActiveSkillDataAsset::IsDataValid(FDataValidationContext& Context) const
{
	TArray<FString> Errors;
	ValidateDefinition(Errors);
	for (const FString& Error : Errors)
	{
		Context.AddError(FText::FromString(Error));
	}
	if (!Errors.IsEmpty())
	{
		return EDataValidationResult::Invalid;
	}

	// 적중 효과 그래프 검증
	const FInstancedStruct& Effect = Effects[0];
	if (const auto* Projectile = Effect.GetPtr<FPetSkillProjectileEffect>())
	{
		const UClass* ProjectileClass = Projectile->ProjectileClass.LoadSynchronous();
		if (!ProjectileClass || !ProjectileClass->IsChildOf(APetSkillProjectile::StaticClass())
			|| ProjectileClass->HasAnyClassFlags(CLASS_Abstract))
		{
			Context.AddError(FText::FromString(TEXT("생성 가능한 스킬 전용 발사체 클래스를 지정해야 합니다.")));
			return EDataValidationResult::Invalid;
		}
		return UWeaponEffectDataAsset::ValidateBindings(*this, Projectile->OnHitEffects, {}, Context, false);
	}
	if (const auto* AreaDamage = Effect.GetPtr<FPetSkillAreaDamageEffect>())
	{
		return UWeaponEffectDataAsset::ValidateBindings(*this, AreaDamage->OnHitEffects, {}, Context, false);
	}
	return EDataValidationResult::Valid;
}
#endif
