/**
 * @file PetManagerComponent.cpp
 * @brief Pet 스폰과 소유 목록을 관리하고 고정 슬롯으로 명령을 배분합니다.
 */
#include "Component/PetManagerComponent.h"
#include "Algo/AnyOf.h"
#include "Combat/WeaponEffectAssetPreloader.h"
#include "Data/DataTableRow/WeaponItemDataRow.h"
#include "Engine/StreamableManager.h"

#include "Character/Pet/PetCompanionCharacter.h"
#include "Character/Pet/PetCompanionAIController.h"
#include "Data/PetItemDataAsset.h"
#include "Engine/AssetManager.h"
#include "Component/PetItemComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Data/DataTableRow/ItemDataRow.h"
#include "Data/DataTableRow/StatItemDataRow.h"
#include "Data/DataTableRow/PetDataRow.h"

#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "Data/PetBaseDataAsset.h"
#include "StateTree.h"
#include "Subsystem/ItemPoolSubsystem.h"

DEFINE_LOG_CATEGORY(LogPetManager);

UPetManagerComponent::UPetManagerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

}

void UPetManagerComponent::BeginPlay()
{
	Super::BeginPlay();

}

int32 UPetManagerComponent::ReservePetSlot(const FGuid& RequestId)
{
	for (int32 Index = 0; Index < MaxPetSlots; ++Index)
	{
		FPetSlot& Slot = PetSlots[Index];
		if (!Slot.RequestId.IsValid() && !Slot.PetId.IsValid())
		{
			Slot.RequestId = RequestId;
			return Index + 1;
		}
	}

	return 0;
}

void UPetManagerComponent::ReleasePetSlot(int32 SlotNumber, const FGuid& RequestId)
{
	if (SlotNumber >= 1 && SlotNumber <= MaxPetSlots && PetSlots[SlotNumber - 1].RequestId == RequestId)
	{
		PetSlots[SlotNumber - 1].RequestId.Invalidate();
	}
}

APetCompanionCharacter* UPetManagerComponent::SpawnAndAddPet(FName RowName, TSoftObjectPtr<UPetBaseDataAsset> PetDataAsset)
{
	UWorld* World = GetWorld();
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (bEndingPlay || !World || World->bIsTearingDown || !IsValid(OwnerPawn) || OwnerPawn->IsActorBeingDestroyed()
		|| !OwnerPawn->HasAuthority() || RowName.IsNone() || !DefaultPetClass
		|| DefaultPetClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] 요청 거부 행=%s 사유=Owner 또는 클래스 또는 종료 상태"), *RowName.ToString());
		return nullptr;
	}
	// 동기 로드 중 재진입에도 같은 슬롯을 재사용하지 않도록 먼저 예약
	const FGuid RequestId = FGuid::NewGuid();
	const int32 SlotNumber = ReservePetSlot(RequestId);
	if (SlotNumber == 0)
	{
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] Pet 소환 거부 행=%s 사유=Full"), *RowName.ToString());
		return nullptr;
	}

	UPetBaseDataAsset* LoadedPetData = PetDataAsset.LoadSynchronous();
	if (!IsValid(LoadedPetData))
	{
		ReleasePetSlot(SlotNumber, RequestId);
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] DA 로드 실패 행=%s"), *RowName.ToString());
		return nullptr;
	}

	APetCompanionCharacter* Pet = SpawnPreparedPet(RowName, LoadedPetData, nullptr, SlotNumber, RequestId);
	ReleasePetSlot(SlotNumber, RequestId);
	return Pet;
}

