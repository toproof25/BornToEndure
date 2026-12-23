/**
 * @file PlayerExperienceComponent.h
 * @brief 플레이어 경험치와 골드를 관리합니다.
 * @author toproof (kmnlmn123@gmail.com)
 * @date 2026-04-27
 * @details
 * - 이 파일은 플레이어의 경험치와 골드를 관리를 목적으로 구현
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/CurveTable.h"
#include "Data/GameTypes.h"
#include "PlayerExperienceComponent.generated.h"

class ABaseEnemyCharacter;
class AEnemyGoldPickup;

DECLARE_LOG_CATEGORY_EXTERN(LogPlayerExperienceComponent, Log, All);

/**
 * @brief 플레이어의 경험치와 보상을 관리하는 컴포넌트	
 * @datails
 * - 적이 스폰될 때 마다 RegisterEnemyPayload를 호출하여 적의 Delegate를 구독 (외부 스포너에서 호출)
 * - 적 처지 시 경험치와 보상을 연산
 * - PlayerState로 통계 데이터 전송
 */
UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class BORNTOENDURE_API UPlayerExperienceComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UPlayerExperienceComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

public:	

	/**
	 * @brief 외부에서 적 처치 시 방송되는 Delegate를 구독하기 위한 함수
	 * @param Enemy 구독하고자 하는 Enemy
	 * @details
	 * - 해당 함수는 적 스포너에서 적이 스폰될 때 마다 각 Enemy가 가진 Delegate에 구독하도록 호출된다
	 * - 각 적마다 각자의 Delegate가 존재하므로, 적이 스폰될 때마다 구독하는 방식
	 */
	void RegisterEnemyPayload(ABaseEnemyCharacter* Enemy);

	/**
	 * @brief 적 처치 시 Delegate로 호출되는 함수로 경험치와 보상을 처리한다
	 * @param Payload 적이 보낸 보상 정보 구조체
	 * @details
	 * - 경험치와 보상을 처리하는 것 이외에 PlayerState로 통계 데이터 전송도 담당한다
	 */
	UFUNCTION()
	void OnEnemyKilledHandler(const FEnemyRewardPayload& Payload);

	/** 런 단위로 키를 발급하고 확정된 사망만 지급합니다. */
	void BeginEnemyRewardRun(const FGuid& RunId);
	void EndEnemyRewardRun(const FGuid& RunId);
	uint64 OpenEnemyReward(const FGuid& RunId);
	void DiscardEnemyReward(const FGuid& RunId, uint64 SpawnSequence);
	bool StageEnemyReward(const FEnemyRewardPayload& Payload);
	bool TrySettleEnemyReward(const FEnemyRewardPayload& Payload);
	bool TryClaimEnemyBonus(const FGuid& RunId, uint64 SpawnSequence);

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnChangeExp, float, NewExp, float, MaxExp);
	FOnChangeExp OnChangeExpDelegate;

	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLevelUp, int32, NewLevel);
	FOnLevelUp OnLevelUpDelegate;

	/**
	 * 차감 성공 또는 적 처치 보상·디버그 지급 반영 후 변경된 골드 잔액을 전달합니다.
	 * @note 상점 HandleGoldChanged가 BindCurrency에서 구독합니다.
	 * 재바인딩·Shutdown·NativeDestruct에서 구독을 해제합니다.
	 */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnGoldChanged, int32, Gold);
	FOnGoldChanged OnGoldChanged;

	/**
	 * 잔액을 검증하고 골드를 차감합니다.
	 * @param Amount 차감할 골드. 0도 유효하며 음수는 거부합니다.
	 * @return 음수·잔액 부족·구매 반영 중이면 변경·방송 없이 false, 성공하면 변경된 잔액을 방송하고 true입니다.
	 */
	bool TrySpendGold(int32 Amount);

	/**
	 * 구매 중 차감을 예약하고 CommitPurchase 실패 시 예약 금액을 복구합니다.
	 * @param Amount 0 이상의 비용. 잔액 부족·음수·구매 중 재진입은 콜백 없이 거부합니다.
	 * @param CommitPurchase 동기 지급 콜백. false를 반환하면 아이템·판매 상태도 보존해야 합니다.
	 * @return 지급 확정 성공 여부. 성공한 Gold 통지는 확정 후 방송합니다.
	 * @note 콜백 중 발생한 별도 Gold 보상은 환불 시에도 보존합니다.
	 */
	bool TrySpendGoldForPurchase(int32 Amount, TFunctionRef<bool()> CommitPurchase);

