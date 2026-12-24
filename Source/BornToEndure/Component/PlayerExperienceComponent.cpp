/**
 * @file PlayerExperienceComponent.cpp
 * @brief 경험치와 골드를 변경하고 변경 알림을 전달합니다.
 */

#include "Component/PlayerExperienceComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Actors/EnemyGoldPickup.h"
#include "Engine/StaticMesh.h"
#include "Subsystem/ObjectPoolSubsystem.h"
#include "Data/GameTypes.h"
#include "PlayerState/CombatPlayerState.h"

DEFINE_LOG_CATEGORY(LogPlayerExperienceComponent);

UPlayerExperienceComponent::UPlayerExperienceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPlayerExperienceComponent::BeginPlay()
{
	Super::BeginPlay();

	// 현재 레벨 기준 필요 경험치 확정 후 초기 HUD 알림
	RefreshMaxExpForCurrentLevel();
	OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
}

float UPlayerExperienceComponent::ResolveExpForLevel(int32 InLevel) const
{
	const float Fallback = FMath::IsFinite(DefaultMaxExpForLevelUp) && DefaultMaxExpForLevelUp > 0.f
		? DefaultMaxExpForLevelUp : 6000.f;
	if (!LevelExpCurve.IsNull())
	{
		float CurveValue = 0.f;
		if (LevelExpCurve.Eval(static_cast<float>(FMath::Max(1, InLevel)), &CurveValue, TEXT("UPlayerExperienceComponent::ResolveExpForLevel"))
			&& FMath::IsFinite(CurveValue) && CurveValue > 0.f)
		{
			return CurveValue;
		}
	}
	return Fallback;
}

bool UPlayerExperienceComponent::SetLevelExpCurve(UCurveTable* CurveTable, FName RowName)
{
	LevelExpCurve.CurveTable = CurveTable;
	LevelExpCurve.RowName = RowName;
	RefreshMaxExpForCurrentLevel();
	if (HasBegunPlay())
	{
		OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
	}
	return !LevelExpCurve.IsNull();
}

void UPlayerExperienceComponent::RefreshMaxExpForCurrentLevel()
{
	MaxExpForLevelUp = ResolveExpForLevel(Level);
}

void UPlayerExperienceComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	bEnemyRewardRunOpen = false;
	OpenEnemyRewards.Reset();
	CommittedEnemyRewards.Reset();
	ClearEnemyBonuses();
	Super::EndPlay(Reason);
}

void UPlayerExperienceComponent::RegisterEnemyPayload(ABaseEnemyCharacter* Enemy)
{
	if (!Enemy)
	{
		UE_LOG(LogPlayerExperienceComponent, Warning, TEXT("Attempted to register a null enemy payload."));
		return;
	}

	// 지속적으로 구독과 취소가 반복될 때는 중복 바인딩 방지를 위해 제거 후 추가하는게 안전하다
	Enemy->OnEnemyKilled.RemoveDynamic(this, &UPlayerExperienceComponent::OnEnemyKilledHandler); 
	Enemy->OnEnemyKilled.AddDynamic(this, &UPlayerExperienceComponent::OnEnemyKilledHandler);
	UE_LOG(LogPlayerExperienceComponent, Log, TEXT("Registered enemy payload: %s"), *Enemy->GetName());
}

void UPlayerExperienceComponent::BeginEnemyRewardRun(const FGuid& RunId)
{
	if (!RunId.IsValid() || RunId == EnemyRewardRun)
	{
		return;
	}
	const bool bHadPreviousRun = EnemyRewardRun.IsValid();
	ClearEnemyBonuses();
	EnemyRewardRun = RunId;
	bEnemyRewardRunOpen = true;
	LastSpawnSequence = 0;
	OpenEnemyRewards.Reset();
	CommittedEnemyRewards.Reset();

	// 이전 런에서 새 런으로 전환할 때 전투 통계를 안전하게 초기화
	if (bHadPreviousRun)
	{
		if (ACombatPlayerState* PS = Cast<ACombatPlayerState>(GetOwner()))
		{
			PS->ResetCombatStats();
		}
	}
}

void UPlayerExperienceComponent::EndEnemyRewardRun(const FGuid& RunId)
{
	if (RunId == EnemyRewardRun)
	{
		bEnemyRewardRunOpen = false;
		OpenEnemyRewards.Reset();
		ClearEnemyBonuses();
	}
}