FGuid UPetManagerComponent::RequestSpawnAndAddPet(FName RowName, TSoftObjectPtr<UPetBaseDataAsset> PetData,
	TFunction<void(FGuid, APetCompanionCharacter*)> OnComplete)
{
	UWorld* World = GetWorld();
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (bEndingPlay || !World || World->bIsTearingDown || !IsValid(OwnerPawn) || OwnerPawn->IsActorBeingDestroyed()
		|| !OwnerPawn->HasAuthority() || RowName.IsNone() || PetData.IsNull() || !DefaultPetClass
		|| DefaultPetClass->HasAnyClassFlags(CLASS_Abstract) || !OnComplete)
	{
		return {};
	}

	// 슬롯 예약 및 비동기 준비 요청 등록
	const FGuid RequestId = FGuid::NewGuid();
	const int32 SlotNumber = ReservePetSlot(RequestId);
	if (SlotNumber == 0)
	{
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] Pet 준비 요청 거부 행=%s 사유=Full"), *RowName.ToString());
		return {};
	}

	FPendingPetSpawn& Pending = PendingPetSpawns.Add(RequestId);
	Pending.SlotNumber = SlotNumber;
	Pending.RowName = RowName;
	Pending.Data = PetData;
	Pending.World = World;
	Pending.Controller = OwnerPawn->GetController();
	Pending.PetClass = DefaultPetClass.Get();
	Pending.Completion = MoveTemp(OnComplete);

	const TWeakObjectPtr<UPetManagerComponent> WeakThis(this);
	Pending.PetDataHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(PetData.ToSoftObjectPath(),
		FStreamableDelegate::CreateLambda([WeakThis, RequestId]()
		{
			UPetManagerComponent* Manager = WeakThis.Get();
			FPendingPetSpawn* Request = Manager ? Manager->PendingPetSpawns.Find(RequestId) : nullptr;
			if (!Request)
			{
				return;
			}
			const UPetBaseDataAsset* Data = Request->Data.Get();
			UWorld* CallbackWorld = Manager->GetWorld();
			UGameInstance* GI = CallbackWorld ? CallbackWorld->GetGameInstance() : nullptr;
			UItemPoolSubsystem* Items = GI ? GI->GetSubsystem<UItemPoolSubsystem>() : nullptr;
			const FWeaponItemDataRow* Row = Items && Data ? Items->GetWeaponItemDataRowByID(Data->StartWeaponID) : nullptr;
			const FSoftObjectPath SelectedAIPath = Data ? Data->GetSelectedAIAssetPath() : FSoftObjectPath();
			if (Manager->bEndingPlay || !CallbackWorld || CallbackWorld->bIsTearingDown || !Row || !SelectedAIPath.IsValid())
			{
				Manager->CompletePendingPetSpawn(RequestId, nullptr);
				return;
			}
			Request->WeaponRow = Data->StartWeaponID;
			Request->WeaponWork = FWeaponEffectAssetPreloader::Request(Row->WeaponItemDataAsset.ToSoftObjectPath(),
				{Data->PetMesh.ToSoftObjectPath(), SelectedAIPath},
				[WeakThis, RequestId](TSharedPtr<const FWeaponEffectAssetLease> Lease, FString)
				{
					if (UPetManagerComponent* Active = WeakThis.Get())
					{
						Active->CompletePendingPetSpawn(RequestId, MoveTemp(Lease));
					}
				});
		}), FStreamableManager::DefaultAsyncLoadPriority, false, true);
	if (!Pending.PetDataHandle)
	{
		PendingPetSpawns.Remove(RequestId);
		ReleasePetSlot(SlotNumber, RequestId);
		return {};
	}
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P07][M01][C2] 시작 Pet 준비 요청 요청=%s 행=%s DA=%s"),
		*RequestId.ToString(), *RowName.ToString(), *PetData.ToString());
	Pending.PetDataHandle->StartStalledHandle();
	return RequestId;
}

void UPetManagerComponent::CompletePendingPetSpawn(FGuid RequestId, TSharedPtr<const FWeaponEffectAssetLease> Lease)
{
	FPendingPetSpawn* Pending = PendingPetSpawns.Find(RequestId);
	if (!Pending)
	{
		return;
	}
	FPendingPetSpawn Request = MoveTemp(*Pending);
	PendingPetSpawns.Remove(RequestId);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	UPetBaseDataAsset* Data = Request.Data.Get();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UItemPoolSubsystem* Items = GI ? GI->GetSubsystem<UItemPoolSubsystem>() : nullptr;
	const FWeaponItemDataRow* Row = Items && Data ? Items->GetWeaponItemDataRowByID(Data->StartWeaponID) : nullptr;
	const bool bSelectedAILoaded = Data
		&& (Data->UsesStateTreeExecutor()
			? (IsValid(Data->StateTree.Get()) && Data->StateTree.Get()->IsReadyToRun())
			: (IsValid(Data->BehaviorTree.Get()) && IsValid(Data->BehaviorTree.Get()->BlackboardAsset)));
	const bool bReady = Lease && !bEndingPlay && World && Request.World.Get() == World && !World->bIsTearingDown
		&& IsValid(OwnerPawn) && !OwnerPawn->IsActorBeingDestroyed() && OwnerPawn->HasAuthority()
		&& Request.Controller == TWeakObjectPtr<AController>(OwnerPawn->GetController())
		&& Request.PetClass.Get() == DefaultPetClass.Get() && Data && Row && Request.WeaponRow == Data->StartWeaponID
		&& Row->WeaponItemDataAsset.ToSoftObjectPath() == Lease->GetWeaponPath() && Data->PetMesh.Get() && bSelectedAILoaded;

	APetCompanionCharacter* Pet = bReady ? SpawnPreparedPet(Request.RowName, Data, Lease, Request.SlotNumber, RequestId) : nullptr;
	ReleasePetSlot(Request.SlotNumber, RequestId);
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P07][M01][C2] 시작 Pet 준비 결과 요청=%s 행=%s 무기=%s 참조=%p 재검증=%d 등록=%d"),
		*RequestId.ToString(), *Request.RowName.ToString(), *Request.WeaponRow.ToString(), Lease.Get(), bReady, IsValid(Pet));
	Request.Completion(RequestId, Pet);
}

