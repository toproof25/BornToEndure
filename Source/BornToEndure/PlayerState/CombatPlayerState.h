/**
 * @file CombatPlayerState.h
 * @brief 플레이어가 전투 중 기록한 Pet 인스턴스별 피해·처치·출처별 통계와 경험치를 관리하는 PlayerState 클래스입니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "Data/CombatStatisticsTypes.h"
#include "Data/GameTypes.h"
#include "CombatPlayerState.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogCombatPlayerState, Log, All);

class UPlayerExperienceComponent;

/**
 * @brief 전투 중 발생하는 Pet 인스턴스(GUID)별 피해·처치·출처별 통계를 집계하는 PlayerState 클래스
 */
UCLASS()
class BORNTOENDURE_API ACombatPlayerState : public APlayerState
{
	GENERATED_BODY()
	
public:
	ACombatPlayerState();

	/**
	 * @brief 레거시 호환용 Pet 행별(FName) 누적 피해 맵입니다.
	 */
	TMap<FName, float> PetDamageStats;

	/**
	 * @brief 레거시 행별 데미지 통계를 업데이트하는 함수입니다.
	 */
	void UpdateDamageStats(FName KillerPetName, const FPetDamageMap& PetDamageMap, float TotalDamageReceiced);

	/**
	 * @brief 적 처치 보상 페이로드로부터 Pet 인스턴스(GUID)별 총 피해·처치 수·세부 출처별 피해와 레거시 통계를 함께 기록합니다.
	 */
	void RecordEnemyRewardStats(const FEnemyRewardPayload& Payload);

	/**
	 * @brief 현재 런에 누적된 모든 전투 통계를 초기화합니다.
	 */
	void ResetCombatStats();

	UPlayerExperienceComponent* GetPlayerExperienceComponent() const { return PlayerExperienceComponent; }

	/** 레거시 행별 피해 통계 조회용 Getter입니다. */
	const TMap<FName, float>& GetPetDamageStats() const { return PetDamageStats; }

	/** Pet 인스턴스(GUID)별 세부 전투 통계 맵을 반환합니다. */
	const TMap<FGuid, FPetInstanceCombatStats>& GetPetInstanceCombatStats() const { return PetInstanceCombatStats; }

	/** 특정 Pet 인스턴스(GUID)의 전투 통계를 조회합니다. 없으면 nullptr입니다. */
	const FPetInstanceCombatStats* FindPetInstanceCombatStats(const FGuid& PetInstanceId) const
	{
		return PetInstanceCombatStats.Find(PetInstanceId);
	}

	/** 총 피해 내림차순(동률 시 처치 수·순번 순)으로 정렬된 Pet 인스턴스별 통계 목록을 반환합니다. */
	TArray<FPetInstanceCombatStats> GetSortedPetInstanceCombatStats() const;

	/** 전체 Pet 인스턴스의 합산 피해를 반환합니다. */
	float GetTotalRunDamage() const;

	/** 전체 Pet 인스턴스의 합산 처치 수를 반환합니다. */
	int32 GetTotalRunKills() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Experience", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerExperienceComponent> PlayerExperienceComponent;

	/** Pet 인스턴스(GUID)별 세부 전투 통계 저장소입니다. */
	TMap<FGuid, FPetInstanceCombatStats> PetInstanceCombatStats;

	/** 동일 종(PetRowName)에 부여된 다음 1-based 순번 카운터입니다. */
	TMap<FName, int32> PetRowOrdinalCounters;
};
