/**
* @file BaseEnemyCharacter.h
* @brief 풀에서 활성화되는 적의 피격과 사망 보상 계약을 정의합니다.
* 
* - Poolable 인터페이스 기반 활성화/비활성화
* - DataTable 기반 스탯 초기화
* - 공격 범위 Overlap 감지
* - 피격/사망 처리 및 보상 Delegate 방송
*/

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/CombatReceiver.h"
#include "Interface/Poolable.h"
#include "Data/GameTypes.h"
#include "Data/DataTableRow/EnemyDataRow.h"
#include "Data/CombatTypes.h"

#include "BaseEnemyCharacter.generated.h"

class UBoxComponent;
class APlayerCharacter;
class UBehaviorTree;
class ABaseEnemyCharacter;
class UPrimitiveComponent;
class UElementCombatComponent;
class UEnemyDataAsset;
class UStaticMeshComponent;
class USceneComponent;
struct FWaveDifficultyValues;
struct FEnemyPreparedValues;
struct FStreamableHandle;
struct FCombatStatusEffectSpec;
struct FPresentationCue;

DECLARE_LOG_CATEGORY_EXTERN(LogBaseEnemyCharacter, Log, All);

/** 적이 비활성화 될 때 호출 (아직 사용 구독 x) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnEnemyDeactivated, ABaseEnemyCharacter*, Enemy);

/** 보상 지급 여부와 무관하게 해당 활성화 세대의 사망 확정 시 방송합니다. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEnemyDeathConfirmed, ABaseEnemyCharacter*, uint32 /*DeathGeneration*/);

/** Niagara, Sound 재생 Delegate */
DECLARE_DELEGATE_TwoParams(FOnEnemyHitSound, FName, FVector);
DECLARE_DELEGATE_TwoParams(FOnEnemyHitNiagara, FName, FVector);

UCLASS()
class BORNTOENDURE_API ABaseEnemyCharacter : public ACharacter, public IPoolable, public ICombatReceiver
{
    GENERATED_BODY()

public:
    ABaseEnemyCharacter();

	/**
	 * @brief EnemyDataTable에서 가져온 데이터를 기반으로 적 초기화
	 * @param EnemyData EnemyDataRow 구조체로 DataTable에서 가져온 적 데이터
	 */
	void InitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues);
    
    /**
     * @brief Pool System에서 활성화, 비활성화 호출 함수로 IPoolable Interface에서 선언되며, 오버라이드하여 사용
     */
    virtual void ActivateActor_Implementation() override;
    virtual void DeactivateActor_Implementation() override;

    virtual float TakeDamage(
        float DamageAmount,
        struct FDamageEvent const& DamageEvent,
        AController* EventInstigator,
        AActor* DamageCauser
    ) override;


	/** 초기화 성공 후에도 MarkEnemyCombatReady 전까지 피격·공격을 허용하지 않습니다. */
	bool TryInitializeEnemy(const FEnemyDataRow& EnemyData, const FWaveDifficultyValues& DifficultyValues);
	/** @return 데이터·활성 상태가 유효하여 충돌과 AI 시작을 허용했는지 여부입니다. */
	bool MarkEnemyCombatReady();

	/** 준비된 웨이브 스탯과 외형을 현재 풀 수명에 적용합니다. */
	bool TryInitializePreparedEnemy(const FPrimaryAssetId& DefinitionId, const FEnemyPreparedValues& Values,
		const TSharedPtr<FStreamableHandle>& AssetLease, int32 BonusSeed = 0);

	bool RegisterPreparedReward(class UPlayerExperienceComponent& Experience, const FGuid& RunId);
	bool IsActiveEnemyGeneration(uint32 Generation) const { return bEnemyActive && Generation != 0 && Generation == ActivationGeneration; }
	bool UsesPreparedPursuit() const { return PreparedAssetLease.IsValid(); }
	bool IsCombatReady() const { return bEnemyActive && bCombatDataReady && !bDeathHandled && CurrentHealth > 0.f; }
	uint32 GetActivationGeneration() const { return ActivationGeneration; }
	uint32 GetCombatGeneration() const override { return ActivationGeneration; }
	bool IsCombatLifeReady() const override { return IsCombatReady(); }
	ECombatSide GetCombatSide() const override { return ECombatSide::Enemy; }
	bool WasCombatGenerationKilled(uint32 Generation) const override { return WasGenerationKilled(Generation); }
	bool TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context) override;
	bool TryApplyCombatStatusWithCues(
		const FCombatStatusEffectSpec& Spec,
		const FCombatDamageContext& Context,
		const FPresentationCue* LoopCue,
		const FPresentationCue* TickCue) override;
	bool SupportsCombatStatus() const override { return true; }