APetCompanionCharacter* UPetManagerComponent::SpawnPreparedPet(FName RowName, UPetBaseDataAsset* LoadedPetData,
	TSharedPtr<const FWeaponEffectAssetLease> Lease, int32 SlotNumber, const FGuid& RequestId)
{
	UWorld* World = GetWorld();
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (bEndingPlay || !World || World->bIsTearingDown || !IsValid(OwnerPawn) || OwnerPawn->IsActorBeingDestroyed()
		|| !OwnerPawn->HasAuthority() || !IsValid(LoadedPetData) || !DefaultPetClass || DefaultPetClass->HasAnyClassFlags(CLASS_Abstract)
		|| SlotNumber < 1 || SlotNumber > MaxPetSlots || PetSlots[SlotNumber - 1].RequestId != RequestId)
	{
		return nullptr;
	}

	const FGuid InstanceId = FGuid::NewGuid();
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] 스폰 요청 GUID=%s 행=%s DA=%s Owner=%s World=%s"),
		*InstanceId.ToString(), *RowName.ToString(), *GetPathNameSafe(LoadedPetData), *OwnerPawn->GetName(), *World->GetName());
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = OwnerPawn;
	SpawnParams.Instigator = OwnerPawn;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APetCompanionCharacter* NewPet = World->SpawnActor<APetCompanionCharacter>(DefaultPetClass, CalculateSpawnTransform(PetList.Num()), SpawnParams);
	if (!IsValid(NewPet))
	{
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] 스폰 실패 GUID=%s"), *InstanceId.ToString());
		return nullptr;
	}

	if (!NewPet->TryInitializePet(RowName, LoadedPetData, OwnerPawn, InstanceId, MoveTemp(Lease)))
	{
		NewPet->Destroy();
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] 준비 실패 회수 GUID=%s Added=0"), *InstanceId.ToString());
		return nullptr;
	}

	PetList.Add(NewPet);
	NewPet->OnDestroyed.AddUniqueDynamic(this, &UPetManagerComponent::HandlePetDestroyed);
	NewPet->SetFollowOwner(OwnerPawn);
	APetCompanionAIController* AI = Cast<APetCompanionAIController>(NewPet->GetController());
	if (!AI || !AI->TryStartPetAI() || !IsValid(NewPet) || NewPet->IsActorBeingDestroyed()
		|| bEndingPlay || !PetList.Contains(NewPet) || PetSlots[SlotNumber - 1].RequestId != RequestId)
	{
		NewPet->OnDestroyed.RemoveDynamic(this, &UPetManagerComponent::HandlePetDestroyed);
		PetList.RemoveSingle(NewPet);
		NewPet->Destroy();
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] AI 실패 등록 취소 GUID=%s Added=0 남은수=%d"),
			*InstanceId.ToString(), PetList.Num());
		return nullptr;
	}

	// Added 구독자가 바로 선택하거나 제거할 수 있도록 슬롯 먼저 확정
	FPetSlot& Slot = PetSlots[SlotNumber - 1];
	Slot.RequestId.Invalidate();
	Slot.PetId = InstanceId;
	bool bSelectionChanged = false;
	if (!bInitialSelectionMade && NewPet->IsPetReady() && NewPet->IsPetAlive())
	{
		bSelectionChanged = SelectedSlot != SlotNumber || bSelectAll;
		SelectedSlot = SlotNumber;
		bSelectAll = false;
		bInitialSelectionMade = true;
	}

	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][SpawnAndAddPet] 등록 완료 Pet=%s GUID=%s 행=%s 보유=%d Added=1"),
		*NewPet->GetName(), *InstanceId.ToString(), *RowName.ToString(), PetList.Num());
	if (bSelectionChanged && !bEndingPlay && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandSelectionChanged.Broadcast(this);
	}
	OnPetAdded.Broadcast(this);
	// 동기 Added 구독자가 Pet을 제거한 경우 소멸 중인 Actor를 반환하지 않습니다.
	return IsValid(NewPet) && !NewPet->IsActorBeingDestroyed() && PetList.Contains(NewPet) ? NewPet : nullptr;
}


