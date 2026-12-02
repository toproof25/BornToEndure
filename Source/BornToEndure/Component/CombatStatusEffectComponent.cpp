/**
 * @file CombatStatusEffectComponent.cpp
 * @brief 만료와 주기 피해를 단일 예약으로 처리하고 콜백 재진입을 검증합니다.
 */
#include "Component/CombatStatusEffectComponent.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"

namespace
{
constexpr int32 MaxDamageExecutionsPerCallback = 8;
constexpr double NoDamageScheduled = TNumericLimits<double>::Max();

bool IsStatusTargetCurrent(const FCombatTargetRef& Target)
{
	if (!Target.IsCurrent())
	{
		return false;
	}
	const APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(Target.Actor.Get());
	return !Pet || (Pet->IsPetReady() && Pet->IsPetAlive());
}
}

bool UCombatStatusEffectComponent::TryApplyStatus(const FCombatStatusEffectSpec& Spec,
	const FCombatDamageContext& Context, float TargetMaxHealth)
{
	const UWorld* World = GetWorld();
	if (!World || !GetOwner()->HasAuthority() || Context.Target.Actor.Get() != GetOwner()
		|| !IsStatusTargetCurrent(Context.Target) || Context.Origin == ECombatAttackOrigin::DamageOverTime
		|| !Spec.StatusTag.IsValid() || !FMath::IsFinite(Spec.DurationSeconds) || Spec.DurationSeconds <= 0.f)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[UCombatStatusEffectComponent] [P05][TryApplyStatus] 적용 조건 미충족 대상=%s 상태=%s 공격=%s"),
			*GetNameSafe(GetOwner()), *Spec.StatusTag.ToString(), *Context.AttackId.ToString());
		return false;
	}

	// 주기 피해량과 실행 간격 검증
	const FCombatPeriodicDamageSpec& Damage = Spec.PeriodicDamage;
	double DamagePerStack = 0.0;
	if (Damage.bEnabled)
	{
		DamagePerStack = Damage.Mode == ECombatPeriodicDamageMode::FractionOfMaxHealth
			? static_cast<double>(TargetMaxHealth) * Damage.Magnitude : Damage.Magnitude;
		if (!FMath::IsFinite(DamagePerStack) || DamagePerStack <= 0.0
			|| !FMath::IsFinite(Damage.IntervalSeconds) || Damage.IntervalSeconds < 0.001f)
		{
			UE_LOG(LogTemp, Warning, TEXT("[UCombatStatusEffectComponent] [P05][TryApplyStatus] 주기 피해 설정 거부 대상=%s 상태=%s 공격=%s"),
				*GetNameSafe(GetOwner()), *Spec.StatusTag.ToString(), *Context.AttackId.ToString());
			return false;
		}
	}
	const double Now = World->GetTimeSeconds();
	const FActiveStatusEffect* Existing = ActiveEffects.Find(Spec.StatusTag);
	const bool bRefresh = Existing && Existing->ExpiresAt > Now && IsStatusTargetCurrent(Existing->Source.Target);
	if (bRefresh && (Spec.StackPolicy == ECombatStatusStackPolicy::Ignore
		|| !FCombatStatusEffectSpec::StaticStruct()->CompareScriptStruct(&Existing->Spec, &Spec, 0)))
	{
		UE_LOG(LogTemp, Verbose, TEXT("[UCombatStatusEffectComponent] [P05][TryApplyStatus] 재부착 거부 대상=%s 상태=%s 공격=%s 사유=%s"),
			*GetNameSafe(GetOwner()), *Spec.StatusTag.ToString(), *Context.AttackId.ToString(),
			Spec.StackPolicy == ECombatStatusStackPolicy::Ignore ? TEXT("중첩 무시") : TEXT("정의 충돌"));
		return false;
	}

	// 레코드 반영 후 예약과 변경 통지
	FActiveStatusEffect& Record = ActiveEffects.FindOrAdd(Spec.StatusTag);
	if (!bRefresh)
	{
		Record = FActiveStatusEffect();
		Record.Spec = Spec;
		if (Damage.bEnabled)
		{
			Record.NextDamageAt = Damage.bExecuteOnApply ? Now : Now + Damage.IntervalSeconds;
		}
	}
	else if (Spec.StackPolicy == ECombatStatusStackPolicy::AddUpToCap && Record.Stacks < Spec.MaxStacks)
	{
		++Record.Stacks;
	}
	Record.Source = Context;
	Record.DamagePerStack = DamagePerStack;
	Record.ExpiresAt = Now + Spec.DurationSeconds;
	Record.Revision = ++NextRevision;
	const int32 Stacks = Record.Stacks;
	UE_LOG(LogTemp, Display, TEXT("[UCombatStatusEffectComponent] [P05][TryApplyStatus] %s 대상=%s 세대=%u 상태=%s 공격=%s 스택=%d 만료시각=%.3f"),
		bRefresh ? TEXT("효과 갱신") : TEXT("효과 생성"), *GetNameSafe(GetOwner()), Context.Target.ActivationGeneration,
		*Spec.StatusTag.ToString(), *Context.AttackId.ToString(), Stacks, Record.ExpiresAt);
	ScheduleNextEvent();
	OnStatusChanged.Broadcast(Spec.StatusTag, Stacks);
	return true;
}

