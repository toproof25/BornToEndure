/**
 * @file CombatCascadeBudget.cpp
 * @brief 즉시 파생 공격의 실행량을 제한하면서 이미 진행 중인 기본 공격의 처리를 보존합니다.
 */
#include "Combat/CombatCascadeBudget.h"

FCombatCascadeBudget::FCombatCascadeBudget(FGuid InCascadeId, const FCombatCascadeLimits& InLimits)
	: CascadeId(InCascadeId)
	, Limits(InLimits)
{
}

bool FCombatCascadeBudget::TryBeginDerivedSpec(int32 EffectDepth)
{
	if (!CanBeginDerivedSpec(EffectDepth))
	{
		return false;
	}
	++DerivedSpecCount;
	return true;
}

bool FCombatCascadeBudget::CanBeginDerivedSpec(int32 EffectDepth) const
{
	return EffectDepth > 0 && IsDepthSupported(EffectDepth) && DerivedSpecCount < Limits.MaxDerivedAttackSpecsPerCascade;
}

bool FCombatCascadeBudget::IsDepthSupported(int32 EffectDepth) const
{
	return EffectDepth >= 0 && EffectDepth <= FMath::Min(Limits.MaxCascadeDepth, FCombatCascadeLimits::SupportedDepth);
}

bool FCombatCascadeBudget::TryConsumeHitRequest(bool bDerivedHit)
{
	if (HitRequestCount >= Limits.MaxHitRequestsPerCascade)
	{
		return !bDerivedHit;
	}
	++HitRequestCount;
	return true;
}

FGuid FCombatCascadeBudget::GetCascadeId() const
{
	return CascadeId;
}

int32 FCombatCascadeBudget::GetMaxTargetsPerAreaQuery() const
{
	return Limits.MaxTargetsPerAreaQuery;
}
