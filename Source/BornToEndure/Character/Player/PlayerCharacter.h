// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file PlayerCharacter.h
 * @brief 플레이어의 입력과 컴포넌트 및 본 게임 진입 시 스타트 Pet 초기화를 담당합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Combat/CombatReceiver.h"

// Enhanced Input 관련 헤더 포함
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"

// Camera 관련 헤더 포함
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"


#include "PlayerCharacter.generated.h"

class UInputAction;
class UInputComponent;

// 각종 캐릭터 관련 액터 컴포넌트 전방 선언
class UStatComponent;
class UInteractionComponent;
class ABaseWeapon;
class USpringArmComponent;
class UCameraComponent;
class UPetManagerComponent;
class UPlayerHealthComponent;

UCLASS()
class BORNTOENDURE_API APlayerCharacter : public ACharacter, public ICombatReceiver
{
	GENERATED_BODY()

public:
	APlayerCharacter();

	uint32 GetCombatGeneration() const override { return CombatGeneration; }
	bool IsCombatLifeReady() const override;
	ECombatSide GetCombatSide() const override { return ECombatSide::PlayerSide; }
	bool WasCombatGenerationKilled(uint32 Generation) const override;

	virtual float TakeDamage(
		float DamageAmount,
		struct FDamageEvent const& DamageEvent,
		AController* EventInstigator,
		AActor* DamageCauser) override;


protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PossessedBy(AController* NewController) override;

public:
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;


protected:

	/** * @brief 카메라를 뒤에 위치시키는 Spring Arm 컴포넌트. 카메라가 캐릭터를 따라 움직이도록 설정 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite)
	TObjectPtr<USpringArmComponent> SpringArmComp;
	
	/** * @brief 카메라를 가리키는 컴포넌트 */
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite)
	TObjectPtr<UCameraComponent> CameraComp;


	/** * @brief WASD의 상하좌우 이동을 처리) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> MoveAction;

	/** * @brief Shift의 달리기를 처리) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> SprintAction;

	/** * @brief Mouse XY 회전에 카메라 Yaw, Pitch 회전을 처리 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> LookUpAction;

	/** * @brief Space bar를 이용한 Jump 처리) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> JumpAction;

	/** * @brief F를 이용한 상호작용 처리 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> InteractionAction;

	/** * @brief 마우스 좌클릭을 이용한 상호작용 처리 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> ClickLeftAction;

	/** * @brief Tab을 눌러 디테일창 활성화/비활성화 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputAction> PetDetailOpenAction;

	/** * @brief Pet 슬롯 선택 및 전술·Focus·직접 명령 Enhanced Input 액션 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSelect1Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSelect2Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSelect3Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSelect4Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSelectAllAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetFollowAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetFreeAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetGuardAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetStopAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetAutoSkillAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetSetFocusAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetClearFocusAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetAttackAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetRecallAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetUseSkillAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input|Pet")
	TObjectPtr<UInputAction> PetResetAction;

private:
	bool CanWriteCombatHealth(const FCombatDamageContext& Context, AController* EventInstigator,
		AActor* DamageCauser) const override;
	FCombatHitResult CommitCombatHit(float Amount, const FCombatDamageContext& Context,
		const FDamageEvent& Event, AController* EventInstigator, AActor* DamageCauser) override;
	uint32 CombatGeneration = 1;
	uint32 LastKilledCombatGeneration = 0;

#if WITH_EDITOR
	friend class FPetAITestAssetBuilder;
#endif
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetP08InputTestAccess;
#endif

	/** 플레이어 준비가 끝나면 이 맵에 예약된 스타트 Pet을 한 번 추가합니다. */
	void TrySpawnStarterPet();

	UFUNCTION()
	void Moving(const FInputActionValue& Value);
	UFUNCTION()
	void Sprint(const FInputActionValue& Value);

	UFUNCTION()
	void Jumping(const FInputActionValue& Value);
	UFUNCTION()
	void JumpingStop(const FInputActionValue& Value);

	UFUNCTION()
	void TurnAndLookUp(const FInputActionValue& Value);

	UFUNCTION()
	void Interact(const FInputActionValue& Value);

	UFUNCTION()
	void ClickLeft(const FInputActionValue& Value);

	UFUNCTION()
	void TabToggle(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSelect1Input(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSelect2Input(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSelect3Input(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSelect4Input(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSelectAllInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetFollowInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetFreeInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetGuardInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetStopInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetAutoSkillInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetSetFocusInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetClearFocusInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetAttackInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetRecallInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetUseSkillInput(const FInputActionValue& Value);

	UFUNCTION()
	void OnPetResetInput(const FInputActionValue& Value);

private:

	UPROPERTY()
	TObjectPtr<UStatComponent> StatComp;

	UPROPERTY()
	TObjectPtr<UPlayerHealthComponent> HealthComp;

	UPROPERTY()
	TObjectPtr<UInteractionComponent> InteractionComp;

	UPROPERTY()
	TObjectPtr<ABaseWeapon> WeaponBaseComp;


public:

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPetManagerComponent> PetManagerComp;

	UFUNCTION()
	void SetWeaponBase(ABaseWeapon* NewWeaponBase) { WeaponBaseComp = NewWeaponBase; }
	
	UFUNCTION(BlueprintPure)
	void GetWeaponBase(ABaseWeapon*& OutWeaponBase) const { OutWeaponBase = WeaponBaseComp; }

	UPetManagerComponent* GetPetManagerComp() const { return PetManagerComp; }
	UPlayerHealthComponent* GetPlayerHealthComp() const { return HealthComp; }
	

};