void UCombatStatusEffectComponent::ScheduleNextEvent()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FTimerManager& TimerManager = World->GetTimerManager();
	TimerManager.ClearTimer(EffectTimerHandle);
	if (ActiveEffects.IsEmpty())
	{
		UE_LOG(LogTemp, Verbose, TEXT("[UCombatStatusEffectComponent] [P05][ScheduleNextEvent] 활성 효과 없음 타이머 해제 대상=%s"), *GetNameSafe(GetOwner()));
		return;
	}

	double NextEventAt = NoDamageScheduled;
	for (const auto& Pair : ActiveEffects)
	{
		NextEventAt = FMath::Min(NextEventAt, FMath::Min(Pair.Value.ExpiresAt, Pair.Value.NextDamageAt));
	}
	const double Delay = NextEventAt - World->GetTimeSeconds();
	if (Delay <= 0.0)
	{
		// 명중의 TakeDamage 재진입 방지 구간이 끝난 뒤 즉시 피해 실행
		EffectTimerHandle = TimerManager.SetTimerForNextTick(this, &UCombatStatusEffectComponent::ProcessDueEffects);
	}
	else
	{
		TimerManager.SetTimer(EffectTimerHandle, this, &UCombatStatusEffectComponent::ProcessDueEffects,
			static_cast<float>(Delay), false);
	}
	UE_LOG(LogTemp, Verbose, TEXT("[UCombatStatusEffectComponent] [P05][ScheduleNextEvent] 타이머 예약 대상=%s 지연초=%.3f 다음시각=%.3f 활성효과=%d"),
		*GetNameSafe(GetOwner()), FMath::Max(0.0, Delay), NextEventAt, ActiveEffects.Num());
}

