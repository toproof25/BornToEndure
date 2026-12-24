/**
 * @file PetCompanionCharacter.h
 * @brief Pet의 데이터 초기화, 생존 상태와 개별 명령 의도를 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/CombatReceiver.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Stat/PetStatTypes.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "AI/Pet/PetCommandPolicy.h"

#include "PetCompanionCharacter.generated.h"

class FWeaponEffectAssetLease;

class USphereComponent;
class UPetCombatComponent;
class UPetStatComponent;
class UPetItemComponent;
class UPetBaseDataAsset;
class UStateTree;
struct FCombatDamageContext;
struct FPresentationCue;


/**
 * @brief Pet의 본체 캐릭터 클래스
 * - Pet이 사용하는 컴포넌트들을 생성하고 캐싱 변수로 보유
 * - DataAsset(UPetBaseData)을 읽어 컴포넌트들을 초기화
 * - 외부에서 컴포넌트에 접근하는 Getter 제공
 */
UCLASS()
class BORNTOENDURE_API APetCompanionCharacter : public ACharacter, public ICombatReceiver
{
	GENERATED_BODY()

public:
	APetCompanionCharacter();

	uint32 GetCombatGeneration() const override { return CombatGeneration; }
	bool IsCombatLifeReady() const override { return IsPetReady() && IsPetAlive(); }
	ECombatSide GetCombatSide() const override { return ECombatSide::PlayerSide; }
	bool TryApplyCombatStatus(const FCombatStatusEffectSpec& Spec, const FCombatDamageContext& Context) override;
	bool TryApplyCombatStatusWithCues(
		const FCombatStatusEffectSpec& Spec,
		const FCombatDamageContext& Context,
		const FPresentationCue* LoopCue,
		const FPresentationCue* TickCue) override;
	bool SupportsCombatStatus() const override { return true; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool SupportsPetCommands() const;

public:

	/** * @brief AI Controller가 타겟 위치를 넘겨줄 때 호출하며 PetCombatComponent의 공격 함수 호출을 위임한 형태 */
	void OnAttack(const FVector& TargetLocation);

	/** * @brief PetManagerComponent가 스폰 직후 오너를 설정할 때 호출 */
	void SetFollowOwner(APawn* PlayerPawn);

	/** 현재 추적하는 Pawn을 반환합니다. 대상이 유효하지 않으면 nullptr를 반환합니다. */
	const APawn* GetFollowPawn() const { return FollowPawn.Get(); }

	/**
	* @brief PetBaseData를 읽어 각 컴포넌트를 초기화한다
	* - StatComponent로 PetBaseData의 Stat을 전달하여 초기화
	*/
	void InitializeFromDataAsset(FName RowName, UPetBaseDataAsset* NewPetBaseData);


	/**
	 * 요청 데이터를 준비합니다. 동일 입력의 재호출은 성공을 재사용합니다.
	 * @param InFollowPawn null이면 데이터만 준비하고 Owner 공급까지 AI 시작을 대기합니다.
	 * @return 필수 데이터와 시작 무기 준비 성공 여부. 실패 시 Manager가 Actor를 회수합니다.
	 */
	bool TryInitializePet(FName RowName, UPetBaseDataAsset* Data, APawn* InFollowPawn, const FGuid& InstanceId,
		TSharedPtr<const FWeaponEffectAssetLease> Lease = nullptr);
	bool IsPetReady() const;
	bool IsPetAlive() const;
	EPetLifeState GetLifeState() const { return LifeState; }

	/** 서버에서 살아 있는 Pet의 HP를 회복하고 실제 회복량을 반환합니다. */
	float Heal(float Amount);

	/** 적·환경 피해의 실제 HP 감소량을 반환합니다. Downed 및 아군 피해는 0입니다. */
	virtual float TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
		AController* EventInstigator, AActor* DamageCauser) override;

	DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnPetHealthChanged, APetCompanionCharacter*, float, float);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPetLifeStateChanged, APetCompanionCharacter*, EPetLifeState);
	FOnPetHealthChanged OnPetHealthChanged;
	FOnPetLifeStateChanged OnPetLifeStateChanged;

	/** 배분된 명령 한 건을 판정하고 해당 순번의 수신 결과를 반환합니다. */
	FPetCommandResult ReceivePetCommand(const FPetCommand& Command);

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandResults, const TArray<FPetCommandResult>&);
	/** 정책 상태에 반영된 수신 및 종결 결과를 동기로 통지합니다. */
	FOnPetCommandResults OnPetCommandResults;

	FGuid GetPetInstanceId() const { return PetInstanceId; }

private:
	UPROPERTY()
	TObjectPtr<class UCombatStatusEffectComponent> StatusEffectComp = nullptr;

	void HandleStatusChanged(FGameplayTag StatusTag, int32 StackCount);
	FGuid StatusMoveSpeedSourceId;

	FGuid PetInstanceId;
	FPetCommandState CommandState;

#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetCommandDispatchTestAccess;
	friend struct FPetP07DirectCommandTestAccess;
	friend struct FPetP08InputTestAccess;
	bool bSupportsPetCommandsForTest = false;