void UPetManagerComponent::RemovePet(APetCompanionCharacter* PetToRemove)
{
	if (bEndingPlay || !IsValid(PetToRemove) || !PetList.Contains(PetToRemove))
	{
		UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][RemovePet] 제거 생략 Pet=%s 사유=미소유 또는 종료"),
			*GetNameSafe(PetToRemove));
		return;
	}

	const FString PetName = PetToRemove->GetName();
	const FGuid InstanceId = PetToRemove->GetPetInstanceId();
	// 파괴가 확정되기 전까지 슬롯과 선택을 보존
	const int32 ListIndex = PetList.IndexOfByKey(PetToRemove);
	PetToRemove->OnDestroyed.RemoveDynamic(this, &UPetManagerComponent::HandlePetDestroyed);
	PetList.RemoveAt(ListIndex);
	const bool bDestroyed = PetToRemove->Destroy();
	if (!bDestroyed && !bEndingPlay && IsValid(PetToRemove) && !PetToRemove->IsActorBeingDestroyed())
	{
		PetList.Insert(PetToRemove, FMath::Min(ListIndex, PetList.Num()));
		PetToRemove->OnDestroyed.AddUniqueDynamic(this, &UPetManagerComponent::HandlePetDestroyed);
		UE_LOG(LogPetManager, Warning, TEXT("[UPetManagerComponent] [P01][RemovePet] 파괴 실패 목록 복구 Pet=%s GUID=%s"),
			*PetName, *InstanceId.ToString());
		return;
	}
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][RemovePet] 제거 결과 Pet=%s GUID=%s 남은수=%d 파괴결과=%d"),
		*PetName, *InstanceId.ToString(), PetList.Num(), bDestroyed);
	HandlePetDestroyed(PetToRemove);
}

void UPetManagerComponent::HandlePetDestroyed(AActor* DestroyedActor)
{
	APetCompanionCharacter* Pet = Cast<APetCompanionCharacter>(DestroyedActor);
	if (!Pet)
	{
		return;
	}

	PetList.RemoveSingle(Pet);
	Pet->OnDestroyed.RemoveDynamic(this, &UPetManagerComponent::HandlePetDestroyed);

	// 해당 등록 GUID만 회수하고 마지막 선택이 사라지면 빈 선택 적용
	const FGuid PetId = Pet->GetPetInstanceId();
	bool bSlotReleased = false;
	bool bSelectionChanged = false;
	for (int32 Index = 0; Index < MaxPetSlots; ++Index)
	{
		if (PetId.IsValid() && PetSlots[Index].PetId == PetId)
		{
			PetSlots[Index].PetId.Invalidate();
			bSlotReleased = true;
			if (SelectedSlot == Index + 1)
			{
				SelectedSlot = 0;
				bSelectionChanged = true;
			}
			break;
		}
	}
	if (bSelectAll && !Algo::AnyOf(PetSlots, [](const FPetSlot& Slot) { return Slot.PetId.IsValid(); }))
	{
		bSelectAll = false;
		bSelectionChanged = true;
	}

	const bool bNotify = bSlotReleased && !bEndingPlay && GetWorld() && !GetWorld()->bIsTearingDown;
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][HandlePetDestroyed] 외부 파괴 정리 Pet=%s GUID=%s 남은수=%d Removed=%d"),
		*Pet->GetName(), *Pet->GetPetInstanceId().ToString(), PetList.Num(), bNotify);
	if (bNotify)
	{
		if (bSelectionChanged)
		{
			OnPetCommandSelectionChanged.Broadcast(this);
		}
		OnPetRemoved.Broadcast(this);
	}
}

void UPetManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bEndingPlay = true;
	for (FPetSlot& Slot : PetSlots)
	{
		Slot = {};
	}
	SelectedSlot = 0;
	bSelectAll = false;
	LastRecordedDispatchSequence = 0;
	LastDispatchResults.Reset();
	OnPetCommandSelectionChanged.Clear();
	OnPetCommandDispatched.Clear();

	// 취소 콜백 전에 대기 요청의 소유권 분리
	TMap<FGuid, FPendingPetSpawn> RequestsToCancel = MoveTemp(PendingPetSpawns);
	PendingPetSpawns.Reset();
	for (auto& Entry : RequestsToCancel)
	{
		FPendingPetSpawn& Request = Entry.Value;
		if (Request.PetDataHandle && Request.PetDataHandle->IsLoadingInProgress())
		{
			Request.PetDataHandle->CancelHandle();
		}
		if (Request.WeaponWork)
		{
			Request.WeaponWork->Cancel();
		}
	}
	const TArray<TObjectPtr<APetCompanionCharacter>> PetsToDestroy = PetList;
	PetList.Reset();
	for (APetCompanionCharacter* Pet : PetsToDestroy)
	{
		if (IsValid(Pet))
		{
			Pet->OnDestroyed.RemoveDynamic(this, &UPetManagerComponent::HandlePetDestroyed);
			if (!Pet->IsActorBeingDestroyed())
			{
				Pet->Destroy();
			}
		}
	}
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P01][EndPlay] 소유 Pet 정리 원인=%d 대상수=%d 목록잔류=%d UI방송=0"),
		static_cast<int32>(EndPlayReason), PetsToDestroy.Num(), PetList.Num());
	Super::EndPlay(EndPlayReason);
}


int32 UPetManagerComponent::FindPetSlot(const FGuid& PetId) const
{
	if (PetId.IsValid())
	{
		for (int32 Index = 0; Index < MaxPetSlots; ++Index)
		{
			if (PetSlots[Index].PetId == PetId)
			{
				return Index + 1;
			}
		}
	}

	return 0;
}

FGuid UPetManagerComponent::GetSlotPetId(int32 SlotNumber) const
{
	if (SlotNumber < 1 || SlotNumber > MaxPetSlots)
	{
		return FGuid();
	}

	return PetSlots[SlotNumber - 1].PetId;
}

APetCompanionCharacter* UPetManagerComponent::GetPetInSlot(int32 SlotNumber) const
{
	const FGuid PetId = GetSlotPetId(SlotNumber);
	if (!PetId.IsValid())
	{
		return nullptr;
	}

	const TObjectPtr<APetCompanionCharacter>* Found = PetList.FindByPredicate([&PetId](const TObjectPtr<APetCompanionCharacter>& Pet)
	{
		return IsValid(Pet.Get()) && !Pet->IsActorBeingDestroyed() && Pet->GetPetInstanceId() == PetId;
	});
	return Found ? Found->Get() : nullptr;
}

bool UPetManagerComponent::SelectPetSlot(int32 SlotNumber)
{
	if (bEndingPlay || SlotNumber < 1 || SlotNumber > MaxPetSlots)
	{
		return false;
	}

	const int32 PrevSelectedSlot = SelectedSlot;
	const bool bPrevSelectAll = bSelectAll;
	bSelectAll = false;
	SelectedSlot = PetSlots[SlotNumber - 1].PetId.IsValid() ? SlotNumber : 0;
	bInitialSelectionMade |= SelectedSlot != 0;

	if ((PrevSelectedSlot != SelectedSlot || bPrevSelectAll != bSelectAll)
		&& GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandSelectionChanged.Broadcast(this);
	}
	return SelectedSlot != 0;
}

void UPetManagerComponent::SelectAllPetSlots()
{
	if (bEndingPlay)
	{
		return;
	}

	const int32 PrevSelectedSlot = SelectedSlot;
	const bool bPrevSelectAll = bSelectAll;
	SelectedSlot = 0;
	bSelectAll = Algo::AnyOf(PetSlots, [](const FPetSlot& Slot) { return Slot.PetId.IsValid(); });
	bInitialSelectionMade |= bSelectAll;

	if ((PrevSelectedSlot != SelectedSlot || bPrevSelectAll != bSelectAll)
		&& GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandSelectionChanged.Broadcast(this);
	}
}

