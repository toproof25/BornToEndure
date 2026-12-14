/**
 * @file RootAttackRuntimeState.cpp
 * @brief PerAttack의 성공과 실패를 캐시하고 독립적인 효과 난수 흐름을 관리합니다.
 */
#include "Combat/RootAttackRuntimeState.h"
#include "Engine/World.h"

FRootAttackRuntimeState::FRootAttackRuntimeState(FGuid CascadeId, int32 RandomSeed, const FCombatCascadeLimits& Limits)
	: CascadeBudget(CascadeId, Limits)
	, Random(RandomSeed)
{
}

void FRootAttackRuntimeState::BindWeaponCooldownState(TSharedPtr<FWeaponCooldownState> Cooldowns, UWorld* World)
{
	WeaponCooldowns = MoveTemp(Cooldowns);
	ProcWorld = World;
}

bool FRootAttackRuntimeState::CanReserveDelayedEmitter(const UWorld& World) const
{
	return !World.bIsTearingDown && (!Continuation
		|| (Continuation->World.Get() == &World && Continuation->RemainingEmitters > 0));
}

TSharedPtr<FCombatAttackContinuation> FRootAttackRuntimeState::ReserveDelayedEmitter(UWorld& World)
{
	if (!CanReserveDelayedEmitter(World))
	{
		return nullptr;
	}
	if (!Continuation)
	{
		Continuation = MakeShared<FCombatAttackContinuation>();
		Continuation->World = &World;
		Continuation->Cooldowns = ProcWorld.Get() == &World ? WeaponCooldowns : nullptr;
	}
	--Continuation->RemainingEmitters;
	return Continuation;
}

bool FRootAttackRuntimeState::RestoreContinuation(
	const TSharedPtr<FCombatAttackContinuation>& InContinuation, UWorld& World)
{
	if (!InContinuation || InContinuation->World.Get() != &World || World.bIsTearingDown)
	{
		return false;
	}
	Continuation = InContinuation;
	BindWeaponCooldownState(Continuation->Cooldowns, &World);
	return true;
}

bool FRootAttackRuntimeState::TryMarkEffectExecuted(const FWeaponProcKey& Key)
{
	if (!Key.ProcAttackScopeId.IsValid() || Key.EffectOwnerId.IsNull() || Key.BindingId.IsNone())
	{
		return false;
	}

	bool bAlreadyExecuted = false;
	ExecutedEffects.Add(Key, &bAlreadyExecuted);
	return !bAlreadyExecuted;
}

bool FRootAttackRuntimeState::TryRoll(const FWeaponProcKey& Key, EWeaponProcScope Scope, float Chance, float CooldownSeconds)
{
	if (!FMath::IsFinite(Chance) || Chance < 0.f || Chance > 1.f
		|| (Scope != EWeaponProcScope::PerAttack && Scope != EWeaponProcScope::PerHitTarget && Scope != EWeaponProcScope::PerWeaponCooldown))
	{
		return false;
	}

	// 공격 단위의 이전 판정 조회
	const bool bPerAttack = Scope == EWeaponProcScope::PerAttack;
	if (bPerAttack)
	{
		if (!Key.ProcAttackScopeId.IsValid() || Key.EffectOwnerId.IsNull() || Key.BindingId.IsNone())
		{
			return false;
		}
		if (const bool* Existing = ProcResults.Find(Key))
		{
			return *Existing;
		}
	}

	// 루트 공격과 독립적인 장착 인스턴스 쿨다운 조회
	const bool bWeaponCooldown = Scope == EWeaponProcScope::PerWeaponCooldown;
	FWeaponProcKey CooldownKey;
	double Now = 0.0;
	if (bWeaponCooldown)
	{
		const UWorld* World = ProcWorld.Get();
		if (!WeaponCooldowns || !World || World->bIsTearingDown || Key.EffectOwnerId.IsNull() || Key.BindingId.IsNone()
			|| !FMath::IsFinite(CooldownSeconds) || CooldownSeconds < 0.f)
		{
			return false;
		}
		CooldownKey.EffectOwnerId = Key.EffectOwnerId;
		CooldownKey.BindingId = Key.BindingId;
		Now = World->GetTimeSeconds();
		if (const double* ReadyAt = WeaponCooldowns->ReadyAt.Find(CooldownKey); ReadyAt && Now < *ReadyAt)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[FRootAttackRuntimeState] [P07][M01][C3] 무기 쿨다운 미경과 바인딩=%s 현재=%.3f 재개=%.3f"),
				*Key.BindingId.ToString(), Now, *ReadyAt);
			return false;
		}
	}

	// 확률 경계와 최초 추첨 결과 기록
	bool bSuccess = Chance == 1.f;
	if (Chance > 0.f && Chance < 1.f)
	{
		++RngDrawCount;
		bSuccess = Random.GetFraction() < Chance;
	}
	if (bPerAttack)
	{
		ProcResults.Add(Key, bSuccess);
	}
	if (bWeaponCooldown && bSuccess)
	{
		WeaponCooldowns->ReadyAt.Add(CooldownKey, Now + CooldownSeconds);
	}
	return bSuccess;
}

int32 FRootAttackRuntimeState::GetRngDrawCount() const
{
	return RngDrawCount;
}
