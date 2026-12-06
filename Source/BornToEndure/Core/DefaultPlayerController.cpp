/**
 * @file DefaultPlayerController.cpp
 * @brief 플레이어 입력, Pet 명령 대상의 Focus 스냅샷과 상점 및 UI를 처리합니다.
 */

#include "Core/DefaultPlayerController.h"
#include "UI/ItemStoreWidget.h"

#include "EnhancedInputSubsystems.h"
#include "Kismet/GameplayStatics.h"

#include "UI/LevelUpRewardWidget.h"
#include "UI/PlayerHUDWidget.h"
#include "UI/PlayerHealthBarWidget.h"

#include "Data/GameTypes.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Subsystem/ItemPoolSubsystem.h"
#include "PlayerState/CombatPlayerState.h"

#include "Component/PlayerExperienceComponent.h"
#include "Component/PlayerHealthComponent.h"
#include "Component/PetManagerComponent.h"
#include "Component/PetItemComponent.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Enemy/BaseEnemyCharacter.h"
#include "Character/Player/PlayerCharacter.h"


TOptional<FPetCommandFocus> ADefaultPlayerController::SetFocusTarget(AActor* Target)
{
	if (!GetWorld() || !IsValid(Target) || Target->IsActorBeingDestroyed() || Target->GetWorld() != GetWorld())
	{
		return {};
	}

	// Enemy는 선택 시점의 전투 세대까지 고정
	FPetCommandFocus Focus;
	Focus.Actor = Target;
	if (Target->IsA<ABaseEnemyCharacter>())
	{
		Focus.Enemy = FCombatTargetRef::Capture(Target);
		if (!Focus.Enemy.IsCurrent())
		{
			return {};
		}
	}

	PetCommandFocus = Focus;
	return Focus;
}

void ADefaultPlayerController::ClearFocusTarget()
{
	PetCommandFocus.Reset();
}

TOptional<FPetCommandFocus> ADefaultPlayerController::CaptureFocusTarget() const
{
	const AActor* Target = PetCommandFocus.IsSet() ? PetCommandFocus->Actor.Get() : nullptr;
	if (!GetWorld() || !IsValid(Target) || Target->IsActorBeingDestroyed() || Target->GetWorld() != GetWorld()
		|| (Target->IsA<ABaseEnemyCharacter>() && !PetCommandFocus->Enemy.IsCurrent()))
	{
		return {};
	}

	return PetCommandFocus;
}

void ADefaultPlayerController::SetGameInputMode()
{
	FInputModeGameOnly InputMode;
	InputMode.SetConsumeCaptureMouseDown(false);

	SetInputMode(InputMode);

	SetShowMouseCursor(false);

	// UI에서 막았던 이동/시점 입력 복구
	ResetIgnoreInputFlags();

	// 게임 일시정지도 같이 관리할 거면 여기서 해제
	SetPause(false);
}

void ADefaultPlayerController::SetUIInputMode(UUserWidget* WidgetToFocus, bool bInPauseGame)
{
	if (!WidgetToFocus) return;
	
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(WidgetToFocus->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);

	SetInputMode(InputMode);

	SetShowMouseCursor(true);

	// UI 전용이면 보통 이동/시점 입력은 막는 게 자연스러움
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);

	//SetPause(bInPauseGame);
}

void ADefaultPlayerController::SetGameAndUIInputMode(UUserWidget* WidgetToFocus, bool bIgnoreMoveInput, bool bIgnoreLookInput, bool bInPauseGame)
{
	if (!WidgetToFocus) return;

	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(WidgetToFocus->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);

	SetInputMode(InputMode);

	SetShowMouseCursor(true);

	if (bIgnoreMoveInput)
	{
		SetIgnoreMoveInput(true);
	}

	if (bIgnoreLookInput)
	{
		SetIgnoreLookInput(true);
	}

	SetPause(bInPauseGame);
}

void ADefaultPlayerController::RestoreGameInputMode()
{
	SetGameInputMode();
}

