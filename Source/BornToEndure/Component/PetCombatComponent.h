/**
 * @file PetCombatComponent.h
 * @brief 펫의 무기 및 액티브 스킬 준비와 전투 수명을 정의합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Delegates/Delegate.h"
#include "Data/PetWeaponItemDataAsset.h"
#include "Stat/PetStatTypes.h"
#include "GameplayTagContainer.h"
#include "Data/CombatTypes.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"

#include "PetCombatComponent.generated.h"

class ABaseWeapon;
class UArrowComponent;
class ABaseProjectile; 
class IPetStatProviderInterface;
class IPetItemProviderInterface;

class UPetActiveSkillDataAsset;
class APetSkillHealingAreaActor;
class FPetActiveSkillAssetPreloader;

struct FPetActiveSkillDebugInfo
{
	FName DefaultSkillId = NAME_None;
	FName SkillId = NAME_None;
	FName SourceId = NAME_None;
	FName CastingSkillId = NAME_None;
	FText DisplayName;
	float RangeCm = 0.f;
	float RadiusCm = 0.f;
	float CooldownSeconds = 0.f;
	float CooldownRemaining = 0.f;
	float CastRemaining = 0.f;
	bool bLoading = false;
	bool bLoadFailed = false;
	bool bHealingAreaActive = false;
	bool bGuaranteesHitEffects = false;
	bool bCanUseAgainstCurrentTarget = false;
	TArray<TPair<FName, float>> TimedEffects;
};


/**
 * @brief Pet의 전투(공격)를 담당하는 컴포넌트
 * @details
 * - StatProvider, ItemProvider 인터페이스로만 통신하며 외부 컴포넌트를 직접 참조하지 않음
 * - 공격 타이머를 관리하며 EndPlay에서 반드시 정리하여 댕글링 참조 크래시 방지
 */
