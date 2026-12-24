/**
* @file DefaultPlayerController.h
* @brief 플레이어 입력, Pet 명령용 Focus와 상점 및 UI를 조정합니다.
* 
* - 플레이어 입력 처리 및 UI 관리
*/

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Component/PetManagerComponent.h"
#include "Data/CombatDamageEvent.h"

#include "DefaultPlayerController.generated.h"

class UItemStoreWidget;
class APetCompanionCharacter;
class UPetManagerComponent;
class UInputMappingContext;
class UPlayerHUDWidget;
class ULevelUpRewardWidget;
class UPlayerExperienceComponent;
class UPlayerHealthBarWidget;
class UUserWidget;
class AMerchant;

/** 표시용 Actor와 전투 세대를 캡처한 Pet 명령용 선택입니다. */
struct FPetCommandFocus
{
	TWeakObjectPtr<AActor> Actor;
	FCombatTargetRef Enemy;
};

UCLASS()
class BORNTOENDURE_API ADefaultPlayerController : public APlayerController
{
	GENERATED_BODY()

public:

	/** 같은 월드의 유효한 대상을 선택합니다. 실패 시 현재 선택을 보존하고 빈 값을 반환합니다. */
	TOptional<FPetCommandFocus> SetFocusTarget(AActor* Target);

	void ClearFocusTarget();

	/** 선택 당시 수명이 유지되는 경우에만 발령용 스냅샷을 반환합니다. */
	TOptional<FPetCommandFocus> CaptureFocusTarget() const;

	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPetCommandFocusChanged, const TOptional<FPetCommandFocus>&);
	FOnPetCommandFocusChanged OnPetCommandFocusChanged;

	/** 상점·Pet 상세·레벨업 보상·일시정지·Slate 텍스트 입력·ImGui 캡처 중이면 게임플레이 Pet 명령을 차단합니다. */
	bool CanProcessGameplayPetCommands() const;

	bool HandlePetSelectSlotInput(int32 SlotNumber);
	bool HandlePetSelectAllInput();
	TArray<FPetCommandDispatchResult> HandlePetTacticFollowInput();
	TArray<FPetCommandDispatchResult> HandlePetTacticFreeInput();
	TArray<FPetCommandDispatchResult> HandlePetTacticGuardInput();
	TArray<FPetCommandDispatchResult> TryIssuePetGuardAtLocation(const FVector& WorldPoint);
	TArray<FPetCommandDispatchResult> HandlePetStopToggleInput();
	TArray<FPetCommandDispatchResult> HandlePetAutoSkillToggleInput();
	TOptional<FPetCommandFocus> HandlePetSetFocusInput();
	TOptional<FPetCommandFocus> TryIssuePetFocusTarget(AActor* Target);
	bool HandlePetClearFocusInput();
	TArray<FPetCommandDispatchResult> HandlePetAttackInput();
	TArray<FPetCommandDispatchResult> TryIssuePetAttackFromCurrentFocus();
	TArray<FPetCommandDispatchResult> TryIssuePetCombinedFocusAttack(AActor* Target);
	TArray<FPetCommandDispatchResult> HandlePetUseSkillInput();
	TArray<FPetCommandDispatchResult> HandlePetRecallInput();
	TArray<FPetCommandDispatchResult> HandlePetResetInput();

	UPlayerHUDWidget* GetPlayerHUDWidget() const { return PlayerHUDWidgetInstance.Get(); }

	void SetGameInputMode();
	void SetUIInputMode(UUserWidget* WidgetToFocus, bool bInPauseGame = false);
	void SetGameAndUIInputMode(
		UUserWidget* WidgetToFocus,
		bool bIgnoreMoveInput = true,
		bool bIgnoreLookInput = false,
		bool bInPauseGame = false
	);
	void RestoreGameInputMode();

	void TravelToLobbyLevel();

	void HandleTabToggleInput();

	/**
	 * 상인 상호작용으로 상품을 추첨하고 상점을 엽니다.
	 * @note 일시정지·이미 열린 상점·비로컬 컨트롤러·필수 클래스나 컴포넌트 누락 시 열지 않습니다.
	 */
	void HandleMerchantInteraction();

	/**
	 * 특정 상인 액터와의 상호작용으로 상점을 엽니다. 상인이 비활성·퇴장 중이면 거부합니다.
	 * @param MerchantActor 상호작용 대상 상인(테스트·디버그 직접 호출 시 nullptr 허용)
	 */
	void HandleMerchantInteractionFromActor(AMerchant* MerchantActor);

	/**
	 * 상인 퇴장 또는 파괴 시 해당 상인에 연결된 상점 UI·상호작용·명령 포커스를 안전하게 정리합니다.
	 * @param MerchantActor 퇴장하는 상인(nullptr이면 열려 있는 상점을 무조건 정리)
	 * @param bRestoreInput true이면 상점을 닫을 때 게임 입력 모드를 복구합니다.
	 */
	void HandleMerchantDespawned(AMerchant* MerchantActor, bool bRestoreInput = true);

	/**
	 * 현재 상품을 검증하고 골드 차감 성공 시 품절 처리와 구매 로그를 남깁니다.
	 * @param Index 현재 상점 상품 목록의 인덱스입니다.
	 * @note 닫힌 상점·재진입·잘못된 슬롯·품절·잘못된 데이터·Pet 미선택 또는 보유 해제·잔액 부족 시 구매하지 않습니다.
	 */
	void PurchaseStoreItem(int32 Index);

	/**
	 * 현재 보유한 Pet을 상점 전달 대상으로 선택합니다.
	 * @return 상점이 닫혔거나 Pet이 유효하지 않거나 현재 보유 목록에 없으면 false입니다.
	 */
	bool SelectStorePet(APetCompanionCharacter* Pet);


	/**
	 * 비용 없이 상품을 다시 추첨합니다.
	 * @note 상점이 닫혔거나 구매 중이면 무시하며, 풀·표시 실패 또는 빈 상품 목록이면 상점을 닫습니다.
	 */
	void RerollStoreItems();

	/**
	 * 상점과 상품 상태를 정리합니다.
	 * @param bRestoreInput true이면 열려 있던 상점의 게임 입력을 복구합니다. 사망·종료 시에는 false로 유지합니다.
	 */
	void CloseItemStore(bool bRestoreInput = true);

	bool IsItemStoreOpen() const { return bStoreOpen; }
	AMerchant* GetActiveStoreMerchant() const { return ActiveStoreMerchant.Get(); }
	const TArray<FItemDataHandle>& GetStoreOffers() const { return StoreOffers; }
	const TArray<bool>& GetStoreSoldFlags() const { return StoreSold; }
	APetCompanionCharacter* GetSelectedStorePet() const { return SelectedStorePet.Get(); }

