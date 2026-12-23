/**
 * @file CombatCascadeBudget.h
 * @brief 즉시 파생 공격 묶음의 깊이, 스펙 수와 피격 처리 한도를 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"

struct BORNTOENDURE_API FCombatCascadeLimits
{
	static constexpr int32 SupportedDepth = 4;

	int32 MaxCascadeDepth = SupportedDepth;
	int32 MaxDerivedAttackSpecsPerCascade = 32;
	int32 MaxHitRequestsPerCascade = 128;
	int32 MaxTargetsPerAreaQuery = 64;
};

struct BORNTOENDURE_API FCombatCascadeBudget
{
	FCombatCascadeBudget(FGuid InCascadeId, const FCombatCascadeLimits& InLimits);

	/** 파생 깊이는 최초 공격을 0으로 세며, 허용된 파생 스펙만 한도를 소비합니다. */
	bool TryBeginDerivedSpec(int32 EffectDepth);
	bool CanBeginDerivedSpec(int32 EffectDepth) const;
	bool IsDepthSupported(int32 EffectDepth) const;

	/** 타격 한도에 도달하면 추가 파생 타격만 거부합니다. */
	bool TryConsumeHitRequest(bool bDerivedHit);

	FGuid GetCascadeId() const;
	int32 GetMaxTargetsPerAreaQuery() const;

private:
	FGuid CascadeId;
	FCombatCascadeLimits Limits;
	int32 DerivedSpecCount = 0;
	int32 HitRequestCount = 0;
};