UCLASS(ClassGroup = (Pet), meta = (BlueprintSpawnableComponent))
class BORNTOENDURE_API UPetCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPetCombatComponent();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:

	/** * @brief Delegate 시그니처 선언으로, 공격 시 사운드와 나이아가라 스폰 호출 */
	DECLARE_DELEGATE_TwoParams(FSpawnSoundAtLocation, FName, FVector);
	FSpawnSoundAtLocation SoundDelegate;

	DECLARE_DELEGATE_TwoParams(FSpawnNiagaraAtLocation, FName, FVector);
	FSpawnNiagaraAtLocation NiagaraDelegate;

	/** * @brief UWeaponPoolSubsystem에서 사용할 풀 크기를 설정하는 변수 */
	UPROPERTY(EditAnywhere, Category = "Weapon")
	int32 WeaponPoolSize;

	/** * @brief 사운드와 나이아가라 애셋을 참조하는 변수 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Effect|Sound", meta = (AllowedTypes = "SoundDataAsset"))
	FPrimaryAssetId AttackSoundId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Effect|Niagara", meta = (AllowedTypes = "NiagaraDataAsset"))
	FPrimaryAssetId AttackNiagaraId;

	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	TSubclassOf<AActor> DefaultWeaponClass;

	UPROPERTY()
	TObjectPtr<ABaseWeapon> DefaultWeaponClassTest;

	void InitializeDefaultWeapon(const FWeaponItemDataRow& WeaponItemDataRow);
	/** 새 무기를 준비한 뒤 확정하며, 준비 실패 시 기존 장비를 보존합니다. */
	bool TryInitializeDefaultWeapon(const FWeaponItemDataRow& WeaponItemDataRow);
	/** 반복 호출할 수 있는 종료 처리입니다. 공격, 무기, Provider를 정리합니다. */
	void ShutdownCombat();
	/**
	 * 기존 무기를 보존한 채 초기화·부착까지 준비합니다.
	 * @return 확정 전까지 이 컴포넌트가 보관하는 후보 Actor. 실패 시 후보를 회수하고 nullptr입니다.
	 */
	ABaseWeapon* PrepareWeapon(const FWeaponItemDataRow& Row,
		TSharedPtr<const FWeaponEffectAssetLease> Lease = nullptr);
	/** PrepareWeapon에서 받은 Actor만 확정합니다. 호출 전에 소유 목록을 일관된 상태로 반영해야 합니다. */
	void CommitPreparedWeapon(ABaseWeapon* PreparedWeaponActor);
	/** 준비 중인 후보가 일치할 때만 회수하여 현재 무기를 보존합니다. */
	void DiscardPreparedWeapon(ABaseWeapon* PreparedWeaponActor);
	void UnequipWeapon();

	/**
	 * @brief StatProvider와 ItemProvider를 설정하는 함수
	 * @details
	 * - StatComponent와 ItemComponent를 직접 참조하지 않고 Interface로 통신하기 위함
	 * - Setter 함수로 UPetCompanionCharacter::BeginPlay에서 호출
	 * - UInterface를 UPROPERTY로 저장하려면 TScriptInterface가 필요
	 * @param InStatProvider StatProvider 인터페이스 참조
	 * @param InItemProvider ItemProvider 인터페이스 참조
	 */
	void SetProviders(TScriptInterface<IPetStatProviderInterface> InStatProvider,
					  TScriptInterface<IPetItemProviderInterface> InItemProvider);



	/** 스킬 자원은 비동기로 준비하며 전투 종료 시 요청을 취소합니다. */
	void InitializeActiveSkill(TSoftObjectPtr<UPetActiveSkillDataAsset> Skill);
	void SetActiveSkillOverride(TSoftObjectPtr<UPetActiveSkillDataAsset> Skill, FName SourceId);
	bool CanUseActiveSkill(const FCombatTargetRef& Target) const;
	bool TryUseActiveSkill(const FCombatTargetRef& Target);
	void CancelActiveSkill();
	void ClearActiveSkillEffects();
	float GetActiveSkillCooldownRemaining() const;
	FName GetDefaultActiveSkillId() const;
	FPetActiveSkillDebugInfo GetActiveSkillDebugInfo() const;

	void StartAttack();
	void StopAttack();
	void OnAttack(const FVector& TargetVector);

	/**
	 * @brief 공격 속도 변경 시 Timer 반복 시간을 갱신한다
	 * @details 
	 * - PetStatComponent::OnStatChanged 델리게이트에 바인딩한다
	 * - PetCompanionCharacter::BeginPlay에서 바인딩한다
	 */
	void OnStatChanged(EPetStatType StatType, float NewValue);