#if WITH_EDITOR
	/** 지면 좌표에 일반 피격 경로를 쓰는 체력 99,999의 수동 시험 적을 생성합니다. */
	static ABaseEnemyCharacter* SpawnManualDebugTarget(UWorld& World, const FVector& GroundLocation);
	float GetManualDebugTargetHealth() const { return CurrentHealth; }
	uint32 GetManualDebugTargetHitCount() const { return ManualDebugTargetHitCount; }
#endif
	/** 지정한 활성화 세대가 확정 처치로 종료되었는지 반환합니다. */
	bool WasGenerationKilled(uint32 ExpectedGeneration) const { return ExpectedGeneration != 0 && LastKilledGeneration == ExpectedGeneration; }

	/** 보상 지급 여부와 무관하게 해당 활성화 세대의 확정 사망을 알리는 네이티브 Delegate입니다. */
	FOnEnemyDeathConfirmed OnEnemyDeathConfirmed;

	/** 현재 세대에서 중복 또는 재진입 없이 새 공격 ID를 수신할 수 있는지 확인합니다. */
	bool CanAcceptCombatHit(const FCombatTargetRef& Target, const FGuid& AttackId) const;

	/** 무기에서 발동이 확정된 상태 정의를 전달합니다. */
	bool TryApplyWeaponStatus(const FCombatStatusEffectSpec& EffectSpec, const FCombatDamageContext& Context);

	/** Data Asset의 상태 정의를 현재 활성 세대에 적용합니다. */
	bool TryApplyStatusEffects(
		const FCombatStatusEffectSpec& EffectSpec,
		const FCombatDamageContext& Context,
		const FPresentationCue* LoopCue = nullptr,
		const FPresentationCue* TickCue = nullptr);

    void SetOwningSpawner(AActor* Spawner) { OwningSpawner = Spawner; }

    /**
     * @brief 적이 제거될 때 방송하는 Delegate로 아래 Delegate 사용중 (추후 제거하거나 재사용 검토)
     */
    UPROPERTY(BlueprintAssignable, Category = "Combat")
    FOnEnemyDeactivated OnEnemyDeactivated;

    /**
     * @brief 적 사망 시 방송하는 Delegate로 경험치, 보상에 대한 FEnemyRewardPayload 구조체를 전달한다
     * @note Player가 같은 Delegate를 구독한다
     */
    UPROPERTY(BlueprintAssignable, Category = "Events")
    FOnEnemyKilled OnEnemyKilled;

	/**
	 * @brief 적 사망 시 전달할 보상&킬데이터 정보 구조체로 GameTypes.h에서 정의된다
	 * - 경험치, 골드 보상 (스포너에서 정의)
	 * - Pet별 가한 데미지 정보 (킬에 기여한 펫이 있을 경우)
	 */
	FEnemyRewardPayload EnemyRewardPayload;
    void ResetRewardPayload() { EnemyRewardPayload.Reset(); }

	UBehaviorTree* GetEnemyBehaviorTree() {	return BehaviorTreeAsset; }

	/** 정적/도형 메시 외형 컴포넌트를 반환합니다. */
	UStaticMeshComponent* GetStaticPresentationMesh() const { return StaticPresentationMesh.Get(); }

	/** 현재 활성 외형(스켈레탈 또는 정적 메시)에 대응하는 부착 기준 컴포넌트를 반환합니다. */
	USceneComponent* GetActivePresentationComponent() const;

#if WITH_DEV_AUTOMATION_TESTS
	void ApplyPresentationForTest(const UEnemyDataAsset& Definition, bool bIsSwift)
	{
		CurrentEnemyDataAsset = const_cast<UEnemyDataAsset*>(&Definition);
		ApplyPresentationFromDataAsset(Definition, true, bIsSwift);
	}
#endif





protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void OnAttackBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult
	);


    UFUNCTION()
	void OnAttackEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stats")
    float MaxHealth = 100.f;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
    float CurrentHealth = 100.f;

    UPROPERTY(EditAnywhere, Category = "Stats")
    float MoveSpeed = 300.f;

    UPROPERTY(EditAnywhere, Category = "Effects")
    FPrimaryAssetId HitEnemySoundId;

	UPROPERTY(EditAnywhere, Category = "Effects")
	FPrimaryAssetId HitEnemyNiagaraId;

