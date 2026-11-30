/**
 * @file PlayerExperienceComponent.cpp
 * @brief 경험치와 골드를 변경하고 변경 알림을 전달합니다.
 */

#include "Component/PlayerExperienceComponent.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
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

	// UI 초기화
	OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);
	
	//OnLevelUpDelegate.Broadcast(Level);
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

void UPlayerExperienceComponent::OnEnemyKilledHandler(const FEnemyRewardPayload& Payload)
{
	CurrentEXP += Payload.ExpReward;
	OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp);

	CurrentGold += Payload.GoldReward;
	if (bGoldPurchaseInProgress)
	{
		bGoldNotificationPending = true;
	}
	else
	{
		OnGoldChanged.Broadcast(CurrentGold);
	}

	if (CurrentEXP >= MaxExpForLevelUp)
	{
		Level++;
		CurrentEXP -= MaxExpForLevelUp; /// 레벨업 시 경험치 초기화
		if (CurrentEXP < 0.f) CurrentEXP = 0.f; // 음수 방지

		OnLevelUpDelegate.Broadcast(Level);
		OnChangeExpDelegate.Broadcast(CurrentEXP, MaxExpForLevelUp); /// 레벨업 후 경험치 변화도 UI에 반영
	}


	UE_LOG(LogPlayerExperienceComponent, Log, TEXT("Enemy killed! Gained %f XP and %d Gold. Total XP: %f, Total Gold: %d"),
		Payload.ExpReward, Payload.GoldReward, CurrentEXP, CurrentGold);

	if (TObjectPtr<ACombatPlayerState> PS = Cast<ACombatPlayerState>(GetOwner()))
	{
		// PlayerState로 통계 데이터 전송
		PS->UpdateDamageStats(Payload.KillerPetId, Payload.PetDamageMap, Payload.TotalDamageReceiced);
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
	return bCommitted;
}