TArray<FPetCommandDispatchResult> UPetManagerComponent::DispatchSelected(const FPetCommand& CommandTemplate)
{
	TArray<FPetCommandDispatchResult> Results;
	if (bEndingPlay || !GetWorld() || GetWorld()->bIsTearingDown)
	{
		return Results;
	}

	// 한 발령의 대상, 점유 슬롯과 순번 캡처
	const FPetCommand Snapshot = CommandTemplate;
	const uint64 OrderSequence = ++LastOrderSequence;
	Results.Reserve(MaxPetSlots);
	for (int32 Index = 0; Index < MaxPetSlots; ++Index)
	{
		const FGuid PetId = PetSlots[Index].PetId;
		if ((bSelectAll || SelectedSlot == Index + 1) && PetId.IsValid())
		{
			Results.Add({ Index + 1, { PetId, OrderSequence, EPetCommandOutcome::Rejected, EPetCommandReason::Gone } });
		}
	}

	// 이전 수신자가 동기 통지로 제거·재등록할 수 있으므로 각 호출 직전에 재검증
	for (FPetCommandDispatchResult& Entry : Results)
	{
		const FGuid PetId = Entry.Result.PetId;
		const AActor* Owner = GetOwner();
		const UWorld* World = GetWorld();
		if (bEndingPlay || !World || World->bIsTearingDown || !IsValid(Owner) || Owner->IsActorBeingDestroyed()
			|| Owner->GetWorld() != World || !Owner->HasAuthority() || PetSlots[Entry.SlotNumber - 1].PetId != PetId)
		{
			continue;
		}

		const TObjectPtr<APetCompanionCharacter>* Found = PetList.FindByPredicate([&PetId](const TObjectPtr<APetCompanionCharacter>& Pet)
		{
			return IsValid(Pet.Get()) && Pet->GetPetInstanceId() == PetId;
		});
		APetCompanionCharacter* Pet = Found ? Found->Get() : nullptr;
		// Possess가 설정한 Actor Owner와 플레이어의 Pet 소유 관계는 별개
		if (!Pet || Pet->IsActorBeingDestroyed() || Pet->GetWorld() != World || Pet->GetFollowPawn() != Owner)
		{
			continue;
		}

		FPetCommand Command = Snapshot;
		Command.PetId = PetId;
		Command.OrderSequence = OrderSequence;
		Entry.Result = Pet->ReceivePetCommand(Command);
	}

	// 재진입 발령 시 더 최신 순번의 일괄 결과 스냅샷을 보존
	if (OrderSequence >= LastRecordedDispatchSequence)
	{
		LastRecordedDispatchSequence = OrderSequence;
		LastDispatchResults = Results;
	}
	if (!bEndingPlay && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		OnPetCommandDispatched.Broadcast(Results);
	}
	return Results;
}

/*
void UPetManagerComponent::RequestItemForPet(const FPrimaryAssetId& ItemAssetId)
{
    if (!ItemAssetId.IsValid())
    {
        UE_LOG(LogPetManager, Warning, TEXT("[PetManagerComponent] Invalid ItemAssetId."));
        return;
    }

    UAssetManager& AM = UAssetManager::Get();

    // 아이템 DataAsset을 비동기 로드하며, 로드 후 OnItemDataLoaded에서 Pet을 선택 및 아이템을 전달한다
    AM.GetStreamableManager().RequestAsyncLoad(
        AM.GetPrimaryAssetPath(ItemAssetId),
        FStreamableDelegate::CreateUObject(this, &UPetManagerComponent::OnItemDataLoaded, ItemAssetId)
    );

    UE_LOG(LogPetManager, Verbose, TEXT("[PetManagerComponent] Async loading item: %s"), *ItemAssetId.ToString());
}
*/
void UPetManagerComponent::GiveItemToPet(APetCompanionCharacter* TargetPet, FItemDataHandle ItemData)
{
	TryGiveItemToPet(TargetPet, ItemData);
}

