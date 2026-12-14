/**
 * @file PetStatComponent.h
 * @brief Pet의 기본값과 Source별 수정자로 일관된 최종 스탯을 제공합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Interface/PetStatProviderInterface.h"
#include "Stat/PetStatTypes.h"
#include "Delegates/Delegate.h"
#include "PetStatComponent.generated.h"

/** 한 Source의 수정자 교체 요청입니다. 빈 Modifiers는 해당 Source를 제거합니다. */
struct FPetStatSourceUpdate
{
	FGuid SourceId;
	TArray<FStatModifier> Modifiers;
};

/**
 * @brief Pet의 모든 스탯을 관리하는 컴포넌트
 * @details
 * - 기본 스탯 초기화 (PetCompanionCharacter에서 초기화 시 PetBaseDataAsset에서 Stat을 넘겨줌)
 * - Stat 증감 아이템/시너지 modifier 추가/제거
 * - 최종 스탯 계산 및 캐싱
 * - 스탯 변경 시 델리게이트로 외부 알림
 * - IPetStatProviderInterface 인터페이스를 상속받아 오버라이드함. 외부 컴포넌트와 의존성과 결합도를 낮추기 위함
 */
UCLASS(ClassGroup = (Pet), meta = (BlueprintSpawnableComponent))
class BORNTOENDURE_API UPetStatComponent : public UActorComponent, public IPetStatProviderInterface
{
    GENERATED_BODY()

public:
    UPetStatComponent();

    /**
     * @brief IPetStatProviderInterface 함수 오버라이드 구현으로 StatType에 대한 기본 스탯+아이템 스탯을 계산하여 최종 스탯 반환
	 * @param StatType EPetStatType 타입의 스탯 종류 (Attack, Defense, Speed 등)
     * @return Pet의 기본 스탯 + 아이템 스탯이 모두 적용된 최종 스탯 값
     */
    virtual float GetFinalStat(EPetStatType StatType) const override;

    /**
     * @brief 초기 기본 스탯을 초기화 하는 함수
     * @param 초기화할 기본 스탯이 저장된 FPetBaseStatSheet 구조체
	 * @details
     * - APetCompanionCharacter::BeginPlay에서 DataAsset의 BaseStats를 주입하여 1회 초기화
     */
    void InitializeBaseStats(const FPetBaseStatSheet& BaseStatSheet);

    /**
     * @brief 스탯이 변경될 때 마다 방송하는 Delegate
     * @param Delegate 타입 함수
     * @param 번경된 Stat에 대한 EPetStatType
     * @param 최종 변경된 Stat 값
     * @details
     * - PetCombatComponent에서는 해당 Delegate를 구독한 후, 공격 속도가 바뀔 때 공격 Timer를 재설정
     * - 추후 UI 등에서 사용할 수 있도록 구현
     */
    DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStatChanged, EPetStatType, float /*NewValue*/);
    FOnStatChanged OnStatChanged;

protected:
    virtual void BeginPlay() override;

public:

    UPROPERTY()
    TMap<EPetStatType, float> BaseStats;

    /**
     * @brief 최종 Stat 계산값을 캐싱해두는 멤버 변수
     * @details
     * - mutable: const 함수인 GetFinalStat에서도 Stat 캐시를 업데이트할 수 있도록 적용
     */
    mutable TMap<EPetStatType, float> CachedFinalStats;
    mutable bool bCacheDirty = true;

    /**
     * @brief 특정 Stat에 대한 최종값을 재계산하여 캐싱하는 함수
	 * @param StatType 계산하고자 하는 Stat에 대한 EPetStatType
     * @details
     * - CachedFinalStats에서 해당 StatType을 제거한 후 재연산하고, GetFinalStat에서 다시 캐싱이 된다
     */
    void RecalculateStat(EPetStatType StatType);
    void InvalidateCache();


	/**
	 * 동일 Source를 배치 교체하고 완성된 캐시를 저장한 뒤 변경 스탯만 통지합니다.
	 * @param SourceId 유효한 출처 GUID. 기존 Source의 부여 순서는 유지합니다.
	 * @param Modifiers 유한 값과 유효 enum을 가진 수정자. 빈 목록이면 Source를 제거합니다.
	 * @note 무효 입력·통지 중 재진입은 변경 없이 거부합니다. 입력이 내부 배열을 참조해도 복사 후 반영합니다.
	 */
	void ReplaceModifiersForSource(const FGuid& SourceId, TConstArrayView<FStatModifier> Modifiers);
	void RemoveModifiersForSource(const FGuid& SourceId);

	/** @return 유한 값과 유효한 스탯·연산 enum을 가진 수정자인지 여부입니다. */
	static bool IsValidStatModifier(const FStatModifier& Modifier);

	/**
	 * 여러 Source와 최종 캐시를 통지 없이 함께 반영합니다.
	 * @param Updates 각 Source의 최종 수정자. 비어 있으면 해당 Source를 제거합니다.
	 * @param OrderedSynergySources 낮은 우선순위부터 정렬한 최종 시너지 Source 목록입니다.
	 * @param OutChangedStats 성공 시 통지할 변경값입니다. 실패 시 비어 있습니다.
	 * @param bEndPlayCleanup 종료 중에는 기존 시너지 Source의 제거만 허용합니다.
	 * @return 배치 검증과 반영에 성공했는지 여부입니다.
	 */
	bool ApplyModifierBatch(TConstArrayView<FPetStatSourceUpdate> Updates,
		TConstArrayView<FGuid> OrderedSynergySources, TMap<EPetStatType, float>& OutChangedStats,
		bool bEndPlayCleanup = false);

	/** 인벤토리와 시너지 상태 확정 후 배치의 최종 변경값을 방송합니다. */
	void BroadcastStatChanges(const TMap<EPetStatType, float>& Changes);

	const TArray<FStatModifier>& GetStatModifiers() const { return ActiveStatModifiers; }
	bool IsApplyingModifiers() const { return bStatMutationInProgress; }
	/** @return 개별 조회·캐시 구성 이력과 무관하게 모든 유효 스탯을 포함하는 snapshot입니다. */
	TMap<EPetStatType, float> BuildFinalStatSnapshot() const;
	const TMap<EPetStatType, float>& GetFinalStats() const;

	/** 초기 HP를 설정합니다. 같은 인스턴스의 재호출은 HP를 복구하지 않습니다. */
	void InitializeHealthFromBase();
	/** 스탯 변경 통지 중에는 HP 쓰기를 차단합니다. */
	bool CanWriteHealth() const { return bHealthInitialized && !bStatMutationInProgress; }

	/** 최대 HP까지 회복하고 실제 증가량을 반환합니다. */
	float ApplyHealthHealing(float Amount);
	float GetCurrentHealth() const { return CurrentHealth; }

private:
	friend class APetCompanionCharacter;

	/** 검증된 피해를 적용하고 실제 감소량을 반환합니다. 생명 상태 통지는 Pet이 담당합니다. */
	float ApplyHealthDamage(float ResolvedDamage);
	float CurrentHealth = 0.f;
	bool bHealthInitialized = false;

	TArray<FStatModifier> ActiveStatModifiers;
	TArray<FGuid> SynergySourceOrder;
	bool bStatMutationInProgress = false;
};