void ADefaultPlayerController::TravelToLobbyLevel()
{
	if (LobbyLevel.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("LobbyLevel is not set. Please set a valid level in the DefaultPlayerController."));
		return;
	}

	UGameplayStatics::OpenLevelBySoftObjectPtr(
		this,
		LobbyLevel,
		true,
		FString()
	);
	UE_LOG(LogTemp, Log, TEXT("Traveling to Lobby Level: %s"), *LobbyLevel.ToString());
}

void ADefaultPlayerController::HandleTabToggleInput()
{
	if (bStoreOpen) return;
	bool bIsPetDetailWidgetVisible = PlayerHUDWidgetInstance->TogglePetDetailWidget();
	if (bIsPetDetailWidgetVisible) SetGameAndUIInputMode(PlayerHUDWidgetInstance, true, false, true);
	else SetGameInputMode();
	UE_LOG(LogTemp, Log, TEXT("[ADefaultPlayerController] TabToggle Input Handled: PetDetailWidget visibility toggled."));
}

void ADefaultPlayerController::HandleMerchantInteraction()
{
	if (IsPaused() || bStoreOpen || !IsLocalController() || !ItemStoreWidgetClass)
	{
		return;
	}

	ACombatPlayerState* PS = GetPlayerState<ACombatPlayerState>();
	PlayerExpComp = PS ? PS->GetPlayerExperienceComponent() : nullptr;
	if (!PlayerExpComp)
	{
		return;
	}

	// 에디터에서 지정한 상점 위젯 클래스로 인스턴스를 생성합니다.
	ItemStoreWidgetInstance = CreateWidget<UItemStoreWidget>(this, ItemStoreWidgetClass);
	if (!ItemStoreWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] ItemStoreWidgetInstance 생성 실패"));
		return;
	}

	// 상점을 열림 상태로 전환하고 위젯을 골드 변경 알림에 연결합니다.
	bStoreOpen = true;
	SelectedStorePet.Reset();
	ItemStoreWidgetInstance->BindCurrency(PlayerExpComp);

	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	const TArray<TObjectPtr<APetCompanionCharacter>> Pets = PetManager ? PetManager->GetPetList() : TArray<TObjectPtr<APetCompanionCharacter>>();
	if (!ItemStoreWidgetInstance->DisplayPets(Pets))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 Pet 목록 표시 실패: 위젯 설정을 확인하세요."));
		CloseItemStore();
		return;
	}

	RerollStoreItems();
	if (!bStoreOpen)
	{
		return;
	}

	ItemStoreWidgetInstance->AddToViewport(50);
	SetGameAndUIInputMode(ItemStoreWidgetInstance, true, true, false);
}

void ADefaultPlayerController::BeginPlay()
{
	Super::BeginPlay();

	SetUpPlayerInputMode();
	SetUpPlayerHUDWidget();
	SetUpDelegates();
	SetGameInputMode();
}

void ADefaultPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	SetUpDelegates();
}

void ADefaultPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CloseItemStore(false);
	if (PlayerExpComp && PlayerHUDWidgetInstance)
	{
		PlayerExpComp->OnChangeExpDelegate.RemoveAll(PlayerHUDWidgetInstance);
		PlayerExpComp->OnLevelUpDelegate.RemoveAll(PlayerHUDWidgetInstance);
		PlayerExpComp->OnLevelUpDelegate.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);
}

void ADefaultPlayerController::SetUpDelegates()
{
	if (!PlayerHUDWidgetInstance)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerHUDWidgetInstance is null. Cannot set up delegates."));
		return;
	}

	ACombatPlayerState* PS = GetPlayerState<ACombatPlayerState>();
	if (!PS)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerState is not of type ACombatPlayerState or is null."));
		return;
	}

	PlayerExpComp = PS->GetPlayerExperienceComponent();
	if (!PlayerExpComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerExperienceComponent not found in PlayerState."));
		return;
	}

	APlayerCharacter* PlayerCharacter = GetPawn<APlayerCharacter>();
	if (!PlayerCharacter) return;
	UPlayerHealthComponent* HealthComp = PlayerCharacter->GetPlayerHealthComp();
	if (!HealthComp) return;

	PlayerHUDWidgetInstance->InitializeWidget(PlayerCharacter); // UI Delegate 초기화

	HealthComp->OnPlayerDeath.RemoveAll(this);
	PlayerExpComp->OnLevelUpDelegate.RemoveAll(this);

	HealthComp->OnPlayerDeath.AddUObject(this, &ADefaultPlayerController::HandlePlayerDeath); /// 플레이어 사망 시 처리
	PlayerExpComp->OnLevelUpDelegate.AddDynamic(this, &ADefaultPlayerController::LevelUpHandler); /// 레벨업 시 레벨업 보상 창 Widget 활성화

	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] DefaultPlayerController Delegate SetUp"));
}