protected:

	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** * @brief Input Mapping Context를 편집기에서 할당 가능하도록 선언 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input)
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = UI, meta = (AllowedClasses = "/Script/BornToEndure.PlayerHUDWidget"))
	TSubclassOf<UPlayerHUDWidget> PlayerHUDWidgetClass;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend struct FPetP08InputTestAccess;
	friend struct FMerchantSpawnTestAccess;
	bool bForceImGuiKeyboardCaptureForTest = false;
#endif

	UPetManagerComponent* GetPetManagerComponent() const;
	AActor* TraceAimTargetActor() const;
	bool TraceGuardTargetLocation(FVector& OutLocation) const;

	TOptional<FPetCommandFocus> PetCommandFocus;

	/** 전달 대상은 소유하지 않으며 구매 직전에 현재 보유 여부를 재검증합니다. */
	TWeakObjectPtr<APetCompanionCharacter> SelectedStorePet;

	/** 현재 열린 상점이 연결된 월드 상인 액터입니다. */
	TWeakObjectPtr<AMerchant> ActiveStoreMerchant;
	bool bStoreBoundToMerchantActor = false;

	UPROPERTY(EditDefaultsOnly, Category="Store")
	TSubclassOf<UItemStoreWidget> ItemStoreWidgetClass;

	UPROPERTY()
	TObjectPtr<UItemStoreWidget> ItemStoreWidgetInstance;

	/** 상품 핸들과 품절 상태는 같은 인덱스로 대응합니다. */
	TArray<FItemDataHandle> StoreOffers;
	TArray<bool> StoreSold;

	bool bStoreOpen = false;

	/** 골드 변경 알림 방송 중 구매 재진입을 방지합니다. */
	bool bStorePurchaseInProgress = false;

	struct FPendingStorePurchase
	{
		FGuid RequestId;
		FName RowName = NAME_None;
		int32 Index = INDEX_NONE;
		int32 Cost = 0;
		TWeakObjectPtr<APetCompanionCharacter> Pet;
		TWeakObjectPtr<UPetManagerComponent> Manager;
		TWeakObjectPtr<UItemStoreWidget> StoreWidget;
		TWeakObjectPtr<UPlayerExperienceComponent> Currency;
	};

	TOptional<FPendingStorePurchase> PendingStorePurchase;
	void CompleteStorePurchase(FGuid RequestId, bool bPrepared);
	void CancelPendingStorePurchase();

	static constexpr int32 StoreOfferCount = 3;

	UPROPERTY()
	TObjectPtr<UPlayerHUDWidget> PlayerHUDWidgetInstance;

	UPROPERTY()
	TObjectPtr<UPlayerExperienceComponent> PlayerExpComp;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Level", meta = (AllowPrivateAccess = "true"))
	TSoftObjectPtr<UWorld> LobbyLevel;

	void SetUpDelegates();
	void SetUpPlayerInputMode();
	void SetUpPlayerHUDWidget();

	void HandlePlayerDeath();

	UFUNCTION()
	void LevelUpHandler(int32 NewLevel);



};
