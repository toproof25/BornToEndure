/**
 * @file PetDebugComponent.h
 * @brief Pet 관리 탭과 월드 오버레이의 표시 설정 및 테스트 요청을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PetDebugComponent.generated.h"

class APlayerController;
class APetCompanionCharacter;
class UPetManagerComponent;

UCLASS()
class BORNTOENDURE_API UPetDebugComponent : public UActorComponent
{
	GENERATED_BODY()

#if !UE_BUILD_SHIPPING
public:
	/** 현재 플레이어의 Pet 목록에 맞춰 표시 설정을 갱신합니다. */
	void SyncPets(APlayerController* PlayerController);
	void DrawManagementTab();
	void DrawPetOverlays(APlayerController* PlayerController);
	void DrawPetDebugShapes();

	/** ImGui 창을 닫은 뒤 현재 Pet의 유효성을 재확인하고 조작 요청을 적용합니다. */
	void ApplyPendingAction();

private:
	struct FPetDisplayOptions
	{
		bool bShowOverlay = false;
		bool bShowDetails = false;
		bool bShowTargetLine = false;
		bool bShowAttackRange = false;
		bool bShowSkillRange = false;
		FColor DebugColor = FColor::White;
	};

	struct FPendingPetAction
	{
		enum class EAction : uint8 { None, SetInvincibility, Damage, Heal, RemoveItem };

		FGuid PetId;
		EAction Action = EAction::None;
		float Amount = 0.f;
		bool bInvincible = false;
		bool bApplyToAll = false;
		FGuid ItemInstanceId;
	};

	static void SetAllOverlayOptions(FPetDisplayOptions& Options, bool bEnabled);

	void DrawPetBulkControls(const UPetManagerComponent& Manager);
	void DrawPetList(const UPetManagerComponent& Manager);
	void DrawSelectedPet(const APetCompanionCharacter& Pet);
	void DrawActiveSkillsTab(const UPetManagerComponent& Manager);

	void DrawPetDetails(const APetCompanionCharacter& Pet, bool bWorldOverlay) const;
	void DrawPetInventory(const APetCompanionCharacter& Pet, bool bAllowRemoval);

	TMap<FGuid, FPetDisplayOptions> PetDisplayOptions;
	FGuid SelectedPetId;
	FPendingPetAction PendingPetAction;
	int32 BulkHealthAmount = 10;
	FString LastPetActionMessage;
#endif
};