void ADefaultPlayerController::SetUpPlayerInputMode()
{
	// 로컬 플레이어 가져오기 (멀티플레이 시, 다른 유저 컨트롤러에서는 이 값이 null이 된다)
	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (!LocalPlayer) return;

	// 로컬 플레이어에 입력 서브시스템을 가져옵니다.
	UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (!Subsystem) return;

	// 입력 매핑 컨텍스트를 로컬 플레이어 서브시스템에 등록 (우선순위 0)
	Subsystem->AddMappingContext(DefaultMappingContext, 0);
	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] PlayerCharacter BeginPlay called. DefaultMappingContext"));
}

void ADefaultPlayerController::SetUpPlayerHUDWidget()
{
	// Player 메인 UI 적용
	if (PlayerHUDWidgetClass)
	{
		PlayerHUDWidgetInstance = CreateWidget<UPlayerHUDWidget>(this, PlayerHUDWidgetClass);
		if (PlayerHUDWidgetInstance)
		{
			PlayerHUDWidgetInstance->AddToViewport(0);
		}
	}
}

void ADefaultPlayerController::HandlePlayerDeath()
{
	CloseItemStore(false);
	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] Player has died. Handling death."));
	// 플레이어가 죽었을 때 처리할 로직을 여기에 추가
	// 예: 게임 오버 화면 표시, 리스폰 처리 등
}

void ADefaultPlayerController::LevelUpHandler(int32 NewLevel)
{
	CloseItemStore();
	// Pet 목록 가져오기
	FLevelUpDataBundle LevelUpData;
	UPetManagerComponent* PetManager = GetPawn()->FindComponentByClass<UPetManagerComponent>();
	LevelUpData.PetList = PetManager ? PetManager->GetPetList() : TArray<TObjectPtr<APetCompanionCharacter>>(); 

	// 랜덤 Item 가져오기
	UWorld* World = GetWorld();
	if (!World) return;
	UItemPoolSubsystem* ItemPool = World->GetGameInstance()->GetSubsystem<UItemPoolSubsystem>(); /// GameInstance에서 ItemPoolSubsystem을 가져옴
	if (!ItemPool) return;
	LevelUpData.RandomItemHandles = ItemPool->GetRandomItemData(3); /// 레벨업 보상으로 3개의 랜덤 아이템을 가져옴
	UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] LevelUpHandler: 가져온 랜덤 아이템 개수 - %d"), LevelUpData.RandomItemHandles.Num());

	PlayerHUDWidgetInstance->ShowLevelUpWidget(LevelUpData); /// PlayerHUDWidget에 레벨업 보상 창 활성화 요청
}

void ADefaultPlayerController::RerollStoreItems()
{
	if (!bStoreOpen || bStorePurchaseInProgress || !ItemStoreWidgetInstance)
	{
		return;
	}

	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	if (!Pool || !Pool->WeaponDataTable)
	{
		CloseItemStore();
		return;
	}

	CancelPendingStorePurchase();
	TArray<FItemDataHandle> Offers;
	TArray<int32> Prices;
	StoreItemIDs.Empty();
	StoreSold.Empty();

	// 추첨한 무기 중 유효한 상품만 이번 상점 목록에 등록합니다.
	for (const FItemDataHandle& Handle : Pool->GetRandomWeaponItemData(StoreOfferCount))
	{
		const FWeaponItemDataRow* Row = Pool->GetWeaponItemDataRowByID(Handle.ItemRowName);
		if (!Row || Handle.ItemType != EItemType::Weapon || Row->ItemCost < 0)
		{
			continue;
		}

		Offers.Add(Handle);
		Prices.Add(Row->ItemCost);
		StoreItemIDs.Add(Handle.ItemRowName);
		StoreSold.Add(false);
	}

	if (Offers.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 상품 표시 실패: 무기 데이터가 없습니다."));
		CloseItemStore();
		return;
	}

	// 구성한 상품 목록을 위젯에 전달합니다.
	if (!ItemStoreWidgetInstance->DisplayOffers(Offers, Prices))
	{
		UE_LOG(LogTemp, Warning, TEXT("[ADefaultPlayerController] 상점 상품 표시 실패: !ItemStoreWidgetInstance->DisplayOffers(Offers, Prices) 무기 데이터와 위젯 클래스 설정을 확인하세요."));
		CloseItemStore();
	}


}