uint64 UPlayerExperienceComponent::OpenEnemyReward(const FGuid& RunId)
{
	if (!bEnemyRewardRunOpen || RunId != EnemyRewardRun || LastSpawnSequence == MAX_uint64)
	{
		return 0;
	}
	OpenEnemyRewards.Add(++LastSpawnSequence);
	return LastSpawnSequence;
}

void UPlayerExperienceComponent::DiscardEnemyReward(const FGuid& RunId, uint64 SpawnSequence)
{
	if (RunId == EnemyRewardRun)
	{
		OpenEnemyRewards.Remove(SpawnSequence);
	}
}

bool UPlayerExperienceComponent::StageEnemyReward(const FEnemyRewardPayload& Payload)
{
	if (!bEnemyRewardRunOpen || Payload.RunId != EnemyRewardRun || OpenEnemyRewards.Remove(Payload.SpawnSequence) != 1)
	{
		return false;
	}
	CommittedEnemyRewards.Add(Payload.SpawnSequence, Payload);
	return true;
}

bool UPlayerExperienceComponent::TrySettleEnemyReward(const FEnemyRewardPayload& Payload)
{
	const FEnemyRewardPayload* Staged = Payload.RunId == EnemyRewardRun
		? CommittedEnemyRewards.Find(Payload.SpawnSequence) : nullptr;
	if (!Staged || !CanApplyEnemyReward(*Staged))
	{
		return false;
	}

	// 외부 구독과 안전망 호출은 같은 확정 키를 한 번만 소비
	FEnemyRewardPayload Commit;
	CommittedEnemyRewards.RemoveAndCopyValue(Payload.SpawnSequence, Commit);
	ApplyEnemyReward(Commit);
	if (IsValid(this) && bEnemyRewardRunOpen && EnemyRewardRun == Commit.RunId && Commit.BonusGold > 0)
	{
		OpenEnemyBonus(Commit);
	}
	return true;
}

void UPlayerExperienceComponent::OpenEnemyBonus(const FEnemyRewardPayload& Commit)
{
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World && !World->bIsTearingDown ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	int32 ActivePickups = 0;
	for (const auto& Entry : PendingEnemyBonuses)
	{
		ActivePickups += Entry.Value.Pickup.IsValid() ? 1 : 0;
	}

	PendingEnemyBonuses.Add(Commit.SpawnSequence, {Commit.BonusGold, nullptr});
	if (!Pool || ActivePickups >= MaxEnemyBonusPickups || !FMath::IsFinite(EnemyBonusLifetime) || EnemyBonusLifetime <= 0.f)
	{
		TryClaimEnemyBonus(Commit.RunId, Commit.SpawnSequence);
		return;
	}
	if (!bOwnsBonusPool)
	{
		Pool->InitializePoolForClass(AEnemyGoldPickup::StaticClass(), 4);
		if (!IsValid(this) || !bEnemyRewardRunOpen || EnemyRewardRun != Commit.RunId)
		{
			Pool->RemovePoolActor(AEnemyGoldPickup::StaticClass());
			return;
		}
		bOwnsBonusPool = true;
	}
	AEnemyGoldPickup* Pickup = Cast<AEnemyGoldPickup>(Pool->RequestPoolActor(AEnemyGoldPickup::StaticClass()));
	if (!IsValid(Pickup))
	{
		TryClaimEnemyBonus(Commit.RunId, Commit.SpawnSequence);
		return;
	}

	FPendingEnemyBonus* Bonus = bEnemyRewardRunOpen && EnemyRewardRun == Commit.RunId
		? PendingEnemyBonuses.Find(Commit.SpawnSequence) : nullptr;
	if (!Bonus)
	{
		Pool->ReturnPoolActor(Pickup);
		return;
	}
	// 위치와 청구 소유자를 모두 게시한 뒤 Overlap을 허용
	Bonus->Pickup = Pickup;
	Pickup->Open(*this, Commit.RunId, Commit.SpawnSequence, Commit.DeathLocation,
		Commit.BonusGoldMesh.Get(), EnemyBonusLifetime);
}

bool UPlayerExperienceComponent::TryClaimEnemyBonus(const FGuid& RunId, uint64 SpawnSequence)
{
	FPendingEnemyBonus* Bonus = bEnemyRewardRunOpen && RunId == EnemyRewardRun
		? PendingEnemyBonuses.Find(SpawnSequence) : nullptr;
	if (!Bonus)
	{
		return false;
	}

	// 재진입 전에 수집 액터와 지급 키를 분리
	Bonus->Pickup.Reset();
	Bonus->bMatured = true;
	FEnemyRewardPayload Credit;
	Credit.GoldReward = Bonus->Gold;
	if (!CanApplyEnemyReward(Credit))
	{
		return false;
	}
	PendingEnemyBonuses.Remove(SpawnSequence);
	CurrentGold += Credit.GoldReward;
	if (bGoldPurchaseInProgress)
	{
		bGoldNotificationPending = true;
	}
	else
	{
		OnGoldChanged.Broadcast(CurrentGold);
	}
	return true;
}

