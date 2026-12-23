/**
 * @file RootAttackRuntimeState.h
 * @brief 같은 기본 공격에서 비롯된 타격의 확률 결과·실행 기록과 즉시 파생 예산을 보관합니다.
 */
#pragma once

#include "Combat/CombatCascadeBudget.h"
#include "Data/WeaponEffectTypes.h"
#include "Math/RandomStream.h"
#include "UObject/SoftObjectPath.h"

class UWorld;

struct BORNTOENDURE_API FWeaponProcKey
{
	FGuid ProcAttackScopeId;
	FSoftObjectPath EffectOwnerId;
	FName BindingId = NAME_None;

	bool operator==(const FWeaponProcKey& Other) const
	{
		return ProcAttackScopeId == Other.ProcAttackScopeId && EffectOwnerId == Other.EffectOwnerId
			&& BindingId == Other.BindingId;
	}

	friend uint32 GetTypeHash(const FWeaponProcKey& Key)
	{
		return HashCombine(HashCombine(GetTypeHash(Key.ProcAttackScopeId), GetTypeHash(Key.EffectOwnerId)), GetTypeHash(Key.BindingId));
	}
};

struct BORNTOENDURE_API FWeaponCooldownState
{
private:
	friend struct FRootAttackRuntimeState;
	TMap<FWeaponProcKey, double> ReadyAt;
};

/** 한 루트의 지연 공격 생성 한도와 장착 쿨다운 수명을 틱 사이에 유지합니다. */
struct FCombatAttackContinuation
{
private:
	friend struct FRootAttackRuntimeState;
	TSharedPtr<FWeaponCooldownState> Cooldowns;
	TWeakObjectPtr<UWorld> World;
	int32 RemainingEmitters = 32;
};

struct BORNTOENDURE_API FRootAttackRuntimeState
{
	FRootAttackRuntimeState(FGuid CascadeId, int32 RandomSeed, const FCombatCascadeLimits& Limits);

	FCombatCascadeBudget CascadeBudget;

	/** 유효한 PerAttack 키의 최초 성공 또는 실패를 보관합니다. Chance는 0~1입니다. */
	bool TryRoll(const FWeaponProcKey& Key, EWeaponProcScope Scope, float Chance, float CooldownSeconds = 0.f);

	/** 유효한 PerAttack 키의 효과 실행을 최초 한 번만 등록합니다. */
	bool TryMarkEffectExecuted(const FWeaponProcKey& Key);

	/** 발사 시 장착 인스턴스의 쿨다운을 공유하고 게임 시간의 출처를 고정합니다. */
	void BindWeaponCooldownState(TSharedPtr<FWeaponCooldownState> Cooldowns, UWorld* World);

	bool CanReserveDelayedEmitter(const UWorld& World) const;
	TSharedPtr<FCombatAttackContinuation> ReserveDelayedEmitter(UWorld& World);
	bool RestoreContinuation(const TSharedPtr<FCombatAttackContinuation>& InContinuation, UWorld& World);

	/** 0%와 100% 판정 및 캐시 조회에서 발생하지 않은 실제 난수 추첨 횟수입니다. */
	int32 GetRngDrawCount() const;

private:
	TMap<FWeaponProcKey, bool> ProcResults;
	TSet<FWeaponProcKey> ExecutedEffects;
	TSharedPtr<FWeaponCooldownState> WeaponCooldowns;
	TSharedPtr<FCombatAttackContinuation> Continuation;
	TWeakObjectPtr<UWorld> ProcWorld;
	FRandomStream Random;
	int32 RngDrawCount = 0;
};
