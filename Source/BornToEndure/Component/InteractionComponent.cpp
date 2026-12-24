/**
 * @file InteractionComponent.cpp
 * @brief 플레이어 카메라 트레이스를 통해 상호작용 가능한 액터를 탐지하고 실행합니다.
 */

#include "Component/InteractionComponent.h"

#include "Actors/Merchant.h"
#include "Character/Player/PlayerCharacter.h"
#include "Core/DefaultPlayerController.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Interface/Interactable.h"

UInteractionComponent::UInteractionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	SphereShape = FCollisionShape::MakeSphere(15.f);
}

void UInteractionComponent::BeginPlay()
{
	Super::BeginPlay();

	Owner = Cast<APawn>(GetOwner());
	if (IsValid(Owner))
	{
		QueryParams.AddIgnoredActor(Owner);
		PlayerController = Cast<ADefaultPlayerController>(Owner->GetController());
	}
}

void UInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!IsValid(Owner))
	{
		FocusedInteractableActor.Reset();
		return;
	}

	if (!IsValid(PlayerController))
	{
		PlayerController = Cast<ADefaultPlayerController>(Owner->GetController());
		if (!IsValid(PlayerController))
		{
			FocusedInteractableActor.Reset();
			return;
		}
	}

	// 현재 시선에 포착된 상호작용 가능 액터를 갱신
	FHitResult HitResult;
	if (PerformInteractionTrace(HitResult) && IsInteractableActorAvailable(HitResult.GetActor()))
	{
		FocusedInteractableActor = HitResult.GetActor();
		DrawDebugSphere(GetWorld(), HitResult.ImpactPoint, 15.f, 16, FColor::Green, false, -1.f);
	}
	else
	{
		FocusedInteractableActor.Reset();
	}
}

bool UInteractionComponent::PerformInteractionTrace(FHitResult& OutHitResult)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(PlayerController))
	{
		return false;
	}

	FVector CameraLocation;
	FRotator CameraRotation;
	PlayerController->GetPlayerViewPoint(CameraLocation, CameraRotation);

	const FVector TraceStart = CameraLocation;
	const FVector TraceEnd = TraceStart + (CameraRotation.Vector() * 1000.f);

	return World->SweepSingleByChannel(
		OutHitResult,
		TraceStart,
		TraceEnd,
		FQuat::Identity,
		ECC_GameTraceChannel1,
		SphereShape,
		QueryParams
	);
}

void UInteractionComponent::TestInteraction()
{
	if (!IsValid(Owner))
	{
		Owner = Cast<APawn>(GetOwner());
	}
	if (!IsValid(PlayerController) && IsValid(Owner))
	{
		PlayerController = Cast<ADefaultPlayerController>(Owner->GetController());
	}

	FHitResult HitResult;
	if (!PerformInteractionTrace(HitResult))
	{
		FocusedInteractableActor.Reset();
		return;
	}

	AActor* HitActor = HitResult.GetActor();
	if (!IsInteractableActorAvailable(HitActor))
	{
		FocusedInteractableActor.Reset();
		return;
	}

	FocusedInteractableActor = HitActor;
	IInteractable::Execute_Interact(HitActor, Cast<APlayerCharacter>(Owner), PlayerController);
	DrawDebugLine(GetWorld(), HitResult.TraceStart, HitResult.TraceEnd, FColor::Red, false, 2.f);
}

void UInteractionComponent::ClearFocusedInteractable(const AActor* ExpectedActor)
{
	if (!ExpectedActor || FocusedInteractableActor.Get() == ExpectedActor)
	{
		FocusedInteractableActor.Reset();
	}
}

bool UInteractionComponent::IsInteractableActorAvailable(const AActor* Actor)
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || !Actor->Implements<UInteractable>())
	{
		return false;
	}

	if (const AMerchant* Merchant = Cast<AMerchant>(Actor))
	{
		return Merchant->CanInteract();
	}

	return true;
}