void UPlayerExperienceComponent::ClearEnemyBonuses()
{
	TMap<uint64, FPendingEnemyBonus> Retiring = MoveTemp(PendingEnemyBonuses);
	if (UWorld* World = GetWorld())
	{
		if (UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>())
		{
			for (const auto& Entry : Retiring)
			{
				if (AEnemyGoldPickup* Pickup = Entry.Value.Pickup.Get())
				{
					Pool->ReturnPoolActor(Pickup);
				}
			}
			if (bOwnsBonusPool)
			{
				Pool->RemovePoolActor(AEnemyGoldPickup::StaticClass());
			}
		}
	}
	bOwnsBonusPool = false;
}

void UPlayerExperienceComponent::OnEnemyKilledHandler(const FEnemyRewardPayload& Payload)
{
	if (Payload.RunId.IsValid())
	{
		TrySettleEnemyReward(Payload);
	}
	else if (CanApplyEnemyReward(Payload))
	{
		ApplyEnemyReward(Payload); // 직접 호출하는 레거시 테스트와 배치 수신자
	}
}

bool UPlayerExperienceComponent::CanApplyEnemyReward(const FEnemyRewardPayload& Payload) const
{
	return Payload.GoldReward >= 0
		&& static_cast<int64>(CurrentGold) + Payload.GoldReward + ReservedPurchaseGold <= MAX_int32
		&& FMath::IsFinite(Payload.ExpReward) && Payload.ExpReward >= 0.f
		&& FMath::IsFinite(CurrentEXP + Payload.ExpReward);
}

void UPlayerExperienceComponent::ApplyEnemyReward(const FEnemyRewardPayload& Payload)
{
	// 경험치와 골드를 확정한 뒤 기존 순서로 진행도와 상점 알림 전달
	CurrentEXP += Payload.ExpReward;
	CurrentGold += Payload.GoldReward;
	OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
	if (bGoldPurchaseInProgress)
	{
		bGoldNotificationPending = true;
	}
	else
	{
		OnGoldChanged.Broadcast(CurrentGold);
	}

	ApplyLevelUpIfEligible();

	UE_LOG(LogPlayerExperienceComponent, Log, TEXT("[UPlayerExperienceComponent] 처치 보상 경험치=%.2f 골드=%d 합계 경험치=%.2f 골드=%d"),
		Payload.ExpReward, Payload.GoldReward, CurrentEXP, CurrentGold);

	if (TObjectPtr<ACombatPlayerState> PS = Cast<ACombatPlayerState>(GetOwner()))
	{
		// PlayerState로 Pet 인스턴스별 세부 통계 및 레거시 행별 피해 통계 전송
		PS->RecordEnemyRewardStats(Payload);
	}

}

void UPlayerExperienceComponent::ApplyLevelUpIfEligible()
{
	const float RequiredExp = MaxExpForLevelUp;
	if (RequiredExp > 0.f && CurrentEXP >= RequiredExp && Level < MAX_int32)
	{
		// 레벨과 잔여 경험치 확정 후 다음 레벨 필요 경험치 갱신
		++Level;
		CurrentEXP = FMath::Max(0.f, CurrentEXP - RequiredExp);
		RefreshMaxExpForCurrentLevel();

		// 레벨업 보상과 경험치 UI 갱신
		OnLevelUpDelegate.Broadcast(Level);
		OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
	}
}

#if !UE_BUILD_SHIPPING
bool UPlayerExperienceComponent::TryAddDebugExperience(float Amount)
{
	if (bDebugGrantInProgress || !IsValid(GetOwner()) || !GetOwner()->HasAuthority() || !HasBegunPlay()
		|| !FMath::IsFinite(Amount) || Amount <= 0.f || Amount > MaxExpForLevelUp || Level >= MAX_int32
		|| !FMath::IsFinite(CurrentEXP + Amount))
	{
		return false;
	}

	// 지급 후 기존 진행도 및 레벨업 알림 전달
	TGuardValue<bool> GrantGuard(bDebugGrantInProgress, true);
	CurrentEXP += Amount;
	OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
	ApplyLevelUpIfEligible();
	return true;
}

