/**
 * @file Merchant.cpp
 * @brief 플레이어의 상인 상호작용을 컨트롤러에 전달하고 동적 스폰·퇴장 수명 상태를 관리합니다.
 */

#include "Actors/Merchant.h"

#include "Character/Player/PlayerCharacter.h"
#include "Core/BornToEndureGameModeBase.h"
#include "Core/DefaultPlayerController.h"
#include "Engine/World.h"

AMerchant::AMerchant()
{
	PrimaryActorTick.bCanEverTick = false;
}

bool AMerchant::CanInteract() const
{
	return bAvailableForInteraction && !IsActorBeingDestroyed();
}

void AMerchant::SetMerchantAvailable(bool bInAvailable)
{
	bAvailableForInteraction = bInAvailable;
	SetActorHiddenInGame(!bInAvailable);
	SetActorEnableCollision(bInAvailable);
}

void AMerchant::MarkDynamicallySpawned(uint32 InSpawnGeneration)
{
	bDynamicallySpawned = true;
	SpawnGeneration = InSpawnGeneration;
	SetMerchantAvailable(true);
}

void AMerchant::BeginDespawn()
{
	SetMerchantAvailable(false);
}

void AMerchant::BeginPlay()
{
	Super::BeginPlay();
}

void AMerchant::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bAvailableForInteraction = false;

	// 외부 파괴나 월드 종료 시 열려 있는 상점·포커스 및 GameMode 추적을 안전 정리
	if (UWorld* World = GetWorld())
	{
		const bool bRestoreInput = !World->bIsTearingDown && EndPlayReason == EEndPlayReason::Destroyed;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ADefaultPlayerController* Controller = Cast<ADefaultPlayerController>(It->Get()))
			{
				Controller->HandleMerchantDespawned(this, bRestoreInput);
			}
		}

		ABornToEndureGameModeBase* GameMode = Cast<ABornToEndureGameModeBase>(GetOwner());
		if (!GameMode)
		{
			GameMode = World->GetAuthGameMode<ABornToEndureGameModeBase>();
		}
		if (GameMode)
		{
			GameMode->HandleMerchantActorEndPlay(this);
		}
	}

	Super::EndPlay(EndPlayReason);
}

void AMerchant::Interact_Implementation(APlayerCharacter* InstigatorCharacter, ADefaultPlayerController* PlayerController)
{
	if (!CanInteract() || !IsValid(InstigatorCharacter) || !IsValid(PlayerController))
	{
		return;
	}

	PlayerController->HandleMerchantInteractionFromActor(this);
}