#endif
	TWeakObjectPtr<APawn> FollowPawn;
	bool bPetReady = false;
	bool bInitializing = false;
	bool bEndingPlay = false;

	FDelegateHandle CombatStatChangedHandle;
	FDelegateHandle MovementStatChangedHandle;
	EPetLifeState LifeState = EPetLifeState::Alive;
	bool bDamageInProgress = false;

	void HandlePetStatChanged(EPetStatType StatType, float NewValue);
	void EnterDowned();
	TArray<FPetCommandResult> CommitDownedState();
	void NotifyDowned(const TArray<FPetCommandResult>& Results);
	bool CanWriteCombatHealth(const FCombatDamageContext& Context, AController* EventInstigator,
		AActor* DamageCauser) const override;
	FCombatHitResult CommitCombatHit(float Amount, const FCombatDamageContext& Context,
		const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser) override;
	float InternalTakeRadialDamage(float Damage, const FRadialDamageEvent& Event,
		AController* EventInstigator, AActor* DamageCauser) override;
	uint32 CombatGeneration = 1;
	const FDamageEvent* NotifyingDamageEvent = nullptr;
	FPetCommandEligibility BuildCommandEligibility(const FPetCommand& Command) const;
	bool IsFriendlyDamage(const FCombatDamageContext* Context,
		AController* EventInstigator, AActor* DamageCauser) const;

	// 컴포넌트 캐싱
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pet|Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPetStatComponent> PetStatComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pet|Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPetItemComponent> PetItemComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pet|Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPetCombatComponent> PetCombatComp;

	/**
	 * @brief 적 탐지 충돌체 컴포넌트로 Pet의 공격 범위를 결정함
	 * @note 현재는 사용할 수 있으나 추후에는 다른 방식으로 변경할 예정
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pet|Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> DetectionSphere;

	/**
	 * @brief Pet의 기본 데이터 에셋으로 각종 기본 스탯, 수치를 초기화한다
	 * @note PetBaseDataAsset에서 확장된 DataAsset으로 에디터 Detail에서 적용하여 사용함
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pet|Data", meta = (AllowPrivateAccess = "true", AllowedTypes = "PetBaseDataAsset"))
	TObjectPtr<UPetBaseDataAsset> PetBaseData;

	FName PetRowName;

	/** 
	* @brief StatComponent와 CombatComponent를 연결한다 
	* - 각종 Component의 Delegate Bind 등을 한 곳에서 처리하여 컴포넌트 간의 의존성을 줄이고 유지보수성을 높임
	*/
	void BindComponentDelegates();
	void PreloadOptionalPresentationAssets();

	TSharedPtr<struct FStreamableHandle> PetPresentationLoadHandle;


public:

	// Getter 함수
	UPetStatComponent* GetStatComponent() const { return PetStatComp; }
	UPetItemComponent* GetItemComponent() const { return PetItemComp; }
	UPetCombatComponent* GetCombatComponent() const { return PetCombatComp; }
	UBehaviorTree* GetBehaviorTree() const;
	UStateTree* GetStateTree() const;
	bool UsesStateTreeExecutor() const;
	const FPetCommandState& GetCommandState() const { return CommandState; }
	const UPetBaseDataAsset* GetPetBaseData() const { return PetBaseData.Get(); }

	/** 현재 Recall 실행과 일치하는 이동 결과만 원래 주문에 종결로 반영합니다. */
	void FinishRecall(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration, bool bArrived);

	/** 현재 수동 스킬 실행이 실제 시전 보호 구간(Casting)에 진입했음을 정책에 확정합니다. */
	bool EnterActiveSkillCasting(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration);

	/** 현재 수동 스킬 실행의 완료·실패·취소 결과를 정책에 반영하고 대기/재개 명령을 재검증합니다. */
	void FinishActiveSkillCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
		EPetCommandSignal Signal, EPetCommandReason Reason);

	/** 현재 직접 명령 실행의 정책 단계(Attack/Casting/Interaction/CommittedInteraction) 전이를 확정합니다. */
	bool EnterDirectCommandStage(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
		EPetCommandStage NewStage);

	/** 현재 직접 명령 실행의 완료·실패·취소 결과를 정책에 반영하고 대기/재개 명령을 재검증합니다. */
	void FinishDirectCommand(uint64 OrderSequence, uint64 LifeGeneration, uint64 ActionGeneration,
		EPetCommandKind ExpectedKind, EPetCommandSignal Signal, EPetCommandReason Reason);


	//FText GetPetName() const { return PetBaseData ? PetBaseData->GetPetName() : FText::FromName(NAME_None); }

	/**
	 * @brief BTService_PetRadar에서 Pet의 공격 범위를 가져가 사용한다
	 * @return Pet의 공격 범위
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	float GetAttackRange() const;

	// 디버그 윈도우에서 Pet 이름 표시용 Getter
	FName GetPetRowName() const;
	FGameplayTag GetSpecialtyElementTag() const;
	FText GetPetName() const;
	TSoftObjectPtr<UTexture2D> GetIcon() const;

	const TMap<EPetStatType, float>& GetFinalStats() const;
	const TArray<FItemDataHandle> GetOwnedItemRowHandles() const;
};
