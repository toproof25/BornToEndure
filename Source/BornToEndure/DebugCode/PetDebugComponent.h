/**
 * @file PetDebugComponent.h
 * @brief Pet 관리 탭과 월드 오버레이의 표시 설정 및 테스트 요청을 관리합니다.
 */
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "AI/Pet/PetCommandPolicy.h"
#include "PetDebugComponent.generated.h"

class APlayerController;
class APetCompanionCharacter;
class UPetManagerComponent;
class ADefaultPlayerController;
struct FPetAIExecutionKey;

UCLASS()
class BORNTOENDURE_API UPetDebugComponent : public UActorComponent
{
	GENERATED_BODY()

#if !UE_BUILD_SHIPPING
public:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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

	struct FPetCommandTelemetry
	{
		TWeakObjectPtr<APetCompanionCharacter> Pet;
		FDelegateHandle ResultHandle;
		TArray<FPetCommandResult> RecentTerminalResults;
	};

	struct FCommandOverlayLines
	{
		FString Tactic;
		FString Order;
		FString Queue;
	};

#if WITH_DEV_AUTOMATION_TESTS
	friend class FPetP08FocusAttackIndependenceTest;
#endif

	struct FPendingPetAction
	{
		enum class EAction : uint8
		{
			None,
			SetInvincibility,
			Damage,
			Heal,
			RemoveItem,
			SelectSlot,
			SelectAllSlots,
			CommandFollow,
			CommandFree,
			CommandGuard,
			CommandStopToggle,
			CommandAutoSkillToggle,
			CommandRecall,
			CommandReset,
			CommandAttackFocus,
			CommandUseSkill,
			SpawnPet,
			RemovePet,
			GiveStatItem,
			GiveWeaponItem
		};

		FGuid PetId;
		EAction Action = EAction::None;
		float Amount = 0.f;
		bool bInvincible = false;
		bool bApplyToAll = false;
		FGuid ItemInstanceId;
		int32 SlotNumber = 0;
		FName RowName = NAME_None;
	};

	static void SetAllOverlayOptions(FPetDisplayOptions& Options, bool bEnabled);
	/** 현재 Pet 상태와 커밋된 실행만 사용해 기본 오버레이 문구를 생성합니다. */
	static FCommandOverlayLines BuildCommandOverlayLines(
		const FPetCommandState& State, const FPetAIExecutionKey* ActiveKey, bool bReady, bool bAlive);

	void UnbindAllTelemetry();
	void HandlePetCommandResults(const TArray<FPetCommandResult>& Results, FGuid PetId);

	void DrawCommandControlHeader(const ADefaultPlayerController* PC, const UPetManagerComponent& Manager);
	void DrawPetBulkControls(const UPetManagerComponent& Manager);
	void DrawPetList(const UPetManagerComponent& Manager);
	void DrawSelectedPet(const APetCompanionCharacter& Pet);
	void DrawSelectedPetCommandTelemetry(const APetCompanionCharacter& Pet) const;
	void DrawActiveSkillsTab(const UPetManagerComponent& Manager);
	void DrawSpawnAndGrantTab(const UPetManagerComponent& Manager);

	void DrawPetDetails(const APetCompanionCharacter& Pet, bool bWorldOverlay) const;
	void DrawPetInventory(const APetCompanionCharacter& Pet, bool bAllowRemoval);

	TMap<FGuid, FPetDisplayOptions> PetDisplayOptions;
	TMap<FGuid, FPetCommandTelemetry> PetCommandTelemetry;
	FGuid SelectedPetId;
	FPendingPetAction PendingPetAction;
	int32 BulkHealthAmount = 10;
	int32 ItemFilterType = 0;
	char ItemSearchText[64] = {};
	FString LastPetActionMessage;
#endif
};