void ADefaultPlayerController::PurchaseStoreItem(int32 Index)
{
	if (!bStoreOpen || bStorePurchaseInProgress || !PlayerExpComp ||
		!StoreItemIDs.IsValidIndex(Index) || !StoreSold.IsValidIndex(Index) || StoreSold[Index])
	{
		return;
	}

	APetCompanionCharacter* Pet = SelectedStorePet.Get();
	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!IsValid(Pet) || !PetManager || !PetManager->GetPetList().Contains(Pet))
	{
		return;
	}

	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FWeaponItemDataRow* Row = Pool ? Pool->GetWeaponItemDataRowByID(StoreItemIDs[Index]) : nullptr;
	if (!Row || Row->ItemCost < 0)
	{
		return;
	}

	// 준비 중 재클릭은 한 번만 처리하고 새 상품은 이전 요청을 대체
	const FName RowName = StoreItemIDs[Index];
	UPetItemComponent* Item = Pet->GetItemComponent();
	if (!IsValid(Item) || PlayerExpComp->GetCurrentGold() < Row->ItemCost)
	{
		return;
	}
	if (PendingStorePurchase && PendingStorePurchase->Index == Index && PendingStorePurchase->Pet.Get() == Pet
		&& PendingStorePurchase->RowName == RowName)
	{
		return;
	}
	CancelPendingStorePurchase();
	const TWeakObjectPtr<ADefaultPlayerController> WeakThis(this);
	const FGuid RequestId = Item->RequestWeaponPreparation(RowName, [WeakThis](FGuid Id, bool bPrepared)
	{
		if (ADefaultPlayerController* Controller = WeakThis.Get())
		{
			Controller->CompleteStorePurchase(Id, bPrepared);
		}
	});
	if (RequestId.IsValid())
	{
		FPendingStorePurchase& Pending = PendingStorePurchase.Emplace();
		Pending.RequestId = RequestId;
		Pending.RowName = RowName;
		Pending.Index = Index;
		Pending.Cost = Row->ItemCost;
		Pending.Pet = Pet;
		Pending.Manager = PetManager;
		Pending.StoreWidget = ItemStoreWidgetInstance.Get();
		Pending.Currency = PlayerExpComp.Get();
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 준비 요청 요청=%s Pet=%s 행=%s 비용=%d"),
			*RequestId.ToString(), *Pet->GetPetInstanceId().ToString(), *RowName.ToString(), Pending.Cost);
	}
}

