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
	if (EffectDepth <= 0 || EffectDepth > Limits.MaxCascadeDepth || DerivedSpecCount >= Limits.MaxDerivedAttackSpecsPerCascade)
	{
		return false;
	}
	++DerivedSpecCount;
	return true;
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