private:

	void CompleteActiveSkillCast(uint32 ExpectedGeneration);
	void RefreshActiveSkillLoad();
	void ExpireTimedSkillEffect(FName SkillId, FGuid SourceId);
	bool HasGuaranteedHitEffects() const;
	bool EvaluateActiveSkillUse(const FCombatTargetRef& Target, bool bLogChecks) const;
	bool IsActiveSkillTargetEligible(const UPetActiveSkillDataAsset& Skill, const FCombatTargetRef& Target,
		bool bLogChecks = true) const;

	struct FActiveSkillCast
	{
		TSharedPtr<const FPetActiveSkillAssetLease> AssetLease;
		TWeakObjectPtr<UPetActiveSkillDataAsset> Skill;
		FCombatTargetRef Target;
		FCombatAttackSpec AttackSpec;
	};

	struct FTimedSkillEffect
	{
		FName SkillId;
		FGuid SourceId;
		double ExpiresAt = 0.0;
		bool bGuaranteesHitEffects = false;
		FTimerHandle Timer;
	};

	double ActiveSkillReadyAt = 0.0;
	FTimerHandle ActiveSkillCastTimer;
	uint32 ActiveSkillCastGeneration = 0;
	TOptional<FActiveSkillCast> ActiveSkillCast;
	TSoftObjectPtr<UPetActiveSkillDataAsset> DefaultActiveSkill;
	FName DefaultActiveSkillId = NAME_None;
	TSoftObjectPtr<UPetActiveSkillDataAsset> ActiveSkillOverride;
	FName ActiveSkillOverrideSource = NAME_None;
	FName EffectiveActiveSkillSource = NAME_None;
	TSharedPtr<const FPetActiveSkillAssetLease> EffectiveActiveSkillLease;
	uint32 ActiveSkillLoadGeneration = 0;
	TSharedPtr<FPetActiveSkillAssetPreloader> ActiveSkillLoadRequest;
	bool bActiveSkillLoadFailed = false;
	TWeakObjectPtr<APetSkillHealingAreaActor> ActiveHealingArea;
	TArray<FTimedSkillEffect> ActiveTimedSkillEffects;

	UPROPERTY(Transient)
	TObjectPtr<UPetActiveSkillDataAsset> EffectiveActiveSkill = nullptr;

	//void OnAttackSound(const FVector& SpawnLocation) const;
	//void OnAttackNiagara(const FVector& SpawnLocation) const;

	/** * @brief 발사체 풀을 초기화하는 함수 */
	//void InitializeWeaponPool();

	UPROPERTY()
	TScriptInterface<IPetStatProviderInterface> StatProvider;

	UPROPERTY()
	TScriptInterface<IPetItemProviderInterface> ItemProvider;

	FTimerHandle AttackTimerHandle;
	bool bIsAttacking = false;
	bool bShuttingDown = false;

	UPROPERTY(Transient)
	TObjectPtr<ABaseWeapon> PreparedWeapon;
	FVector CurrentTargetLocation = FVector::ZeroVector;

	/**
	 * @brief 공격 속도에 따라 Timer에 의해 반복적으로 실행되는 함수
	 * @details
	 * - Target이 지정되면 StartAttack -> RefreshAttackTimer로 호출되며 공격 속도에 따라 ExecuteAttack 함수 반복 실행을 설정
	 * - BuildAttackInfo에서 공격 정보를 가져온 후 SpawnWeapons로 넘겨주며 공격을 실행
	 */
	void ExecuteAttack();
	void RefreshAttackTimer();

	/**
	 * @brief 모든 스탯과 아이템을 조합하여 최종 공격 정보를 가진 FPetAttackInfo 구조체를 생성함
	 * @return 최종 공격 정보가 담긴 FPetAttackInfo 구조체
	 */
	FPetAttackInfo BuildAttackInfo() const;

	/**
	 * @brief 공격 정보와 위치를 바탕으로 발사체를 스폰하는 함수
	 * @param AttackInfo 최종 공격 정보가 담긴 FPetAttackInfo 구조체로 이를 바탕으로 공격 액터를 생성 및 스폰
	 * @param TargetLocation 공격의 최종 목적지 위치
	 */
	void SpawnWeapons(const FPetAttackInfo& AttackInfo, const FVector& TargetLocation);

	/**
	 * @brief 발사체 패턴에 따른 방향 벡터 배열을 계산한다.
	 * - 단발, 점사, 나선 등 패턴에 따른 각 발사체가 나아갈 방향을 의미함
	 */
	//TArray<FVector> CalculateWeaponDirections(
	//	EWeaponPattern Pattern,
	//	int32 Count,
	//	const FVector& Origin,
	//	const FVector& TargetLocation) const;


public:

	/** 현재 월드의 준비된 적이며 피해 허용·최종 2D 사거리 안에 있는지 검사합니다. */
	bool IsValidAttackTarget(AActor* Target) const;
	void SetAttackTarget(AActor* NewTarget);
	void ClearAttackTarget();
	AActor* GetCurrentTarget() const { return CurrentTarget.Get(); }

private:

	TWeakObjectPtr<AActor> CurrentTarget;

};