bool UPetManagerComponent::TryGiveItemToPet(APetCompanionCharacter* TargetPet, FItemDataHandle ItemData)
{
	if (bEndingPlay || !IsValid(TargetPet) || TargetPet->IsActorBeingDestroyed() || !PetList.Contains(TargetPet) || !TargetPet->GetItemComponent())
	{
		return false;
	}
	FGuid InstanceId;
	if (!TargetPet->GetItemComponent()->TryAddItem(ItemData, InstanceId))
	{
		return false;
	}
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P02][TryGiveItemToPet] 지급 성공 Pet=%s 행=%s GUID=%s"),
		*GetNameSafe(TargetPet), *ItemData.ItemRowName.ToString(), *InstanceId.ToString());
	if (IsValid(TargetPet) && !TargetPet->IsActorBeingDestroyed() && PetList.Contains(TargetPet))
	{
		OnPetItemReceived.Broadcast(TargetPet);
	}
	return true;
}


bool UPetManagerComponent::TryGivePreparedWeaponToPet(APetCompanionCharacter* TargetPet, FName RowName, const FGuid& RequestId)
{
	if (bEndingPlay || !IsValid(TargetPet) || TargetPet->IsActorBeingDestroyed() || !PetList.Contains(TargetPet) || !TargetPet->GetItemComponent())
	{
		return false;
	}
	FGuid InstanceId;
	if (!TargetPet->GetItemComponent()->TryCommitPreparedWeapon(RowName, RequestId, InstanceId))
	{
		return false;
	}
	UE_LOG(LogPetManager, Display, TEXT("[UPetManagerComponent] [P07][M01][C2] 준비 무기 지급 완료 요청=%s Pet=%s 행=%s 아이템=%s"),
		*RequestId.ToString(), *GetNameSafe(TargetPet), *RowName.ToString(), *InstanceId.ToString());
	if (IsValid(TargetPet) && !TargetPet->IsActorBeingDestroyed() && PetList.Contains(TargetPet))
	{
		OnPetItemReceived.Broadcast(TargetPet);
	}
	return true;
}

void UPetManagerComponent::RemoveItemFromPet(APetCompanionCharacter* TargetPet, const FGuid& InstanceId)
{
	TryRemoveItemFromPet(TargetPet, InstanceId);
}

bool UPetManagerComponent::TryRemoveItemFromPet(APetCompanionCharacter* TargetPet, const FGuid& InstanceId)
{
	if (bEndingPlay || !IsValid(TargetPet) || TargetPet->IsActorBeingDestroyed() || !PetList.Contains(TargetPet)
		|| !TargetPet->GetItemComponent() || !TargetPet->GetItemComponent()->TryRemoveItem(InstanceId))
	{
		return false;
	}
	if (IsValid(TargetPet) && !TargetPet->IsActorBeingDestroyed() && PetList.Contains(TargetPet))
	{
		OnPetItemReceived.Broadcast(TargetPet);
	}
	return true;
}


APetCompanionCharacter* UPetManagerComponent::GetActivePet() const
{
    // 현재 구현: 첫 번째 Pet이 Active Pet
    // 추후 다중 Pet 선택 시스템으로 확장 가능
    return PetList.IsEmpty() ? nullptr : PetList[0].Get();
}

FTransform UPetManagerComponent::CalculateSpawnTransform(int32 PetIndex) const
{
    AActor* Owner = GetOwner();
    if (!Owner) return FTransform::Identity;

    // 플레이어 뒤쪽에 Pet 인덱스 기반으로 약간씩 옆으로 배치
    const FVector OwnerLocation = Owner->GetActorLocation();
    const FVector BackDirection = -Owner->GetActorForwardVector();
    const FVector SideOffset = Owner->GetActorRightVector() * (PetIndex * 80.f);

    const FVector SpawnLocation = OwnerLocation
        + BackDirection * SpawnOffsetDistance
        + SideOffset
        + FVector(0.f, 0.f, 10.f); // 바닥에서 약간 위

    return FTransform(Owner->GetActorRotation(), SpawnLocation);
}

APetCompanionCharacter* UPetManagerComponent::SelectPetForItem(
    const UPetItemDataAsset* ItemData) const
{
    // [현재 구현] 단순하게 첫 번째 Pet 선택
    // [추후 확장] Selection Policy 인터페이스 주입으로 전략 교체 가능
    // 예: 가장 아이템이 적은 Pet, 플레이어가 선택한 Pet 등
    return GetActivePet();
}