void ADefaultPlayerController::CompleteStorePurchase(FGuid RequestId, bool bPrepared)
{
	if (!PendingStorePurchase || PendingStorePurchase->RequestId != RequestId)
	{
		return;
	}
	const FPendingStorePurchase Pending = PendingStorePurchase.GetValue();
	PendingStorePurchase.Reset();
	APetCompanionCharacter* Pet = Pending.Pet.Get();
	UPetManagerComponent* Manager = Pending.Manager.Get();
	UPlayerExperienceComponent* Currency = Pending.Currency.Get();
	UPetItemComponent* Item = Pet ? Pet->GetItemComponent() : nullptr;
	UItemPoolSubsystem* Pool = GetGameInstance() ? GetGameInstance()->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FWeaponItemDataRow* Row = Pool ? Pool->GetWeaponItemDataRowByID(Pending.RowName) : nullptr;
	const int32 Index = Pending.Index;
	const bool bCurrentOffer = bStoreOpen && Pending.StoreWidget.IsValid() && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get()
		&& StoreItemIDs.IsValidIndex(Index) && StoreSold.IsValidIndex(Index) && StoreItemIDs[Index] == Pending.RowName;
	if (!bPrepared || bStorePurchaseInProgress || !bCurrentOffer || StoreSold[Index] || !Manager
		|| !GetPawn() || GetPawn()->FindComponentByClass<UPetManagerComponent>() != Manager
		|| !Pet || SelectedStorePet.Get() != Pet || !Manager->GetPetList().Contains(Pet)
		|| !Currency || Currency != PlayerExpComp.Get() || !Row || Row->ItemCost != Pending.Cost
		|| Currency->GetCurrentGold() < Pending.Cost || !Item || !Item->CanCommitWeaponPreparation(Pending.RowName, RequestId))
	{
		if (IsValid(Item))
		{
			Item->CancelWeaponPreparation(RequestId);
		}
		UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 재검증 거부 요청=%s 행=%s 준비=%d"),
			*RequestId.ToString(), *Pending.RowName.ToString(), bPrepared);
		return;
	}

	// 골드와 기존 지급을 하나의 동기 거래로 확정
	TGuardValue<bool> PurchaseGuard(bStorePurchaseInProgress, true);
	const bool bPurchased = Currency->TrySpendGoldForPurchase(Pending.Cost, [&]()
	{
		StoreSold[Index] = true;
		const bool bGranted = Manager->TryGivePreparedWeaponToPet(Pet, Pending.RowName, RequestId);
		if (!bGranted && bStoreOpen && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get() && StoreSold.IsValidIndex(Index))
		{
			StoreSold[Index] = false;
		}
		return bGranted;
	});
	if (bPurchased && bStoreOpen && Pending.StoreWidget.IsValid() && Pending.StoreWidget.Get() == ItemStoreWidgetInstance.Get()
		&& StoreSold.IsValidIndex(Index) && StoreItemIDs.IsValidIndex(Index) && StoreItemIDs[Index] == Pending.RowName)
	{
		ItemStoreWidgetInstance->MarkSold(Index);
	}
	UE_LOG(LogTemp, Display, TEXT("[ADefaultPlayerController] [P07][M01][C2] 상점 커밋 요청=%s 행=%s 비용=%d 성공=%d"),
		*RequestId.ToString(), *Pending.RowName.ToString(), Pending.Cost, bPurchased);
}

void ADefaultPlayerController::CancelPendingStorePurchase()
{
	if (!PendingStorePurchase)
	{
		return;
	}
	const FPendingStorePurchase Pending = PendingStorePurchase.GetValue();
	PendingStorePurchase.Reset();
	if (APetCompanionCharacter* Pet = Pending.Pet.Get())
	{
		if (UPetItemComponent* Item = Pet->GetItemComponent())
		{
			Item->CancelWeaponPreparation(Pending.RequestId);
		}
	}
}

void ADefaultPlayerController::CloseItemStore(bool bRestoreInput)
{
	const bool bWasOpen = bStoreOpen;
	bStoreOpen = false;
	CancelPendingStorePurchase();
	SelectedStorePet.Reset();
	if (ItemStoreWidgetInstance)
	{
		ItemStoreWidgetInstance->Shutdown();
		ItemStoreWidgetInstance->RemoveFromParent();
		ItemStoreWidgetInstance = nullptr;
	}

	StoreItemIDs.Empty();
	StoreSold.Empty();
	if (bWasOpen && bRestoreInput)
	{
		RestoreGameInputMode();
	}
}

bool ADefaultPlayerController::SelectStorePet(APetCompanionCharacter* Pet)
{
	UPetManagerComponent* PetManager = GetPawn() ? GetPawn()->FindComponentByClass<UPetManagerComponent>() : nullptr;
	if (!bStoreOpen || !IsValid(Pet) || !PetManager || !PetManager->GetPetList().Contains(Pet))
	{
		return false;
	}

	if (SelectedStorePet.Get() != Pet)
	{
		CancelPendingStorePurchase();
	}
	SelectedStorePet = Pet;
	return true;
}