#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetAIEnemyTestAccess;
	friend struct FCombatContractTestAccess;
	friend struct FEnemyLifecycleTestAccess;
#endif

private:
	friend class UObjectPoolSubsystem;
	bool IsPoolTransitionBlocked() const { return IsCombatHitInProgress() || bPoolTransitionInProgress; }
	bool DeferPoolReturn();

	bool CanWriteCombatHealth(const FCombatDamageContext& Context, AController* EventInstigator,
		AActor* DamageCauser) const override;
	FCombatHitResult CommitCombatHit(float Amount, const FCombatDamageContext& Context,
		const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser) override;
	void FinishCombatHit(const FCombatHitResult& Hit) override;
	float InternalTakeRadialDamage(float Damage, const FRadialDamageEvent& Event,
		AController* EventInstigator, AActor* DamageCauser) override;

	UPROPERTY()
	TObjectPtr<class UCombatStatusEffectComponent> StatusEffectComp = nullptr;

	/** 현재 활성 세대의 행에서 준비한 기본 방어력입니다. */
	float BaseDefense = 0.f;

	void HandleStatusChanged(FGameplayTag StatusTag, int32 StackCount);
	void UpdateStunState();


	double GetCombatDefense() const;

	uint32 ActivationGeneration = 0;
	uint32 LastKilledGeneration = 0;
	bool bEnemyActive = false;
	bool bCombatDataReady = false;
	bool bEnemyDataInitialized = false;
	bool bDeathHandled = false;
	bool bPoolTransitionInProgress = false;
	uint32 DeferredPoolReturnGeneration = 0;
	const FDamageEvent* NotifyingDamageEvent = nullptr;

#if WITH_EDITOR
	bool bManualDebugTarget = false;
	uint32 ManualDebugTargetHitCount = 0;
#endif

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Combat", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UElementCombatComponent> ElementCombatComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Combat", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> AttackRangeCollision;

	/** 정적/기본 도형 메시 기반 적 외형을 표시하는 컴포넌트입니다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Presentation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> StaticPresentationMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|AI", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBehaviorTree> BehaviorTreeAsset;

    TWeakObjectPtr<AActor> OwningSpawner;
    FOnEnemyHitSound OnEnemyHitSound;
    FOnEnemyHitNiagara OnEnemyHitNiagara;

    FTimerHandle AttackTimerHandle;
	bool bCanAttack = true;
	bool bStunned = false;
	float AttackCooldown = 3.0f; 



	TObjectPtr<UEnemyDataAsset> CurrentEnemyDataAsset = nullptr;
	TSharedPtr<FStreamableHandle> PreparedAssetLease;
	TWeakObjectPtr<class UPlayerExperienceComponent> PreparedRewardRecipient;
	float PreparedBonusGoldChance = 0.f;
	int32 PreparedBonusGoldAmount = 0;
	int32 PreparedBonusSeed = 0;
	bool bPreparedSwift = false;
	TWeakObjectPtr<class UNiagaraComponent> PreparedSwiftAura;
	void DiscardPreparedReward();
	FTimerHandle PreparedPursuitTimer;
	TWeakObjectPtr<APawn> PursuitGoal;
	float PreparedWalkReferenceSpeed = 0.f;
	float PreparedContactDamage = 10.f;
	float PreparedContactReach = 12.f;
	float EffectiveContactInterval = 0.f;
	double ContactDeadline = 0.0;
	double SuspendedContactFraction = 0.0;
	FGameplayTag PreparedContactElement;
	void ApplyPresentationFromDataAsset(const UEnemyDataAsset& Definition, bool bApplyPreparedAnimation, bool bIsSwift);
	void ResetStaticPresentationMesh();
	void ReleasePreparedPresentation();
	void SchedulePreparedPursuit();
	void UpdatePreparedPursuit();
	void StopPreparedPursuit();
	void SchedulePreparedContact(float MinimumDelay);
	void RefreshPreparedContactRate();
	void EvaluatePreparedContact();
	bool IsWithinPreparedContact(const ACharacter& Target) const;

	void DelegateBindng();
	void DelegateUnbinding();

	/** 공격 범위 안의 유효한 Player·Pet 중 최근접 대상을 반환합니다. */
	AActor* FindNearestAttackTarget() const;
	void TryAttackNearestTarget();

    void ResetAttack();

};