#if !UE_BUILD_SHIPPING
	/** 양수 EXP를 지급하고 임계값 도달 시 최대 한 레벨을 올립니다. */
	bool TryAddDebugExperience(float Amount);

	/** 다음 레벨에 필요한 경험치를 채워 기존 레벨업 알림을 방송합니다. */
	bool TryGrantDebugLevel();

	/** 잔액 범위와 구매 진행 여부를 검증한 뒤 골드를 지급하고 통지합니다. */
	bool TryAddDebugGold(int32 Amount);
#endif

	/** 지정 레벨의 레벨업 필요 경험치를 커브 테이블 또는 기본값에서 조회합니다. */
	float ResolveExpForLevel(int32 InLevel) const;

	/** 경험치 커브 테이블 핸들을 설정하고 현재 레벨 기준 임계치를 갱신합니다. */
	bool SetLevelExpCurve(UCurveTable* CurveTable, FName RowName);

private:
	void RefreshMaxExpForCurrentLevel();
	void ApplyLevelUpIfEligible();
	bool CanApplyEnemyReward(const FEnemyRewardPayload& Payload) const;
	void ApplyEnemyReward(const FEnemyRewardPayload& Payload);

	FGuid EnemyRewardRun;
	uint64 LastSpawnSequence = 0;
	bool bEnemyRewardRunOpen = false;
	TSet<uint64> OpenEnemyRewards;
	TMap<uint64, FEnemyRewardPayload> CommittedEnemyRewards;
	int32 ReservedPurchaseGold = 0;

	struct FPendingEnemyBonus
	{
		int32 Gold = 0;
		TWeakObjectPtr<AEnemyGoldPickup> Pickup;
		bool bMatured = false;
	};
	TMap<uint64, FPendingEnemyBonus> PendingEnemyBonuses;
	bool bOwnsBonusPool = false;

	UPROPERTY(EditDefaultsOnly, Category = "Enemy Reward", meta = (ClampMin = "0"))
	int32 MaxEnemyBonusPickups = 64;

	UPROPERTY(EditDefaultsOnly, Category = "Enemy Reward", meta = (ClampMin = "0.01"))
	float EnemyBonusLifetime = 15.f;

	void OpenEnemyBonus(const FEnemyRewardPayload& Commit);
	void ClearEnemyBonuses();
	void RetryDeferredEnemyRewards();
	bool bRetryingEnemyRewards = false;

#if !UE_BUILD_SHIPPING
	bool bDebugGrantInProgress = false;
#endif
	bool bGoldPurchaseInProgress = false;
	bool bGoldNotificationPending = false;

	UPROPERTY(EditDefaultsOnly, Category = "Experience")
	FCurveTableRowHandle LevelExpCurve;

	UPROPERTY(EditDefaultsOnly, Category = "Experience", meta = (ClampMin = "1.0"))
	float DefaultMaxExpForLevelUp = 6000.f;

	int32 Level = 1;
	float CurrentEXP = 0.f;
	int32 CurrentGold = 0;

	float MaxExpForLevelUp = 6000.f;

public:
	
	// 디버깅 용도
	UFUNCTION(BlueprintCallable, Category = "Experience")
	float GetCurrentEXP() const { return CurrentEXP; }

	UFUNCTION(BlueprintCallable, Category = "Experience")
	int32 GetCurrentGold() const { return CurrentGold; }

	UFUNCTION(BlueprintCallable, Category = "Experience")
	int32 GetCurrentLevel() const { return Level; }

	UFUNCTION(BlueprintCallable, Category = "Experience")
	int32 GetMaxExpForLevelUp() const { return FMath::RoundToInt(MaxExpForLevelUp); }

	float GetMaxExpForLevelUpFloat() const { return MaxExpForLevelUp; }
	bool HasLevelExpCurve() const { return !LevelExpCurve.IsNull(); }
	FName GetLevelExpCurveRowName() const { return LevelExpCurve.RowName; }


};