void UCombatStatusEffectComponent::ProcessDueEffects()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	struct FDueEffect
	{
		FGameplayTag Tag;
		uint64 Revision;
		double Time;
		bool bExpires;
	};

	// 처리 대상을 복사하여 콜백 중 맵 변경 허용
	const double Now = World->GetTimeSeconds();
	TArray<FDueEffect, TInlineAllocator<8>> DueEffects;
	for (const auto& Pair : ActiveEffects)
	{
		const FActiveStatusEffect& Record = Pair.Value;
		if (Record.ExpiresAt <= Now || !IsStatusTargetCurrent(Record.Source.Target))
		{
			DueEffects.Add({Pair.Key, Record.Revision, Record.ExpiresAt, true});
		}
		else if (Record.NextDamageAt <= Now)
		{
			DueEffects.Add({Pair.Key, Record.Revision, Record.NextDamageAt, false});
		}
	}

	DueEffects.Sort([](const FDueEffect& A, const FDueEffect& B)
	{
		if (A.bExpires != B.bExpires)
		{
			return A.bExpires;
		}
		return A.Time != B.Time ? A.Time < B.Time : A.Tag.GetTagName().LexicalLess(B.Tag.GetTagName());
	});

	int32 DamageExecutions = 0;
	for (const FDueEffect& Due : DueEffects)
	{
		FActiveStatusEffect* Record = ActiveEffects.Find(Due.Tag);
		if (!Record || Record->Revision != Due.Revision)
		{
			continue;
		}
		if (Due.bExpires || !IsStatusTargetCurrent(Record->Source.Target))
		{
			UE_LOG(LogTemp, Display, TEXT("[UCombatStatusEffectComponent] [P05][ProcessDueEffects] 효과 제거 대상=%s 세대=%u 상태=%s 공격=%s 사유=%s"),
				*GetNameSafe(GetOwner()), Record->Source.Target.ActivationGeneration, *Due.Tag.ToString(),
				*Record->Source.AttackId.ToString(), Record->ExpiresAt <= Now ? TEXT("만료") : TEXT("대상 무효"));
			ActiveEffects.Remove(Due.Tag);
			OnStatusChanged.Broadcast(Due.Tag, 0);
			continue;
		}

		// 누락된 주기는 재생하지 않고 다음 미래 경계로 이동
		const FCombatPeriodicDamageSpec& Damage = Record->Spec.PeriodicDamage;
		const double Interval = Damage.IntervalSeconds;
		const double Remainder = FMath::Fmod(Now - Record->NextDamageAt, Interval);
		Record->NextDamageAt = Now + Interval - Remainder;
		if (Record->NextDamageAt <= Now)
		{
			Record->NextDamageAt = Now + Interval;
		}
		if (DamageExecutions >= MaxDamageExecutionsPerCallback)
		{
			UE_LOG(LogTemp, Verbose, TEXT("[UCombatStatusEffectComponent] [P05][ProcessDueEffects] 실행 상한으로 주기 피해 건너뜀 대상=%s 상태=%s"),
				*GetNameSafe(GetOwner()), *Due.Tag.ToString());
			continue;
		}

		// 재진입 가능 호출 전에 다음 실행 상태와 피해 문맥 확정
		++DamageExecutions;
		if (Damage.MaxExecutions > 0 && ++Record->Executions >= Damage.MaxExecutions)
		{
			Record->NextDamageAt = NoDamageScheduled;
		}
		FCombatDamageContext DamageContext = Record->Source;
		DamageContext.AttackId = FGuid::NewGuid();
		DamageContext.Origin = ECombatAttackOrigin::DamageOverTime;
		DamageContext.Element = Damage.Element;
		const float Amount = static_cast<float>(FMath::Min(Record->DamagePerStack * Record->Stacks, static_cast<double>(MAX_flt)));
		AActor* Target = DamageContext.Target.Actor.Get();
		UE_LOG(LogTemp, Display, TEXT("[UCombatStatusEffectComponent] [P05][ProcessDueEffects] 주기 피해 실행 대상=%s 세대=%u 상태=%s 원본공격=%s 틱공격=%s 원시피해=%.2f"),
			*GetNameSafe(Target), DamageContext.Target.ActivationGeneration, *Due.Tag.ToString(),
			*Record->Source.AttackId.ToString(), *DamageContext.AttackId.ToString(), Amount);
		Target->TakeDamage(Amount, FCombatDamageEvent(DamageContext), DamageContext.SourceController.Get(), DamageContext.SourceActor.Get());
	}

	ScheduleNextEvent();
}