bool UPlayerExperienceComponent::TryGrantDebugLevel()
{
	if (bDebugGrantInProgress || !IsValid(GetOwner()) || !GetOwner()->HasAuthority() || !HasBegunPlay()
		|| !FMath::IsFinite(CurrentEXP) || !FMath::IsFinite(MaxExpForLevelUp) || MaxExpForLevelUp <= 0.f
		|| Level >= MAX_int32)
	{
		return false;
	}

	// 다음 레벨 기준까지 경험치 충족
	TGuardValue<bool> GrantGuard(bDebugGrantInProgress, true);
	CurrentEXP = FMath::Max(CurrentEXP, MaxExpForLevelUp);
	ApplyLevelUpIfEligible();
	return true;
}

bool UPlayerExperienceComponent::TryAddDebugGold(int32 Amount)
{
	if (bDebugGrantInProgress || bGoldPurchaseInProgress || !IsValid(GetOwner())
		|| !GetOwner()->HasAuthority() || !HasBegunPlay() || Amount <= 0 || CurrentGold > MAX_int32 - Amount)
	{
		return false;
	}

	// 지급 확정 후 상점 잔액 갱신
	TGuardValue<bool> GrantGuard(bDebugGrantInProgress, true);
	CurrentGold += Amount;
	OnGoldChanged.Broadcast(CurrentGold);
	return true;
}
#endif

void UPlayerExperienceComponent::RetryDeferredEnemyRewards()
{
	if (bRetryingEnemyRewards || !EnemyRewardRun.IsValid())
	{
		return;
	}

	// 잔액이 줄어든 경우에만 보류된 확정 지급을 안정된 순서로 재시도
	TGuardValue<bool> RetryGuard(bRetryingEnemyRewards, true);
	const FGuid Run = EnemyRewardRun;
	TArray<uint64> Sequences;
	CommittedEnemyRewards.GetKeys(Sequences);
	Sequences.Sort();
	for (const uint64 Sequence : Sequences)
	{
		FEnemyRewardPayload Identity;
		Identity.RunId = Run;
		Identity.SpawnSequence = Sequence;
		TrySettleEnemyReward(Identity);
	}

	Sequences.Reset();
	if (EnemyRewardRun == Run)
	{
		for (const auto& Entry : PendingEnemyBonuses)
		{
			if (Entry.Value.bMatured)
			{
				Sequences.Add(Entry.Key);
			}
		}
	}
	Sequences.Sort();
	for (const uint64 Sequence : Sequences)
	{
		TryClaimEnemyBonus(Run, Sequence);
	}
}

bool UPlayerExperienceComponent::TrySpendGold(int32 Amount)
{
	if (bGoldPurchaseInProgress || Amount < 0 || CurrentGold < Amount)
	{
		return false;
	}

	CurrentGold -= Amount;

	OnGoldChanged.Broadcast(CurrentGold);
	RetryDeferredEnemyRewards();

	return true;
}

bool UPlayerExperienceComponent::TrySpendGoldForPurchase(int32 Amount, TFunctionRef<bool()> CommitPurchase)
{
	if (bGoldPurchaseInProgress || Amount < 0 || CurrentGold < Amount)
	{
		UE_LOG(LogPlayerExperienceComponent, Display, TEXT("[UPlayerExperienceComponent] [P02][TrySpendGoldForPurchase] 구매 거부 비용=%d 잔액=%d 중복=%d"),
			Amount, CurrentGold, bGoldPurchaseInProgress);
		return false;
	}

	bool bCommitted = false;
	bool bNotify = false;
	{
		TGuardValue<bool> PurchaseGuard(bGoldPurchaseInProgress, true);
		CurrentGold -= Amount;
		TGuardValue<int32> ReservedRefund(ReservedPurchaseGold, Amount);
		bCommitted = CommitPurchase();
		if (!bCommitted)
		{
			CurrentGold += Amount;
		}
		bNotify = bCommitted || bGoldNotificationPending;
		bGoldNotificationPending = false;
	}
	UE_LOG(LogPlayerExperienceComponent, Display, TEXT("[UPlayerExperienceComponent] [P02][TrySpendGoldForPurchase] 구매 결과 성공=%d 비용=%d 잔액=%d"),
		bCommitted, Amount, CurrentGold);
	if (bNotify)
	{
		OnGoldChanged.Broadcast(CurrentGold);
	}
	if (bCommitted)
	{
		RetryDeferredEnemyRewards();
	}
	return bCommitted;
}
