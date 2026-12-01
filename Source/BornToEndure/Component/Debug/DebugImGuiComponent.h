// Fill out your copyright notice in the Description page of Project Settings.

/**
 * @file DebugImGuiComponent.h
 * @brief 플레이어와 연관 시스템의 상태를 ImGui로 표시하는 디버그 컴포넌트입니다.
 */

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "imgui.h"
#include "ImGuiModule.h"     
#include "ImGuiDelegates.h" 

#include "DebugImGuiComponent.generated.h"


class APlayerCharacter;
class APetCompanionCharacter;
class UPetItemComponent;
class UPlayerAnimInstance;
class UStatComponent;
class UCharacterMovementComponent;
class USpringArmComponent;
class UCameraComponent;
class UPetManagerComponent;
class UEnemyDetectorComponent;
class UPlayerExperienceComponent;

UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class BORNTOENDURE_API UDebugImGuiComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	UDebugImGuiComponent();

protected:
	virtual void InitializeComponent() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:

	FDelegateHandle ImGuiDelegateHandle;

	// Camera
	USpringArmComponent* SpringArmComp;
	UCameraComponent* CameraComp;

	// Player Component
	APlayerCharacter* PlayerCharacter;
	UPlayerAnimInstance* PlayerAnimInstance;
	UStatComponent* PlayerStatComponent;
	UCharacterMovementComponent* PlayerMovementComponent;
	UPetManagerComponent* PetManagerComponent;
	UEnemyDetectorComponent* EnemyDetectorComponent;
	UPlayerExperienceComponent* PlayerExperienceComponent;

	// Draw Debug ImGui Window
	void DebugDrawPlayerInfo();
	

	void DrawCameraInfo();
	void DrawPlayerCharacterInfo();
	void DrawAnimationBasic();
	void DrawStatInfo();
	void DrawEnemyDetectionInfo();
	void DrawExperienceInfo();

	// Player Character Movement Debug Functions
	void DrawMovement_Basic();
	void DrawMovement_State();
	void DrawMovement_Speed();
	void DrawMovement_Input();
	void DrawMovement_Physics();

	// 월드 및 서브시스템 전용 디버그 렌더링 함수
	void DrawSystemAndMemoryInfo();
	void DrawWeaponAreaInfo();
	void DrawObjectPoolInfo();

	// 펫 시스템 전용 디버그 렌더링 함수
	void DrawPetInfo();
	void DrawPetStatus(APetCompanionCharacter* Pet);
	FGuid DrawPetInventory(APetCompanionCharacter* Pet);
	void DrawPetCombat(APetCompanionCharacter* Pet);
	void DrawPetSynergies(UPetItemComponent* ItemComponent);

	TWeakObjectPtr<APetCompanionCharacter> InspectedPet;
	FString PetActionResult;

};