void UCombatStatusEffectComponent::ClearAllEffects()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(EffectTimerHandle);
	}
	TArray<FGameplayTag> RemovedTags;
	ActiveEffects.GenerateKeyArray(RemovedTags);
	ActiveEffects.Reset();
	for (const FGameplayTag& Tag : RemovedTags)
	{
		if (!ActiveEffects.Contains(Tag))
		{
			UE_LOG(LogTemp, Display, TEXT("[UCombatStatusEffectComponent] [P05][ClearAllEffects] 효과 제거 및 타이머 정리 대상=%s 상태=%s"),
				*GetNameSafe(GetOwner()), *Tag.ToString());
			OnStatusChanged.Broadcast(Tag, 0);
		}
	}
}

void UCombatStatusEffectComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAllEffects();
	Super::EndPlay(EndPlayReason);
}

bool UCombatStatusEffectComponent::GetActiveStatusTiming(FGameplayTag StatusTag, double& OutExpiresAt, double& OutNextDamageAt) const
{
	const UWorld* World = GetWorld();
	const FActiveStatusEffect* Record = ActiveEffects.Find(StatusTag);
	if (!World || !Record || Record->ExpiresAt <= World->GetTimeSeconds())
	{
		return false;
	}

	OutExpiresAt = Record->ExpiresAt;
	OutNextDamageAt = Record->NextDamageAt;
	return true;
}

#if !UE_BUILD_SHIPPING
void UCombatStatusEffectComponent::GetActiveStatusDebugInfo(TArray<FActiveStatusDebugInfo>& OutStatuses) const
{
	OutStatuses.Reset();
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 현재 세대의 미만료 상태 선별
	const double Now = World->GetTimeSeconds();
	for (const TPair<FGameplayTag, FActiveStatusEffect>& Pair : ActiveEffects)
	{
		const FActiveStatusEffect& Record = Pair.Value;
		if (Record.ExpiresAt <= Now || !IsStatusTargetCurrent(Record.Source.Target))
		{
			continue;
		}

		// 남은 지속 시간과 유효한 주기 피해 예약 복사
		FActiveStatusDebugInfo& Info = OutStatuses.AddDefaulted_GetRef();
		Info.StatusTag = Pair.Key;
		Info.Stacks = Record.Stacks;
		Info.RemainingSeconds = Record.ExpiresAt - Now;
		if (Record.NextDamageAt != NoDamageScheduled && Record.NextDamageAt < Record.ExpiresAt)
		{
			Info.NextDamageInSeconds = FMath::Max(0.0, Record.NextDamageAt - Now);
		}
	}
}
#endif

bool UCombatStatusEffectComponent::HasStatus(FGameplayTag StatusTag) const
{
	const FActiveStatusEffect* Record = ActiveEffects.Find(StatusTag);
	return Record && GetWorld() && Record->ExpiresAt > GetWorld()->GetTimeSeconds()
		&& IsStatusTargetCurrent(Record->Source.Target);
}

void UCombatStatusEffectComponent::GetMoveSpeedAdjustment(float& OutFlatReduction, float& OutMultiplier) const
{
	double FlatReduction = 0.0;
	double Multiplier = 1.0;
	for (const auto& Pair : ActiveEffects)
	{
		const FActiveStatusEffect& Record = Pair.Value;
		const FCombatMoveSpeedEffectSpec& Move = Record.Spec.MoveSpeed;
		if (!Move.bEnabled)
		{
			continue;
		}
		const double Reduction = static_cast<double>(Move.Reduction) * Record.Stacks;
		if (Move.Mode == ECombatMoveSpeedReductionMode::Fixed)
		{
			FlatReduction += Reduction;
		}
		else
		{
			Multiplier *= 1.0 - FMath::Clamp(Reduction, 0.0, 1.0);
		}
	}
	OutFlatReduction = static_cast<float>(FMath::Min(FlatReduction, static_cast<double>(MAX_flt)));
	OutMultiplier = static_cast<float>(Multiplier);
}
